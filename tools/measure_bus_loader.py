"""Estimate ATmega128 boot space with the existing WMV and flash code.

Link only, with an inert entry point and no HEX output. This measures code
reuse, not a runnable driver bootloader. See docs/WMV_FIRMWARE_UPDATES.md.
"""
import os
from pathlib import Path
import subprocess
import tempfile

from build import ROOT, compiler_path


def measure():
    cc = compiler_path(None).resolve()
    env = dict(os.environ)
    env["PATH"] = str(cc.parent) + os.pathsep + env.get("PATH", "")
    size = cc.with_name(cc.name.replace("gcc", "size"))
    flags = ["-mmcu=atmega128", "-Os", "-std=gnu99", "-fgnu89-inline",
             "-funsigned-char", "-funsigned-bitfields", "-fshort-enums", "-fpack-struct",
             "-ffunction-sections", "-fdata-sections", "-fno-jump-tables", "-mcall-prologues",
             "-IuC", "-IuC/driver_unit_v2", "-DDEVICE_TYPE_DRIVER_UNIT_V2",
             "-DCLOCK_FREQ_HIGH", "-DOPENASC_WMV_V2", "-DBUS_BASE_ADDR=0", "-DBUS_RX_QUEUE_SIZE=2",
             "-DBUS_TX_QUEUE_SIZE=2"]
    with tempfile.TemporaryDirectory() as tmp:
        inputs = ["tests/wmv_update/loader_bus.c", "uC/wmv_bus/bus_usart.c", "uC/wmv_bus/protocol.c",
                  "uC/driver_unit_v2/init.c"]
        roots = ["wmv_init", "wmv_receive", "bus_port_init", "init_timer_2"]
        # Reuse just the SPM and far-read functions. Garbage collection drops
        # the USB entry point, motherboard pin setup and private serial code.
        spm = Path(tmp) / "spm.o"
        subprocess.run([cc, *flags, "-Dmain=unused_usb_main", "-c", "uC/bootloader/avr.c",
                        "-o", spm], env=env, cwd=ROOT, check=True)
        flash_code = [spm, "uC/bootloader/update.c"]
        full = ["-DMEASURE_FULL_WMV"]
        for label, extra, symbols in [
            ("WMV", full, ["wmv_send"]),
            ("WMV + reference flash engine", full + flash_code, ["wmv_send", "fw_process", "fw_bootable"]),
            ("Restricted WMV + reference flash engine", flash_code, ["fw_process", "fw_bootable"]),
            ("Restricted WMV + pages + flash and boot verification",
             [*flash_code, "uC/bootloader/bus_pages.c"], ["handle_page", "fw_bootable"]),
        ]:
            # Keep 16 KiB available for this inert size probe. The full model
            # can exceed 8 KiB. Only build.py links installable loaders at 1E000.
            elf = Path(tmp) / "probe.elf"
            subprocess.run([cc, *flags, *inputs, *extra,
                            "-Wl,--gc-sections,--relax,--section-start=.text=0x1c000",
                            *["-Wl,-u," + symbol for symbol in roots + symbols], "-o", elf],
                           env=env, cwd=ROOT, check=True)
            data = subprocess.check_output([size, elf], env=env, text=True)
            text_size, initialized, bss = map(int, data.splitlines()[1].split()[:3])
            flash = text_size + initialized
            print(f"{label}: {flash} bytes flash ({8192-flash:+d} left), "
                  f"{initialized+bss} bytes static RAM before update state and stack")


if __name__ == "__main__":
    measure()
