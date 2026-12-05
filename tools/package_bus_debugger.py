#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Create a portable debugger ZIP without firmware, builds or capture data."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]


def main():
    output = ROOT / "build/bus-debugger/openasc-bus-debugger.zip"
    output.parent.mkdir(parents=True, exist_ok=True)
    files = [ROOT / "tools/bus_debugger.py", ROOT / "tools/install_bus_debugger_service.py", ROOT / "tools/import_station_config.py",
             ROOT / "docs/BUS_DEBUGGER.md", ROOT / "docs/WMV_PROTOCOL.md"]
    files += [p for p in (ROOT / "tools/bus_monitor").rglob("*") if p.is_file() and "__pycache__" not in p.parts]
    with ZipFile(output, "w", ZIP_DEFLATED) as archive:
        for path in sorted(files):
            archive.write(path, "openasc-bus-debugger/" + path.relative_to(ROOT).as_posix())
        archive.writestr("openasc-bus-debugger/README.txt",
                         "openASC passive bus debugger\n\nSee docs/BUS_DEBUGGER.md for installation and usage.\n"
                         "Demo (no dependencies): python3 tools/bus_debugger.py --demo\n"
                         "Open http://127.0.0.1:8765\n\nLicense: GPL-3.0-or-later\n")
    print(output)


if __name__ == "__main__":
    main()
