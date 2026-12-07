"""Package the compact panel and matching front firmware; never programs hardware."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import zipfile
from package_controller import copy_dependencies

ROOT = Path(__file__).resolve().parents[1]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verify_hex(path, expected):
    occupied, base, eof = set(), 0, False
    for line in path.read_text(encoding="ascii").splitlines():
        assert not eof and line.startswith(":"), path
        data = bytes.fromhex(line[1:])
        assert len(data) == data[0] + 5 and sum(data) % 256 == 0
        size, address, kind, payload = data[0], int.from_bytes(data[1:3], "big"), data[3], data[4:-1]
        if kind == 0:
            addresses = set(range(base + address, base + address + size))
            assert not occupied.intersection(addresses) and all(0 <= p < 262144 for p in addresses)
            occupied.update(addresses)
        elif kind == 1:
            assert not size and not address
            eof = True
        elif kind in (2, 4):
            assert size == 2 and not address
            base = int.from_bytes(payload, "big") << (4 if kind == 2 else 16)
        elif kind in (3, 5):
            assert size == 4
        else:
            raise AssertionError("Unknown HEX record")
    assert eof and len(occupied) == expected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", choices=("prepare", "seal"))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--qt-bin", type=Path, default=Path("C:/Qt/6.5.0/mingw_64/bin"))
    parser.add_argument("--compiler-bin", type=Path, default=Path("C:/Qt/Tools/mingw1120_64/bin"))
    args = parser.parse_args()
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    assert not subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT), "Commit the tested source first"
    version = re.search(r'#define VERSION "([^"]+)"', (ROOT / "uC/front_panel/version.h").read_text())[1]
    output = args.output.resolve()
    archive = output.with_name(output.name + ".zip")
    if args.stage == "prepare":
        assert not output.exists() and not archive.exists(), "Preserve previous packages"
        output.mkdir(parents=True)
        executable = "openASC_StatusPanel.exe"
        shutil.copy2(ROOT / "build/status-panel" / executable, output / executable)
        env = dict(os.environ)
        env["PATH"] = str(args.qt_bin) + os.pathsep + str(args.compiler_bin) + os.pathsep + env.get("PATH", "")
        for plugin in ("platforms/qwindows.dll", "styles/qwindowsvistastyle.dll", "networkinformation/qnetworklistmanager.dll", "imageformats/qico.dll", "tls/qschannelbackend.dll"):
            target = output / plugin
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(args.qt_bin.parent / "plugins" / plugin, target)
        copy_dependencies(output, args.qt_bin, args.compiler_bin, env, executable)
        (output / "qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=.\nLibraries=.\nBinaries=.\n", encoding="ascii")
        licenses = ROOT.parent / "openASC_v2/build/qt-serialport-source/qtserialport-everywhere-src-6.5.0/LICENSES"
        shutil.copytree(licenses, output / "licenses/Qt")
        shutil.copy2(licenses / "GPL-3.0-only.txt", output / "licenses/openASC-GPL-3.0.txt")
        for name in ("gcc", "mingw-w64", "winpthreads"):
            source = args.compiler_bin.parent / "licenses" / name
            if source.is_dir():
                shutil.copytree(source, output / "licenses" / name)
        firmware = output / "firmware"
        firmware.mkdir()
        for name in ("front_panel.hex", "front_panel.elf", "front_panel.map", "build.log"):
            shutil.copy2(ROOT / "build/front_panel" / name, firmware / name)
        log = (firmware / "build.log").read_text(encoding="utf-8")
        flash, ram = (int(re.search(p, log)[1]) for p in (r"Program:\s+(\d+)", r"Data:\s+(\d+)"))
        verify_hex(firmware / "front_panel.hex", flash)
        assert version.encode() in (firmware / "front_panel.elf").read_bytes(), "Firmware version mismatch"
        (output / "docs").mkdir()
        for name in ("STATUS_PANEL.md", "ETHERNET_CONTROL.md", "WMV_PROTOCOL.md", "DRIVER_UNIT_V2.md"):
            shutil.copy2(ROOT / "docs" / name, output / "docs" / name)
        (output / "examples").mkdir()
        for name in ("rotator_settings_sample.ini", "support_rotator_settings_sample.ini"):
            shutil.copy2(ROOT / "c/openASC_StatusPanel/examples" / name, output / "examples" / name)
        (output / "validation").mkdir()
        for name in ("status-panel-host.log", "status-panel-avr.log", "status-panel-ctest.log", "status-panel-tests.txt", "status-panel-hidpi-tests.txt"):
            raw = (ROOT / "build" / name).read_bytes()
            text = raw.decode("utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig", errors="replace")
            text = re.sub(r"openASC_radio[^\s\"']*\.ini(?:\.bin)?", "private-station-example.ini.bin", text)
            text = "\n".join(line for line in text.splitlines() if not ("QINFO" in line and "stationExamples()" in line))
            (output / "validation" / name).write_text(text + "\n", encoding="utf-8")
        shutil.copytree(ROOT / "build/status-panel/screenshots", output / "validation/screenshots")
        info = dict(package=output.name, source_commit=revision, firmware_version=version,
                    source_url=f"https://github.com/sm2wmv/openASC_v2/tree/{revision}",
                    branch="codex/status-panel", flash_bytes=flash, static_ram_bytes=ram,
                    eeprom_layout=6, configuration_resend_required=False, qt_version="6.5.0",
                    hardware_programmed=False, station_control_commands_sent=False,
                    firmware_sha256=sha(firmware / "front_panel.hex"),
                    validation=dict(firmware_host_suite="passed", qt_tests="passed: normal and high DPI",
                                    avr_build="passed: warnings as errors", hex_and_dependencies="passed",
                                    native_startup="pending"))
        (output / "BUILD_INFO.json").write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
        (output / "README-FIRST.txt").write_text(
            f"openASC Status Panel test package / front-panel {version}\nSource: {revision}\n\n"
            "1. Each box used by the panels needs front-panel 2.1.6-dev or later.\n"
            "   If already running the previous Status Panel package's 2.1.6-dev,\n"
            "   no firmware update is needed; the included firmware is unchanged.\n"
            "   Otherwise update the front panel with firmware/front_panel.hex.\n"
            "   Motherboard, drivers and existing Controller need no update.\n"
            "   EEPROM settings are unchanged from 2.1.5; no settings resend.\n"
            "2. Extract all files and run openASC_StatusPanel.exe. Qt DLLs are included.\n"
            "3. Right-click > Connection and display settings. Enter the box host and\n"
            "   second TCP port (main port + 1, normally 64336).\n"
            "4. Enter the Raspberry Pi bus analyzer HTTP URL (port 8765 by default).\n"
            "   This is the existing bus debugger service; no second USB port is opened.\n"
            "5. Load your rotator_settings.ini for antenna/tower names and array directions.\n"
            "   Optionally load the Configurator INI for custom per-band meter scales.\n\n"
            "Optional: enable the support operator panel and enter its own box host\n"
            "and second port. That box also needs this front-panel firmware.\n"
            "Its RX ANT selection is independent of the complementary main-antenna\n"
            "feed. Configure A4 -> A1 for the 40m BOP variant in feed mapping.\n"
            "The examples folder contains display layouts, not box configurations.\n\n"
            "The panel uses the box's selected pickup address and reads its measured\n"
            "power from the analyzer. No power polls are sent to the box or WMV bus.\n"
            "Click TX/RX, RX ANT, antenna names or the band field to access controls.\n"
            "Hold the left mouse button and drag anywhere to move each panel.\n"
            "Right-click for settings, Keep on top, and close.\n"
            "The existing Controller continues using the original main socket.\n\n"
            "For a disconnected preview, run with --demo, --demo --tx or\n"
            "--demo --support. Demo sends\n"
            "no commands and makes no network connections. Private station settings\n"
            "are not included. Do not copy just the executable without its DLLs.\n\n"
            "Tests use fake box/analyzer endpoints. Physical station qualification\n"
            "remains pending. See docs/STATUS_PANEL.md and BUILD_INFO.json.\n"
            "Keep the preceding 2.1.5 package as a fallback.\n", encoding="utf-8")
        print("Prepared " + str(output))
    else:
        info_path = output / "BUILD_INFO.json"
        info = json.loads(info_path.read_text(encoding="utf-8"))
        assert info["source_commit"] == revision
        smoke = (output / "validation/native-startup.txt").read_text(encoding="utf-8-sig")
        assert "PASS: Status Panel" in smoke and str(output) in smoke
        expected_ini = {output / "examples" / name for name in ("rotator_settings_sample.ini", "support_rotator_settings_sample.ini")}
        assert set(output.rglob("*.ini")) == expected_ini and not list(output.rglob("*.bin"))
        for path in expected_ini:
            assert sha(path) == sha(ROOT / "c/openASC_StatusPanel/examples" / path.name), "Unexpected example INI contents"
        assert sha(output / "openASC_StatusPanel.exe") == sha(ROOT / "build/status-panel/openASC_StatusPanel.exe")
        assert sha(output / "firmware/front_panel.hex") == info["firmware_sha256"]
        info["validation"]["native_startup"] = "passed: Windows event loop and packaged DLLs, demo mode only"
        info_path.write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
        paths = sorted(p for p in output.rglob("*") if p.is_file() and p.name != "SHA256SUMS.txt")
        (output / "SHA256SUMS.txt").write_text("".join(f"{sha(p)}  {p.relative_to(output).as_posix()}\n" for p in paths), encoding="ascii")
        with zipfile.ZipFile(archive, "x", zipfile.ZIP_DEFLATED) as z:
            for path in sorted(output.rglob("*")):
                if path.is_file():
                    z.write(path, output.name + "/" + path.relative_to(output).as_posix())
        with zipfile.ZipFile(archive) as z:
            assert z.testzip() is None
            for line in (output / "SHA256SUMS.txt").read_text().splitlines():
                digest, relative = line.split("  ", 1)
                assert hashlib.sha256(z.read(output.name + "/" + relative)).hexdigest() == digest
        digest = sha(archive)
        archive.with_name(archive.name + ".sha256").write_text(f"{digest}  {archive.name}\n", encoding="ascii")
        print(f"Verified ZIP: {archive} ({archive.stat().st_size/1048576:.1f} MiB)\nSHA256: {digest}")


if __name__ == "__main__":
    main()
