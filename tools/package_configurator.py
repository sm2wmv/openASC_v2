#!/usr/bin/env python3
"""Package the Qt 6 Configurator with matching Windows/MinGW DLLs and plugins."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import zipfile
from package_controller import ROOT, copy_dependencies
from build import BUS_UPDATES, PERIPHERAL_BOARDS, SENSOR_CALIBRATIONS


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qt-bin", type=Path, required=True)
    parser.add_argument("--compiler-bin", type=Path, required=True)
    parser.add_argument("--serialport-bin", type=Path, help="Matching QtSerialPort bin, if built separately")
    parser.add_argument("--qt-licenses", type=Path, required=True, help="LICENSES directory from the matching Qt source")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/configurator-release")
    parser.add_argument("--output", type=Path, default=ROOT / "build/openASC_Configurator_v2_windows_x64")
    parser.add_argument("--updates", action="store_true", help="Include the paired ISP and remote update files from tools/build.py updates")
    parser.add_argument("--bus-updates", action="store_true", help="Include USB gateway, Driver V2 and General I/O images")
    parser.add_argument("--bus-peripherals", action="store_true", help="Also include WMV2 ISP-only images for the remaining peripherals")
    args = parser.parse_args()
    if args.bus_peripherals:
        args.bus_updates = True
    if args.bus_updates:
        args.updates = True
    qt_bin, compiler_bin = args.qt_bin.resolve(), args.compiler_bin.resolve()
    extra_bins = [args.serialport_bin.resolve()] if args.serialport_bin else []
    output = args.output.resolve()
    archive = output.with_suffix(".zip")
    executable = args.build_dir.resolve() / "openASC_Configurator.exe"
    images = []
    if args.updates:
        for board in ("front_panel", "motherboard"):
            images.extend(ROOT/"build/updates"/(board+suffix) for suffix in ("-isp.hex", ".ascfw"))
        if args.bus_updates:
            for board in BUS_UPDATES:
                images.extend(ROOT/"build/bus-updates"/(board+suffix) for suffix in ("-isp.hex", ".ascfw"))
        for image in images:
            if not image.is_file():
                parser.error(f"Missing {image}. Run tools/build.py updates first.")
    peripherals = []
    if args.bus_updates:
        for name, profile in BUS_UPDATES.items():
            package = (ROOT/"build/bus-updates"/(name+".ascfw")).read_bytes()
            app = package[16:]
            if (package[:8] != b"OASC"+bytes([1,profile,2,0]) or app.count(b"OASCGP")!=1
                    or b"OASCGP"+bytes([1,profile]) not in app):
                parser.error(f"Rebuild {name} with group update support using tools/build.py bus-updates")
        info = json.loads((ROOT/"build/updates/front_panel/inputs.json").read_text())
        if not {"OPENASC_GATEWAY","OPENASC_WMV_V2"}.issubset(info["definitions"]):
            parser.error("Build the WMV2 gateway front panel first")
    if args.bus_peripherals:
        for name in PERIPHERAL_BOARDS:
            if name in BUS_UPDATES:
                continue
            for calibration in SENSOR_CALIBRATIONS.get(name, [None]):
                stem = name+("_"+calibration if calibration else "")
                directory = ROOT/"build"/stem
                if not (directory/"inputs.json").is_file() or not (directory/(name+".hex")).is_file():
                    parser.error(f"Build the matching WMV2 profile for {stem} first")
                info = json.loads((directory/"inputs.json").read_text())
                if (info["board"]!=name or info["calibration"]!=calibration or
                    info["calibration_log"] or "OPENASC_WMV_V2" not in info["definitions"]):
                    parser.error(f"Build the matching WMV2 profile for {stem} first")
                if calibration and (not {calibration, "WMV_UPDATE_PROTOTYPE", "OPENASC_PASSIVE_HOLD"}.issubset(info["definitions"])
                                    or "uC/wmv_bus/passive_hold.c" not in info.get("sources", [])):
                    parser.error(f"Rebuild {stem} with power meter hold support")
                peripherals.append((directory/(name+".hex"),stem+".hex"))
    for path in (executable, qt_bin / "Qt6Core.dll", compiler_bin / "objdump.exe",
                 args.qt_licenses / "LGPL-3.0-only.txt"):
        if not path.is_file():
            parser.error(f"Required build/runtime/license file missing: {path}")
    if not any((directory / "Qt6SerialPort.dll").is_file() for directory in [qt_bin, *extra_bins]):
        parser.error("Qt6SerialPort.dll is missing; install/build the module matching the Qt version used to compile.")
    if archive.exists() or (output.exists() and any(output.iterdir())):
        parser.error("Choose an empty --output directory; existing packages and settings are preserved.")
    output.mkdir(parents=True, exist_ok=True)
    shutil.copy2(executable, output / executable.name)
    if args.updates:
        (output/"Firmware").mkdir()
        for image in images:
            shutil.copy2(image, output/"Firmware")
        if peripherals:
            folder = output/"Firmware"/"ISP-only"
            folder.mkdir()
            for source, name in peripherals:
                shutil.copy2(source,folder/name)
        shutil.copy2(ROOT/"docs/FIRMWARE_UPDATES.md",output)
        if args.bus_updates:
            shutil.copy2(ROOT/"docs/START-HERE.txt", output)
            for name in ("BUS_UPDATES", "DRIVER_TIMING", "GENERAL_IO_BOOTLOADER", "WMV_FIRMWARE_UPDATES", "WMV_PROTOCOL", "PERIPHERAL_FIRMWARE"):
                shutil.copy2(ROOT/"docs"/(name+".md"),output)
    for icon in (ROOT / "c/openASC_Configurator/bin").glob("*.ico"):
        shutil.copy2(icon, output / icon.name)
    plugins = qt_bin.parent / "plugins"
    for name in ("platforms/qwindows.dll", "imageformats/qico.dll", "styles/qwindowsvistastyle.dll",
                 "networkinformation/qnetworklistmanager.dll"):
        target = output / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(plugins / name, target)
    for name in ("opengl32sw.dll", "D3Dcompiler_47.dll"):
        if (qt_bin / name).is_file():
            shutil.copy2(qt_bin / name, output / name)
    env = dict(os.environ)
    env["PATH"] = os.pathsep.join(map(str, [*extra_bins, qt_bin, compiler_bin])) + os.pathsep + env.get("PATH", "")
    # The PE import walker is also used by the Controller packager. It avoids
    # Qt 6.5 windeployqt's release/debug misclassification and checks every import.
    copy_dependencies(output, qt_bin, compiler_bin, env, executable.name, extra_bins)
    for name in ("Qt6Core.dll", "Qt6Gui.dll", "Qt6Widgets.dll", "Qt6Network.dll", "Qt6SerialPort.dll",
                 "platforms/qwindows.dll", "libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"):
        if not (output / name).is_file():
            raise RuntimeError(f"Deployment is incomplete: {name}")
    (output / "qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=.\nLibraries=.\nBinaries=.\n", encoding="utf-8")
    shutil.copytree(args.qt_licenses, output / "licenses/Qt")
    shutil.copy2(ROOT / "c/openASC_Configurator/COPYING", output / "licenses/openASC-Configurator.txt")
    for name in ("gcc", "mingw-w64", "winpthreads"):
        source = compiler_bin.parent / "licenses" / name
        if source.is_dir():
            shutil.copytree(source, output / "licenses" / name)
    (output / "README-test.txt").write_text(
        "openASC Configurator v2 - Windows x64 test build\n\n"
        "Extract the entire ZIP into a writable folder and run openASC_Configurator.exe.\n"
        "Keep the DLLs, icons and plugin folders alongside it; Qt installation is not needed.\n\n"
        "This edition has a dark theme, compact inputs, wider antenna names and settings\n"
        "tabs that fit without page scrollbars. The unused Multiband controls are removed;\n"
        "existing INIs still load with their legacy flags preserved.\n\n"
        "Writing settings requires the matching front-panel firmware with readback 10.\n"
        "Earlier INIs and box readbacks can still be imported.\n\n"
        "Firmware updates require the one-time ISP installation on both boards.\n"
        "Read FIRMWARE_UPDATES.md in this package or in the repository docs before use.\n"
        "Enter live setup before choosing a trusted .ascfw file under Device > Update firmware.\n"
        "Review the automatic bus compatibility check before updating either local board.\n"
        "For Bus unit updates, read BUS_UPDATES.md before installing the matching gateway kit.\n"
        "Select one follower or Ctrl-click several that use the same firmware file.\n"
        "Group updates require B3 loaders on targets and group hold support across the bus.\n\n"
        "Put the box in configuration mode. Select its serial port and choose Device > Connect.\n"
        "Device > Read settings from box fills the GUI. Review the values, then File > Save\n"
        "creates an INI file. Readback requires the updated v2 front-panel firmware.\n"
        "WMV2 requires matching firmware on every bus unit, including bus bootloaders.\n"
        "Device > Send settings still uses the legacy write commands. You can send repeatedly\n"
        "or disconnect and connect another box without restarting the Configurator.\n"
        "The selected port is saved with each INI and restored on load. Refresh rescans ports.\n"
        "A missing saved port remains visible for manual correction.\n\n"
        "Readback recovers settings stored in the box. Editor-only rotator names and stack\n"
        "labels were never stored there: rotators receive labels derived from their addresses.\n"
        "After a failed/cancelled write, reconnect and resend the complete configuration.\n"
        "EEPROM writes are not an atomic whole-device transaction.\n\n"
        "The Configurator reports elapsed transfer time. Updated firmware skips unchanged\n"
        "EEPROM pages; a completely different configuration still needs normal writes.\n"
        "This is a software-tested candidate; physical station testing is still required.\n"
        "No station INI files or credentials are included.\n\n"
        "Source: https://github.com/sm2wmv/openASC_v2 (revision in BUILD_INFO.txt).\n"
        "Qt source: https://download.qt.io/archive/qt/ (use the version in BUILD_INFO.txt).\n"
        "Qt and MinGW license notices are in licenses/.\n", encoding="utf-8")
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    # Local station examples are deliberately untracked and never packaged.
    dirty = bool(subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT))
    version = subprocess.check_output([str(qt_bin / "qmake.exe"), "-query", "QT_VERSION"], env=env, text=True).strip()
    (output / "BUILD_INFO.txt").write_text(
        f"Source: https://github.com/sm2wmv/openASC_v2\nCommit: {revision}\n"
        f"Tracked source changes: {dirty}\nQt: {version}\nSerial: 115200 baud, 8N1, no flow control\n",
        encoding="utf-8")
    files = sorted(path for path in output.rglob("*") if path.is_file())
    manifest = "".join(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(output).as_posix()}\n" for path in files)
    (output / "SHA256SUMS.txt").write_text(manifest, encoding="ascii")
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as package:
        for path in sorted(output.rglob("*")):
            if path.is_file():
                package.write(path, output.name + "/" + path.relative_to(output).as_posix())
    print(f"Portable executable: {output / executable.name}")
    print(f"ZIP: {archive} ({archive.stat().st_size / 1048576:.1f} MiB)")


if __name__ == "__main__":
    main()
