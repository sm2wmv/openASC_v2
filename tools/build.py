"""Reproducible AVR builds. Never programs hardware. Python standard library only."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import shlex
import struct
import subprocess
import sys
import zlib

ROOT = Path(__file__).resolve().parents[1]
FRONT = "main application amplifier_presets input_actions station_status shutdown runtime init usart ks0108 glcd glcd_mirror fonts view_model remote_stream net_engine radio_interface cat_stream cat_preamp cat_power frequency_display setup_stream configuration route_codec output_routes sequencer ptt_engine led_control interrupt_handler eeprom ds1307 computer_interface antenna_ctrl antenna_actions rotator_commands band_ctrl eeprom_m24 menu rotary_encoder event_handler remote_control sub_menu powermeter errors display_handler ethernet ethernet_io panel_status controller_remote bus_service".split()
PRIMARY_BOARDS = ["front_panel", "motherboard", "driver_unit_v2"]
GENERAL_IO_UPDATES = {"general_io_sk3w": 0x11, "rotator_sj2w_genio": 0x12, "rotator_sk3w": 0x13}
ROTATOR_UPDATES = {"rotator_sj2w": 0x14, "rotator_rs232_alfaspid": 0x15,
                   "rotator_rs232_prosistel": 0x16, "rotator_rs232_green_heron": 0x17}
PERIPHERAL_BOARDS = ["rotator_sj2w", "rotator_sj2w_genio", "rotator_sk3w",
                     "rotator_rs232_alfaspid", "rotator_rs232_prosistel", "rotator_rs232_green_heron",
                     "general_io_sk3w", "sensor_unit", "sensor_unit_v2", "finnpa"]
BUS_SOURCES = "wmv_bus/maintenance wmv_bus/bus wmv_bus/bus_usart wmv_bus/bus_ping wmv_bus/protocol".split()
QPN_SOURCES = "qpn/source/qepn qpn/source/qfn qpn/source/qfn_init".split()
V1_CALIBRATIONS = ["PICKUP_UNIT_ID_1", "PICKUP_UNIT_ID_2"]
CALIBRATIONS = V1_CALIBRATIONS + ["PICKUP_UNIT_ID_SK3W_"+band for band in ("160M", "80M", "40M", "20M", "15M", "10M")]
SENSOR_CALIBRATIONS = {"sensor_unit": V1_CALIBRATIONS, "sensor_unit_v2": CALIBRATIONS}
# Stable wire IDs. A filename or calibration label cannot change the hardware match.
PICKUP_PROFILES = {
    "sensor_unit": {"PICKUP_UNIT_ID_1": 0x20, "PICKUP_UNIT_ID_2": 0x21},
    "sensor_unit_v2": {"PICKUP_UNIT_ID_1": 0x22, "PICKUP_UNIT_ID_2": 0x23,
                       "PICKUP_UNIT_ID_SK3W_160M": 0x24, "PICKUP_UNIT_ID_SK3W_80M": 0x25,
                       "PICKUP_UNIT_ID_SK3W_40M": 0x26, "PICKUP_UNIT_ID_SK3W_20M": 0x27,
                       "PICKUP_UNIT_ID_SK3W_15M": 0x28, "PICKUP_UNIT_ID_SK3W_10M": 0x29},
}
PICKUP_BUILDS = {board+"_"+cal: (board,cal) for board,profiles in PICKUP_PROFILES.items() for cal in profiles}
BUS_UPDATES = {"driver_unit_v2": 0x10, **GENERAL_IO_UPDATES, **ROTATOR_UPDATES,
               **{name: PICKUP_PROFILES[board][cal] for name,(board,cal) in PICKUP_BUILDS.items()}}


def compiler_path(explicit):
    candidates = [explicit, os.environ.get("AVR_CC"), shutil.which("avr-gcc"),
                  "C:/WinAVR-20100110/bin/avr-gcc.exe"]
    for candidate in candidates:
        if candidate and Path(candidate).is_file():
            return Path(candidate)
    raise SystemExit("AVR compiler missing: set AVR_CC or pass --compiler")


def build(board, compiler, calibration=None, calibration_log=False, updates=False):
    if board == "sensor_unit" and calibration is not None and calibration not in V1_CALIBRATIONS:
        raise SystemExit("sensor_unit accepts only PICKUP_UNIT_ID_1 or PICKUP_UNIT_ID_2")
    if board == "sensor_unit_v2" and calibration not in CALIBRATIONS:
        raise SystemExit("sensor_unit_v2 requires --calibration matching the physical pickup; no default is assumed")
    if calibration_log and board not in SENSOR_CALIBRATIONS:
        raise SystemExit("Calibration logging applies only to power-meter sensors")
    profile = "_" + calibration if board in SENSOR_CALIBRATIONS and calibration else ""
    out = ROOT / "build" / (board + profile + ("_calibration" if calibration_log else ""))
    stem = board + profile
    general_io = updates and stem in BUS_UPDATES
    meter = general_io and board in SENSOR_CALIBRATIONS
    if updates:
        if calibration_log or (not general_io and board not in ("front_panel","motherboard")):
            raise SystemExit("Select a supported update profile and an explicit pickup calibration")
        out = ROOT / ("build/bus-updates" if general_io else "build/updates") / stem
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env["PATH"] = str(compiler.parent) + os.pathsep + env.get("PATH", "")
    includes = [ROOT / "uC" / board, ROOT / "uC"]
    if board == "front_panel":
        mcu = "atmega2560"
        sources = ["front_panel/" + name for name in FRONT]
        sources += "front_panel/twi_master delay queue internal_comm serial_link event_queue wmv_bus/bus wmv_bus/bus_usart wmv_bus/bus_ping wmv_bus/protocol".split()
        definitions = "DEVICE_TYPE_MAIN_FRONT_UNIT SL_PAYLOAD_MAX=15 BUS_BASE_ADDR=0 BUS_RX_QUEUE_SIZE=8 BUS_TX_QUEUE_SIZE=12 EVENT_LIST_SIZE=0 INTERNAL_COMM_TX_QUEUE_SIZE=14 INTERNAL_COMM_RX_QUEUE_SIZE=7".split()
    elif board == "motherboard":
        mcu = "atmega128"
        sources = "motherboard/main motherboard/init motherboard/usart motherboard/controller motherboard/keyboard motherboard/ps2_decoder internal_comm comm_interface serial_link".split()
        definitions = "DEVICE_TYPE_MAIN_MOTHERBOARD_UNIT COMM_UART_INTERFACE1 INTERNAL_COMM_TX_QUEUE_SIZE=15 INTERNAL_COMM_RX_QUEUE_SIZE=15 COMM_INTERFACE_TX_QUEUE_SIZE=20 COMM_INTERFACE_RX_QUEUE_SIZE=20".split()
    elif board == "support_op":
        mcu = "atmega128"
        sources = ["support_op/" + name for name in ("main", "init", "ext_control", "controller")]
        definitions = []
    elif board == "driver_unit_v2":
        mcu = "atmega128"
        sources = "driver_unit_v2/main driver_unit_v2/control driver_unit_v2/init delay wmv_bus/bus wmv_bus/bus_usart wmv_bus/bus_ping wmv_bus/protocol".split()
        definitions = "DEVICE_TYPE_DRIVER_UNIT_V2 CLOCK_FREQ_HIGH BUS_BASE_ADDR=0 BUS_RX_QUEUE_SIZE=10 BUS_TX_QUEUE_SIZE=10".split()
    elif board in ("rotator_sj2w", "rotator_sj2w_genio", "rotator_sk3w"):
        profile = board[len("rotator_"):]
        mcu = "atmega128"
        sources = ["rotator/"+name for name in "main bus_handler rotator config".split()]
        sources += ["rotator/"+profile+"/bsp", "misc/eeprom", "i2c", "delay", "wmv_bus/bus_ascii_cmd"] + BUS_SOURCES + QPN_SOURCES
        if profile == "sj2w": sources += ["rotator/sj2w/ext_control"]
        includes = [ROOT/"uC/rotator"/profile, ROOT/"uC/rotator", ROOT/"uC/misc", ROOT/"uC/qpn/include", ROOT/"uC"]
        definitions = ["DEVICE_TYPE_ROTATOR_UNIT" if profile == "sj2w" else "DEVICE_TYPE_GENERAL_IO",
                       "CLOCK_FREQ_LOW" if profile == "sj2w" else "CLOCK_FREQ_HIGH",
                       "BUS_BASE_ADDR=0" if profile == "sk3w" else "BUS_BASE_ADDR=10",
                       "BUS_RX_QUEUE_SIZE=30", "BUS_TX_QUEUE_SIZE=30"]
    elif board == "rotator_rs232_bench":
        # Explicit opt-in only. Never include a non-driving fixture in a station package.
        mcu = "atmega128"
        sources = ["rotator_rs232/bench", "rotator_rs232/init", "delay", "wmv_bus/passive_hold"] + BUS_SOURCES
        definitions = ["DEVICE_TYPE_ROTATOR_UNIT_RS232", "CLOCK_FREQ_LOW", "BUS_BASE_ADDR=10",
                       "BUS_RX_QUEUE_SIZE=8", "BUS_TX_QUEUE_SIZE=12", "WMV_UPDATE_PROTOTYPE",
                       "OPENASC_PASSIVE_HOLD", "OPENASC_RS232_BENCH", "F_CPU=7372800UL"]
    elif board.startswith("rotator_rs232_"):
        mcu = "atmega128"
        sources = ["rotator_rs232/"+name for name in "main init usart rotor_protocol".split()] + ["delay"] + BUS_SOURCES
        definitions = ["DEVICE_TYPE_ROTATOR_UNIT_RS232", "CLOCK_FREQ_LOW", "BUS_BASE_ADDR=10",
                       "BUS_RX_QUEUE_SIZE=8", "BUS_TX_QUEUE_SIZE=12", "ALFASPID=0", "PROSISTEL=1", "GREEN_HERON=2",
                       "ROTATOR="+board[len("rotator_rs232_"):].upper()]
    elif board == "finnpa":
        mcu = "atmega2560"
        sources = ["amplifiers/finnpa/ctrl_board/"+name for name in "main controller presets init usart motor_control a2d ext_control".split()] + BUS_SOURCES + ["wmv_bus/passive_hold"]
        includes = [ROOT/"uC/amplifiers/finnpa/ctrl_board", ROOT/"uC"]
        definitions = "DEVICE_TYPE_AMP_CTRL_BOARD2 CLOCK_FREQ_HIGH BUS_BASE_ADDR=0 BUS_RX_QUEUE_SIZE=8 BUS_TX_QUEUE_SIZE=12".split()
        definitions += ["WMV_UPDATE_PROTOTYPE", "OPENASC_FINNPA_HOLD"]
    elif board == "general_io_sk3w":
        mcu = "atmega128"
        sources = ["general_io/sk3w_power_amp_ctrl/"+name for name in "main controller pa bus_handler bsp config".split()]
        sources += ["misc/eeprom", "i2c", "delay", "wmv_bus/bus_ascii_cmd"] + BUS_SOURCES + QPN_SOURCES
        includes = [ROOT/"uC/general_io/sk3w_power_amp_ctrl", ROOT/"uC/misc", ROOT/"uC/qpn/include", ROOT/"uC"]
        definitions = "DEVICE_TYPE_GENERAL_IO CLOCK_FREQ_HIGH BUS_BASE_ADDR=0 BUS_RX_QUEUE_SIZE=10 BUS_TX_QUEUE_SIZE=30".split()
    elif board in SENSOR_CALIBRATIONS:
        mcu = "atmega32"
        calibration = calibration or "PICKUP_UNIT_ID_2"  # Legacy V1 build without --calibration
        sources = ["powermeter/"+board+"/"+name for name in "main init a2d input sampling".split()]
        sources += ["powermeter/power_filter"]
        if board == "sensor_unit_v2": sources += ["powermeter/sensor_unit_v2/ads1115", "front_panel/twi_master"]
        sources += ["delay"] + BUS_SOURCES
        if not meter:
            sources.append("wmv_bus/passive_hold")
        definitions = ["DEVICE_TYPE_POWERMETER_PICKUP" + ("_V2" if board.endswith("v2") else ""),
                       "CLOCK_FREQ_HIGH", "BUS_BASE_ADDR=0" if board.endswith("v2") else "BUS_BASE_ADDR=16",
                       "BUS_RX_QUEUE_SIZE=8" if board.endswith("v2") else "BUS_RX_QUEUE_SIZE=10",
                       "BUS_TX_QUEUE_SIZE=12" if board.endswith("v2") else "BUS_TX_QUEUE_SIZE=10"]
        definitions.append(calibration)
        if not meter:
            definitions += ["WMV_UPDATE_PROTOTYPE", "OPENASC_PASSIVE_HOLD"]
    else:
        raise ValueError(f"Unknown board: {board}")
    if calibration_log:
        definitions.append("CAL_MODE=1")
    if "wmv_bus/protocol" in sources:
        definitions.append("OPENASC_WMV_V2")
        sources.append("wmv_bus/discovery")
        if general_io or board in GENERAL_IO_UPDATES or board=="driver_unit_v2":
            definitions.append(f"WMV_MODEL={BUS_UPDATES[stem]}")
    link_flags = []
    if updates:
        if general_io:
            target = BUS_UPDATES[stem]
            boot, stack = (0x7000, 0x84f) if meter else (0x1e000, 0x10ef)
            if board in ROTATOR_UPDATES:
                definitions.append("F_CPU=7372800UL")
            if board=="driver_unit_v2":
                sources.append("driver_unit_v2/update_state")
            definitions += ["WMV_UPDATE_PROTOTYPE", f"OPENASC_GENERAL_IO={target}"]
            sources.append("bootloader/general_io_app")
        else:
            definitions.append("OPENASC_UPDATES")
            sources.append("wmv_bus/requirements")
            if board=="front_panel":
                definitions += ["OPENASC_GATEWAY", "WMV_UPDATE_PROTOTYPE"]
                sources += ["front_panel/gateway", "front_panel/gateway_port", "front_panel/bus_scan"]
            target, boot, stack = (1, 0x3e000, 0x21ef) if board=="front_panel" else (2, 0x1e000, 0x10ef)
        # Reserve the top 16 bytes of SRAM across the application/loader handoff.
        link_flags = [f"-Wl,--defsym=__stack={stack:#x}"]
    flags = ["-mmcu=" + mcu, "-std=gnu99", "-fgnu89-inline", "-fcommon", "-Os", "-g",
             "-funsigned-char", "-funsigned-bitfields", "-fpack-struct", "-fshort-enums",
             "-ffunction-sections", "-fdata-sections", "-Wall", "-Wextra", "-Wstrict-prototypes", "-Werror",
             "-Wno-deprecated-declarations", "-D__AVR_LIBC_DEPRECATED_ENABLE__", "-D__PROG_TYPES_COMPAT__",
             *[argument for include in includes for argument in ("-I", include.as_posix())]]
    flags += ["-D" + definition for definition in definitions]
    objects = []
    inputs = set()
    log_path = out / "build.log"
    with log_path.open("w", encoding="utf-8") as log:
        def run(args):
            result = subprocess.run([a.as_posix() if isinstance(a, Path) else str(a) for a in args], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            text = result.stdout.decode("utf-8", errors="replace")
            log.write(text)
            log.flush()
            if result.returncode:
                print(text[-6000:])
                raise SystemExit(f"Build failed; details: {log_path}")
            return text
        boot_sources = ["bootloader/avr", "bootloader/loader", "bootloader/update"] if updates else []
        if meter:
            boot_sources = ["bootloader/meter_avr"]
        elif general_io:
            boot_sources = ["wmv_bus/bus_usart", "wmv_bus/protocol", "bootloader/general_io_avr",
                            "bootloader/general_io", "bootloader/bus_pages", "bootloader/update"]
        boot_objects = []
        for i, source in enumerate(sources + boot_sources):
            in_boot = i >= len(sources)
            obj = out / (("loader_" if general_io and in_boot else "") + source.replace("/", "_") + ".o")
            dependency = obj.with_suffix(".d")
            extra = ["-fno-jump-tables"] if in_boot else []
            if general_io and in_boot:
                extra += ["-UWMV_UPDATE_PROTOTYPE", "-DOPENASC_WMV_BOOT", "-mcall-prologues",
                          "-UBUS_RX_QUEUE_SIZE", "-UBUS_TX_QUEUE_SIZE",
                          "-DBUS_RX_QUEUE_SIZE=1", "-DBUS_TX_QUEUE_SIZE=1"]
            run([compiler, *flags, *extra, "-MMD", "-MF", dependency, "-MT", "firmware",
                 "-c", ROOT / "uC" / (source + ".c"), "-o", obj])
            dependencies = dependency.read_text().replace("\\\n", " ").partition(":")[2]
            if os.name == "nt":
                # Atmel Studio emits mixed path separators in .d files.
                # Preserve make's escapes for spaces and # in file names.
                dependencies = re.sub(r"\\(?=[^\s#])", "/", dependencies)
            for name in shlex.split(dependencies):
                try:
                    path = Path(name).resolve()
                    if not path.is_file():
                        raise SystemExit(f"Invalid compiler dependency: {name}")
                    inputs.add(path.relative_to(ROOT).as_posix())
                except ValueError:
                    pass  # Compiler/system headers are not repository files.
            (boot_objects if in_boot else objects).append(obj)
        elf = out / ((stem if updates else board) + ".elf")
        diagnostic_libs = ["-Wl,-u,vfprintf", "-lprintf_flt"] if calibration_log else []
        keep = (["-Wl,-u,gi_group_marker"] if general_io else
                ["-Wl,-u,wmv_requirements"] if updates else [])
        run([compiler, "-mmcu=" + mcu, *objects, *link_flags, *keep, "-Wl,--gc-sections,-Map=" + str(out / (board + ".map")), *diagnostic_libs, "-lm", "-o", elf])
        suffix = compiler.suffix
        run([compiler.with_name("avr-objcopy" + suffix), "-O", "ihex", "-R", ".eeprom", elf, elf.with_suffix(".hex")])
        print(run([compiler.with_name("avr-size" + suffix), "-C", "--mcu=" + mcu, elf]).strip())
        if updates:
            objcopy = compiler.with_name("avr-objcopy"+suffix)
            loader = out / "loader.elf"
            if general_io:
                sections = run([compiler.with_name("avr-size"+suffix), "-A", elf])
                for line in sections.splitlines():
                    if line.startswith(".eeprom") and int(line.split()[1]) > (1024 if meter else 4096)-(160 if board=="driver_unit_v2" else 16):
                        raise SystemExit(f"{board}: configuration overlaps the update hold in EEPROM")
                link_flags.append("-Wl,--relax")
            boot_bytes = 4096 if meter else 8192
            tag_bytes = 12 if board=="driver_unit_v2" else 8
            run([compiler, "-mmcu="+mcu, *boot_objects,
                 *link_flags, f"-Wl,--section-start=.text={boot:#x},--section-start=.boottag={boot+boot_bytes-tag_bytes:#x}",
                 "-Wl,--gc-sections,-u,boot_tag,-Map="+str(out/"loader.map"), "-o", loader])
            run([objcopy, "-O", "ihex", "-R", ".eeprom", loader, loader.with_suffix(".hex")])
            for image in (elf, loader):
                run([objcopy, "-O", "binary", "--gap-fill=0xff", "-R", ".eeprom", image, image.with_suffix(".bin")])
            app, code = elf.with_suffix(".bin").read_bytes(), loader.with_suffix(".bin").read_bytes()
            if general_io and (app.count(b"OASCGP")!=1 or b"OASCGP"+bytes([1,target]) not in app):
                raise SystemExit(f"{board}: missing or ambiguous group-update marker")
            if board=="driver_unit_v2" and (code[-12:-8]!=b"MS01" or
                    b"OASCGP"+bytes([1,target])+b"OASCM1" not in app):
                raise SystemExit("Driver V2 needs matching application and loader SYNC support")
            if not general_io and app.count(b"OASCWMV") != 1:
                raise SystemExit(f"{board}: missing or ambiguous WMV compatibility requirements")
            entry = 2 * (int.from_bytes(app[2:4], "little") + ((app[0] & 1) << 16)) if app else 0
            if (not (4 <= entry < len(app) <= boot-256) or len(app)%2 or
                    app[:2] not in (b"\x0c\x94", b"\x0d\x94")):
                raise SystemExit(f"{board}: invalid application or overlap with the manifest/boot section")
            prefix = b"OASC"+bytes([1,target])
            if len(code)!=boot_bytes or code[-8:]!=prefix+(b"B3" if general_io else b"BL") or code[:2]==b"\xff\xff":
                raise SystemExit(f"{board}: invalid boot section, tag or origin")
            header = prefix + struct.pack("<HI", 2 if general_io else 0, len(app))
            header += struct.pack("<I", zlib.crc32(header+app))
            # The ISP and update paths use identical application and manifest bytes.
            combined = app.ljust(boot-256,b"\xff")+header.ljust(256,b"\xff")+code
            (out/"install.bin").write_bytes(combined)
            run([objcopy, "-I", "binary", "-O", "ihex", out/"install.bin", out.parent/(stem+"-isp.hex")])
            (out.parent/(stem+".ascfw")).write_bytes(header+app)
            print(f"{stem}: {len(app)} application bytes, boot section at {boot:#x}, CRC {zlib.crc32(header[:12]+app):08x}")
    (out / "inputs.json").write_text(json.dumps({
        "board": board, "mcu": mcu, "calibration": calibration if board in SENSOR_CALIBRATIONS else None,
        "calibration_log": calibration_log,
        "definitions": definitions, "sources": ["uC/"+s+".c" for s in sources + boot_sources],
        "inputs": sorted(inputs),
    }, indent=2)+"\n", encoding="utf-8")
    print(f"{board}: built; diagnostics in {log_path}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board", choices=[*PRIMARY_BOARDS, *PERIPHERAL_BOARDS, "rotator_rs232_bench", "support_op", "peripherals", "everything", "all", "updates", "general-io-updates", "bus-updates"], default="all", nargs="?")
    parser.add_argument("--compiler")
    parser.add_argument("--calibration", choices=CALIBRATIONS, help="V1 accepts ID 1 or 2 (default 2). Required for V2. In aggregate builds this selects only the V2 calibration.")
    parser.add_argument("--calibration-log", action="store_true", help="Sensor diagnostic build: send calibration text as framed WMV messages")
    args = parser.parse_args()
    if args.calibration_log and args.board not in SENSOR_CALIBRATIONS:
        parser.error("--calibration-log requires sensor_unit or sensor_unit_v2")
    compiler = compiler_path(args.compiler)
    if args.board == "bus-updates":
        for name in BUS_UPDATES:
            board, calibration = PICKUP_BUILDS.get(name,(name,None))
            build(board,compiler,calibration=calibration,updates=True)
        sys.exit(0)
    if args.board == "general-io-updates":
        for board in GENERAL_IO_UPDATES:
            build(board,compiler,updates=True)
        sys.exit(0)
    if args.board == "updates":
        for board in ("motherboard", "front_panel"):
            build(board, compiler, updates=True)
        sys.exit(0)
    boards = PRIMARY_BOARDS + PERIPHERAL_BOARDS if args.board == "everything" else PRIMARY_BOARDS if args.board == "all" else PERIPHERAL_BOARDS if args.board == "peripherals" else [args.board]
    for board in boards:
        calibration = args.calibration if board == "sensor_unit_v2" or args.board == "sensor_unit" else None
        build(board, compiler, calibration, args.calibration_log)
