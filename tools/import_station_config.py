#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Convert local station INIs to a display-only JSON configuration."""
import argparse
import configparser
import json
from pathlib import Path

from bus_monitor.station_config import import_configs


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("radios", nargs="+", help="Configurator radio INIs, in radio order")
    parser.add_argument("--controller-settings", help="Controller settings.ini (radio display names)")
    parser.add_argument("--rotator-settings", help="Controller rotator_settings.ini (matching antenna details)")
    parser.add_argument("--output", required=True, help="New JSON file; existing files are not overwritten")
    args = parser.parse_args(argv)
    try:
        result = import_configs(args.radios, args.controller_settings, args.rotator_settings)
        with Path(args.output).open("x", encoding="utf-8") as handle:
            json.dump(result, handle, ensure_ascii=False, indent=2)
            handle.write("\n")
    except (OSError, ValueError, configparser.Error) as exc:
        parser.exit(1, "Station import failed: %s\n" % exc)
    print("Created %s: %s radios, %s rotators" % (args.output, len(result["radios"]), len(result["rotators"])))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
