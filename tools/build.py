"""Reproducible AVR builds. Never programs hardware. Python standard library only."""
import argparse
import json
import os
from pathlib import Path
import shutil
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
FRONT = "main application amplifier_presets input_actions station_status shutdown runtime init usart ks0108 glcd glcd_mirror fonts view_model remote_stream net_engine radio_interface cat_stream cat_preamp cat_power frequency_display setup_stream configuration route_codec output_routes sequencer ptt_engine led_control interrupt_handler eeprom ds1307 computer_interface antenna_ctrl antenna_actions rotator_commands band_ctrl eeprom_m24 menu rotary_encoder event_handler remote_control sub_menu powermeter errors display_handler ethernet ethernet_io panel_status controller_remote bus_service".split()
PRIMARY_BOARDS = ["front_panel", "motherboard", "driver_unit_v2"]
PERIPHERAL_BOARDS = ["rotator_sj2w", "rotator_sj2w_genio", "rotator_sk3w",
                     "rotator_rs232_alfaspid", "rotator_rs232_prosistel", "rotator_rs232_green_heron",
                     "general_io_sk3w", "sensor_unit", "sensor_unit_v2", "finnpa"]
BUS_SOURCES = "wmv_bus/maintenance wmv_bus/bus wmv_bus/bus_usart wmv_bus/bus_ping wmv_bus/protocol".split()
QPN_SOURCES = "qpn/source/qepn qpn/source/qfn qpn/source/qfn_init".split()
CALIBRATIONS = ["PICKUP_UNIT_ID_1", "PICKUP_UNIT_ID_2", *["PICKUP_UNIT_ID_SK3W_"+band for band in ("160M", "80M", "40M", "20M", "15M", "10M")]]


def compiler_path(explicit):
    candidates = [explicit, os.environ.get("AVR_CC"), shutil.which("avr-gcc"),
                  "C:/WinAVR-20100110/bin/avr-gcc.exe"]
    for candidate in candidates:
        if candidate and Path(candidate).is_file():
            return Path(candidate)
    raise SystemExit("AVR compiler missing: set AVR_CC or pass --compiler")


