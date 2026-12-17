#!/usr/bin/env python3
"""Package the Qt 6 Configurator with matching Windows/MinGW DLLs and plugins."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import zipfile
from package_controller import ROOT, copy_dependencies


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qt-bin", type=Path, required=True)
    parser.add_argument("--compiler-bin", type=Path, required=True)
    parser.add_argument("--serialport-bin", type=Path, help="Matching QtSerialPort bin, if built separately")
    parser.add_argument("--qt-licenses", type=Path, required=True, help="LICENSES directory from the matching Qt source")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/configurator-release")
    parser.add_argument("--output", type=Path, default=ROOT / "build/openASC_Configurator_v2_windows_x64")
    args = parser.parse_args()
    qt_bin, compiler_bin = args.qt_bin.resolve(), args.compiler_bin.resolve()
    extra_bins = [args.serialport_bin.resolve()] if args.serialport_bin else []
    output = args.output.resolve()
    archive = output.with_suffix(".zip")
    executable = args.build_dir.resolve() / "openASC_Configurator.exe"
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
        "Use the matching 2.1.7-dev front-panel firmware (setup/readback capability 9)\n"
        "for writing settings, including the SK3W buttons option under TX Antennas.\n"
        "Earlier INIs and box readbacks can still be imported. This visual update does\n"
        "not change the EEPROM layout, settings format or bus protocol.\n\n"
        "Put the box in configuration mode. Select its serial port and choose Device > Connect.\n"
        "Device > Read settings from box fills the GUI. Review the values, then File > Save\n"
        "creates an INI file. Readback requires the updated v2 front-panel firmware.\n"
        "Only the front panel needs updating for this feature; the WMV bus protocol is unchanged.\n"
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
