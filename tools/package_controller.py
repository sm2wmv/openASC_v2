#!/usr/bin/env python3
"""Package an existing release build with its matching Qt 6 / MinGW runtime."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qt-bin", type=Path, required=True, help="bin directory of the Qt installation used to build")
    parser.add_argument("--compiler-bin", type=Path, required=True, help="matching MinGW bin directory")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/controller-release")
    parser.add_argument("--output", type=Path, default=ROOT / "build/openASC_Controller_v2_windows_x64")
    args = parser.parse_args()
    output = args.output.resolve()
    archive = output.with_suffix(".zip")
    executable = args.build_dir.resolve() / "openASC_Controller_v2.exe"
    deploy = args.qt_bin.resolve() / "windeployqt.exe"
    for path in (executable, deploy, args.compiler_bin / "libstdc++-6.dll"):
        if not path.is_file():
            parser.error(f"Required build/runtime file missing: {path}")
    if archive.exists() or (output.exists() and any(output.iterdir())):
        parser.error("Choose an empty output directory with --output; existing packages/settings are preserved.")
    output.mkdir(parents=True, exist_ok=True)
    shutil.copy2(executable, output / executable.name)
    for name in ("leds", "maps"):
        shutil.copytree(ROOT / "c/openASC_Controller_v2/bin" / name, output / name)
    env = dict(os.environ)
    env["PATH"] = str(args.qt_bin.resolve()) + os.pathsep + str(args.compiler_bin.resolve()) + os.pathsep + env.get("PATH", "")
    # Qt 6.5's MinGW deploy tool can classify release plugins as debug from
    # their PE debug metadata. Deploy libraries normally and explicitly select
    # the unsuffixed plugins from the same Qt installation as the build.
    subprocess.run([str(deploy), "--qtpaths", str(args.qt_bin.resolve() / "qtpaths.exe"),
                    "--release", "--compiler-runtime", "--no-plugins", "--no-translations",
                    str(output / executable.name)], env=env, check=True)
    plugins = args.qt_bin.resolve().parent / "plugins"
    for name in ("platforms/qwindows.dll", "imageformats/qgif.dll", "imageformats/qico.dll",
                 "imageformats/qjpeg.dll", "styles/qwindowsvistastyle.dll",
                 "networkinformation/qnetworklistmanager.dll"):
        target = output / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(plugins / name, target)
    for name in ("Qt6Core.dll", "Qt6Gui.dll", "Qt6Widgets.dll", "Qt6Network.dll",
                 "platforms/qwindows.dll", "libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"):
        if not (output / name).is_file():
            raise RuntimeError(f"Deployment is incomplete: {name}")
    (output / "qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=.\n", encoding="utf-8")
    (output / "README-test.txt").write_text(
        "openASC Controller v2 - Windows x64 test build\n\n"
        "Extract the entire ZIP into a writable folder and run openASC_Controller_v2.exe.\n"
        "Keep the DLLs, platforms, leds and maps folders beside the EXE. Qt installation is not required.\n"
        "In Settings > Network, enter your panel hostname or IP address and its TCP port.\n"
        "DNS lookup is automatic; Disconnect cancels a lookup or connection attempt.\n"
        "The optional power-meter gateway accepts hostnames too.\n"
        "The configurable user-inactivity disconnect remains enabled by default.\n\n"
        "Settings are saved locally in settings.ini and rotator_settings.ini.\n"
        "This package contains no station configuration or credentials.\n"
        "For an existing installation, back up your INI files before copying them here.\n"
        "This is a software-tested candidate; compatibility with your physical station still needs testing.\n",
        encoding="utf-8")
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    dirty = bool(subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT))
    (output / "BUILD_INFO.txt").write_text(f"Source: https://github.com/sm2wmv/openASC_v2\nCommit: {revision}\nUncommitted changes: {dirty}\n", encoding="utf-8")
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