def build(board, compiler, calibration=None, calibration_log=False):
    if board == "sensor_unit_v2" and calibration not in CALIBRATIONS:
        raise SystemExit("sensor_unit_v2 requires --calibration matching the physical pickup; no default is assumed")
    if calibration_log and board not in ("sensor_unit", "sensor_unit_v2"):
        raise SystemExit("Calibration logging applies only to power-meter sensors")
    out = ROOT / "build" / (board + ("_"+calibration if board == "sensor_unit_v2" else "") + ("_calibration" if calibration_log else ""))
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env["PATH"] = str(compiler.parent) + os.pathsep + env.get("PATH", "")
    includes = [ROOT / "uC" / board, ROOT / "uC"]
    if board == "front_panel":
        mcu = "atmega2560"
        sources = ["front_panel/" + name for name in FRONT]
        sources += "front_panel/twi_master delay queue internal_comm serial_link event_queue wmv_bus/bus wmv_bus/bus_usart wmv_bus/bus_ping wmv_bus/protocol".split()
        definitions = "DEVICE_TYPE_MAIN_FRONT_UNIT SL_PAYLOAD_MAX=15 BUS_BASE_ADDR=0 BUS_RX_QUEUE_SIZE=8 BUS_TX_QUEUE_SIZE=12 EVENT_LIST_SIZE=7 INTERNAL_COMM_TX_QUEUE_SIZE=14 INTERNAL_COMM_RX_QUEUE_SIZE=7".split()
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
    elif board.startswith("rotator_rs232_"):
        mcu = "atmega128"
        sources = ["rotator_rs232/"+name for name in "main init usart rotor_protocol".split()] + ["delay"] + BUS_SOURCES
        definitions = ["DEVICE_TYPE_ROTATOR_UNIT_RS232", "CLOCK_FREQ_LOW", "BUS_BASE_ADDR=10",
                       "BUS_RX_QUEUE_SIZE=8", "BUS_TX_QUEUE_SIZE=12", "ALFASPID=0", "PROSISTEL=1", "GREEN_HERON=2",
                       "ROTATOR="+board[len("rotator_rs232_"):].upper()]
    elif board == "finnpa":
        mcu = "atmega2560"
        sources = ["amplifiers/finnpa/ctrl_board/"+name for name in "main controller presets init usart motor_control a2d ext_control".split()] + BUS_SOURCES
        includes = [ROOT/"uC/amplifiers/finnpa/ctrl_board", ROOT/"uC"]
        definitions = "DEVICE_TYPE_AMP_CTRL_BOARD2 CLOCK_FREQ_HIGH BUS_BASE_ADDR=0 BUS_RX_QUEUE_SIZE=8 BUS_TX_QUEUE_SIZE=12".split()
    elif board == "general_io_sk3w":
        mcu = "atmega128"
        sources = ["general_io/sk3w_power_amp_ctrl/"+name for name in "main controller pa bus_handler bsp config".split()]
        sources += ["misc/eeprom", "i2c", "delay", "wmv_bus/bus_ascii_cmd"] + BUS_SOURCES + QPN_SOURCES
        includes = [ROOT/"uC/general_io/sk3w_power_amp_ctrl", ROOT/"uC/misc", ROOT/"uC/qpn/include", ROOT/"uC"]
        definitions = "DEVICE_TYPE_GENERAL_IO CLOCK_FREQ_HIGH BUS_BASE_ADDR=0 BUS_RX_QUEUE_SIZE=10 BUS_TX_QUEUE_SIZE=30".split()
    elif board in ("sensor_unit", "sensor_unit_v2"):
        mcu = "atmega32"
        sources = ["powermeter/"+board+"/"+name for name in "main init a2d input".split()]
        if board == "sensor_unit_v2": sources += ["powermeter/sensor_unit_v2/ads1115", "front_panel/twi_master"]
        sources += ["delay"] + BUS_SOURCES
        definitions = ["DEVICE_TYPE_POWERMETER_PICKUP" + ("_V2" if board.endswith("v2") else ""),
                       "CLOCK_FREQ_HIGH", "BUS_BASE_ADDR=0" if board.endswith("v2") else "BUS_BASE_ADDR=16",
                       "BUS_RX_QUEUE_SIZE=8" if board.endswith("v2") else "BUS_RX_QUEUE_SIZE=10",
                       "BUS_TX_QUEUE_SIZE=12" if board.endswith("v2") else "BUS_TX_QUEUE_SIZE=10"]
        if board == "sensor_unit_v2": definitions.append(calibration)
    else:
        raise ValueError(f"Unknown board: {board}")
    if calibration_log:
        definitions.append("CAL_MODE=1")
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
        for source in sources:
            obj = out / (source.replace("/", "_") + ".o")
            dependency = obj.with_suffix(".d")
            run([compiler, *flags, "-MMD", "-MF", dependency, "-MT", "firmware",
                 "-c", ROOT / "uC" / (source + ".c"), "-o", obj])
            dependencies = dependency.read_text().replace("\\\n", " ").partition(":")[2]
            for name in shlex.split(dependencies):
                try:
                    path = Path(name).resolve()
                    if not path.is_file():
                        raise SystemExit(f"Invalid compiler dependency: {name}")
                    inputs.add(path.relative_to(ROOT).as_posix())
                except ValueError:
                    pass  # Compiler/system headers are not repository files.
            objects.append(obj)
        elf = out / (board + ".elf")
        diagnostic_libs = ["-Wl,-u,vfprintf", "-lprintf_flt"] if calibration_log else []
        run([compiler, "-mmcu=" + mcu, *objects, "-Wl,--gc-sections,-Map=" + str(out / (board + ".map")), *diagnostic_libs, "-lm", "-o", elf])
        suffix = compiler.suffix
        run([compiler.with_name("avr-objcopy" + suffix), "-O", "ihex", "-R", ".eeprom", elf, elf.with_suffix(".hex")])
        print(run([compiler.with_name("avr-size" + suffix), "-C", "--mcu=" + mcu, elf]).strip())
    (out / "inputs.json").write_text(json.dumps({
        "board": board, "mcu": mcu, "calibration": calibration if board == "sensor_unit_v2" else None,
        "calibration_log": calibration_log,
        "definitions": definitions, "sources": ["uC/"+s+".c" for s in sources],
        "inputs": sorted(inputs),
    }, indent=2)+"\n", encoding="utf-8")
    print(f"{board}: built; diagnostics in {log_path}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board", choices=[*PRIMARY_BOARDS, *PERIPHERAL_BOARDS, "support_op", "peripherals", "everything", "all"], default="all", nargs="?")
    parser.add_argument("--compiler")
    parser.add_argument("--calibration", choices=CALIBRATIONS, help="Required for sensor_unit_v2; select the physical pickup's existing calibration")
    parser.add_argument("--calibration-log", action="store_true", help="Sensor diagnostic build: send calibration text as framed WMV messages")
    args = parser.parse_args()
    if args.calibration_log and args.board not in ("sensor_unit", "sensor_unit_v2"):
        parser.error("--calibration-log requires sensor_unit or sensor_unit_v2")
    compiler = compiler_path(args.compiler)
    boards = PRIMARY_BOARDS + PERIPHERAL_BOARDS if args.board == "everything" else PRIMARY_BOARDS if args.board == "all" else PERIPHERAL_BOARDS if args.board == "peripherals" else [args.board]
    for board in boards:
        build(board, compiler, args.calibration, args.calibration_log)
