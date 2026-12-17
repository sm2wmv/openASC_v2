# SPDX-License-Identifier: GPL-3.0-or-later
"""Import display mappings from openASC Configurator and Controller INIs."""
import configparser
from pathlib import Path
import re
from urllib.parse import unquote

from .station import BANDS, RX_ANTENNAS, validate_config


def read_ini(path):
    ini = configparser.ConfigParser(interpolation=None, strict=False)
    ini.optionxform = lambda key: unquote(key).lower()
    with Path(path).open(encoding="utf-8-sig") as handle:
        ini.read_file(handle)
    return {name.lower(): dict(ini[name]) for name in ini.sections()}


def number(section, key, default=0):
    return int(section.get(key.lower(), default))


def enabled(section, key):
    return section.get(key.lower(), "false").lower() in ("true", "1")


def import_configs(paths, controller=None, rotator_details=None):
    config = {"title": "Station overview", "radios": {}, "rotators": {}, "power_meters": {}, "amplifiers": {}}
    labels = {}
    if controller:
        settings = read_ini(controller).get("settings", {})
        for box in "abcdef":
            address = number(settings, "box%snetworkaddr" % box)
            if address:
                labels[str(address)] = settings.get("box%sname" % box, "Radio " + box.upper())
    details = {}
    if rotator_details:
        for band, section in read_ini(rotator_details).items():
            for slot in range(1, 5):
                prefix = "ant\\%s\\" % slot
                name = section.get(prefix + "name", "").strip().casefold()
                if not name or not enabled(section, prefix + "exist"):
                    continue
                info = {}
                width = number(section, prefix + "beamwidth")
                if width:
                    info["beam_width"] = width
                if enabled(section, prefix + "antennafixed") and width < 360:
                    info["fixed_heading"] = number(section, prefix + "antennafixedangle")
                info["vertical_array"] = enabled(section, prefix + "verticalarray")
                info["bidirectional"] = enabled(section, prefix + "antennabidirectional")
                # Controller tower indexes predate Configurator rotator IDs.
                # Never use them to associate live bus addresses.
                details[(band, name)] = info
    for ordinal, path in enumerate(paths, 1):
        ini = read_ini(path)
        settings = ini.get("settings", {})
        address = str(number(settings, "networkaddress"))
        if address in config["radios"]:
            raise ValueError("Duplicate radio address " + address)
        radio = {"name": labels.get(address, "Radio %s" % ordinal), "bands": {},
                 "rx_antennas": [ini.get("rxantennas", {}).get("antennaname%s" % n, "") for n in range(1, RX_ANTENNAS + 1)]}
        config["radios"][address] = radio
        rotators = ini.get("rotatorsettings", {})
        indices = sorted({int(m.group(1)) for key in rotators for m in [re.match(r"rotator\\(\d+)\\", key)] if m})
        for index in indices:
            prefix = "rotator\\%s\\" % index
            rot_addr = number(rotators, prefix + "rotatoraddress")
            if not rot_addr:
                continue
            key = "%s:%s" % (rot_addr, number(rotators, prefix + "rotatorsubaddr"))
            value = {"name": rotators.get(prefix + "rotatorname", "Rotator " + key),
                     "start_heading": number(rotators, prefix + "rotatorstartheading"),
                     "rotation_degrees": number(rotators, prefix + "rotatordegrees", 359)}
            if key in config["rotators"] and config["rotators"][key] != value:
                raise ValueError("Conflicting rotator definitions for " + key)
            config["rotators"][key] = value
        for band_id, band_name in BANDS.items():
            section = ini.get(band_name, {})
            band = {"antennas": []}
            radio["bands"][str(band_id)] = band
            for slot in range(1, 5):
                name = section.get("antennaname%s" % slot, "")
                antenna = dict(details.get((band_name, name.strip().casefold()), {}), name=name)
                rot_addr = number(section, "rotatoraddress%s" % slot)
                # Bit 1 is HasRotator. Explicit per-antenna bus address wins.
                if rot_addr and number(section, "antennaflags%s" % slot) & 2:
                    antenna["rotator"] = "%s:%s" % (rot_addr, number(section, "rotatorsubaddress%s" % slot))
                    antenna.pop("fixed_heading", None)
                band["antennas"].append(antenna)
            meter = number(settings, "powermeteraddress[%s]" % (band_id - 1))
            scale = number(settings, "powermeterrefpowervalue[%s]" % (band_id - 1))
            if meter:
                band["power_meter"] = str(meter)
                entry = config["power_meters"].setdefault(str(meter), {"name": "Power meter %s" % meter})
                if scale > 0:
                    band["power_scale_w"] = scale
                    entry["scale_w"] = max(scale, entry.get("scale_w", 0))
            # Controller-wide pickup settings describe its display, not which
            # radio is wired to that pickup. Do not copy those to every radio.
        amp = number(settings, "ampaddr")
        if amp:
            radio["amplifier"] = "%s:%s" % (amp, number(settings, "ampsubaddr"))
            config["amplifiers"].setdefault(radio["amplifier"], {"name": "Amplifier %s" % amp})
    return validate_config(config)
