"""Reproducible AVR builds. Never programs hardware. Python standard library only."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
FRONT = "main application input_actions station_status shutdown runtime init usart ks0108 glcd glcd_mirror fonts view_model remote_stream net_engine radio_interface cat_stream cat_preamp cat_power frequency_display setup_stream configuration route_codec output_routes sequencer ptt_engine led_control interrupt_handler eeprom ds1307 computer_interface antenna_ctrl antenna_actions rotator_commands band_ctrl eeprom_m24 menu rotary_encoder event_handler remote_control sub_menu powermeter errors display_handler ethernet ethernet_io panel_status bus_service".split()


def compiler_path(explicit):
    candidates = [explicit, os.environ.get("AVR_CC"), shutil.which("avr-gcc"),
                  "C:/WinAVR-20100110/bin/avr-gcc.exe"]
    for candidate in candidates:
        if candidate and Path(candidate).is_file():
            return Path(candidate)
    raise SystemExit("AVR compiler missing: set AVR_CC or pass --compiler")


def build(board, compiler):
    out = ROOT / "build" / board
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env["PATH"] = str(compiler.parent) + os.pathsep + env.get("PATH", "")
    if board == "front_panel":
        mcu = "atmega2560"
        sources = ["front_panel/" + name for name in FRONT]
        sources += "front_panel/twi_master delay queue internal_comm serial_link event_queue wmv_bus/bus wmv_bus/bus_usart wmv_bus/bus_ping wmv_bus/protocol".split()
        definitions = "DEVICE_TYPE_MAIN_FRONT_UNIT SL_PAYLOAD_MAX=15 BUS_BASE_ADDR=0 BUS_RX_QUEUE_SIZE=8 BUS_TX_QUEUE_SIZE=12 EVENT_LIST_SIZE=7 INTERNAL_COMM_TX_QUEUE_SIZE=14 INTERNAL_COMM_RX_QUEUE_SIZE=7".split()
    elif board == "motherboard":
        mcu = "atmega128"
        sources = "motherboard/main motherboard/init motherboard/usart motherboard/controller motherboard/keyboard motherboard/ps2_decoder internal_comm comm_interface serial_link".split()
        definitions = "DEVICE_TYPE_MAIN_MOTHERBOARD_UNIT COMM_UART_INTERFACE1 INTERNAL_COMM_TX_QUEUE_SIZE=15 INTERNAL_COMM_RX_QUEUE_SIZE=15 COMM_INTERFACE_TX_QUEUE_SIZE=20 COMM_INTERFACE_RX_QUEUE_SIZE=20".split()
    else:
        mcu = "atmega128"
        sources = "driver_unit_v2/main driver_unit_v2/control driver_unit_v2/init delay wmv_bus/bus wmv_bus/bus_usart wmv_bus/bus_ping wmv_bus/protocol".split()
        definitions = "DEVICE_TYPE_DRIVER_UNIT_V2 CLOCK_FREQ_HIGH BUS_BASE_ADDR=0 BUS_RX_QUEUE_SIZE=10 BUS_TX_QUEUE_SIZE=10".split()
    flags = ["-mmcu=" + mcu, "-std=gnu99", "-fgnu89-inline", "-fcommon", "-Os", "-g",
             "-funsigned-char", "-funsigned-bitfields", "-fpack-struct", "-fshort-enums",
             "-ffunction-sections", "-fdata-sections", "-Wall", "-Wextra", "-Wstrict-prototypes", "-Werror",
             "-Wno-deprecated-declarations", "-D__AVR_LIBC_DEPRECATED_ENABLE__", "-D__PROG_TYPES_COMPAT__",
             "-I", str(ROOT / "uC"), "-I", str(ROOT / "uC" / board)]
    flags += ["-D" + definition for definition in definitions]
    objects = []
    log_path = out / "build.log"
    with log_path.open("w", encoding="utf-8") as log:
        def run(args):
            result = subprocess.run([str(a) for a in args], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            text = result.stdout.decode("utf-8", errors="replace")
            log.write(text)
            log.flush()
            if result.returncode:
                print(text[-6000:])
                raise SystemExit(f"Build failed; details: {log_path}")
            return text
        for source in sources:
            obj = out / (source.replace("/", "_") + ".o")
            run([compiler, *flags, "-c", ROOT / "uC" / (source + ".c"), "-o", obj])
            objects.append(obj)
        elf = out / (board + ".elf")
        run([compiler, "-mmcu=" + mcu, *objects, "-Wl,--gc-sections,-Map=" + str(out / (board + ".map")), "-lm", "-o", elf])
        suffix = compiler.suffix
        run([compiler.with_name("avr-objcopy" + suffix), "-O", "ihex", "-R", ".eeprom", elf, elf.with_suffix(".hex")])
        print(run([compiler.with_name("avr-size" + suffix), "-C", "--mcu=" + mcu, elf]).strip())
    print(f"{board}: built; diagnostics in {log_path}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board", choices=["front_panel", "motherboard", "driver_unit_v2", "all"], default="all", nargs="?")
    parser.add_argument("--compiler")
    args = parser.parse_args()
    compiler = compiler_path(args.compiler)
    for board in (["front_panel", "motherboard", "driver_unit_v2"] if args.board == "all" else [args.board]):
        build(board, compiler)
