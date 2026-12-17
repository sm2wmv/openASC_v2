"""List MCU files absent from compiler dependencies; never deletes files.

Run tools/build.py everything --calibration <physical pickup profile> first.
Wiring headers, QPN alternatives and FinnPA are retained, not deletion candidates.
"""
import json
from pathlib import Path
import subprocess
from build import ROOT, PRIMARY_BOARDS, PERIPHERAL_BOARDS

RETAINED_WIRING = {"uC/motherboard/board.h", "uC/driver_unit_v2/board.h", "uC/general_io/board.h"}


def audit():
    inputs = set()
    profiles = []
    boards = set()
    supported = set(PRIMARY_BOARDS + PERIPHERAL_BOARDS)
    manifests = list((ROOT / "build").glob("*/inputs.json"))
    manifests.extend((ROOT / "build/updates").glob("*/inputs.json"))
    manifests.extend((ROOT / "build/bus-updates").glob("*/inputs.json"))
    for path in sorted(manifests):
        profile = json.loads(path.read_text(encoding="utf-8"))
        if profile["board"] not in supported:
            continue
        dependencies = set(profile["inputs"])
        if not set(profile["sources"]) <= dependencies:
            raise SystemExit(f"Incomplete dependency manifest: {path}; rebuild this profile")
        if any(not name.startswith("uC/") or not (ROOT/name).is_file() for name in dependencies):
            raise SystemExit(f"Stale or invalid dependency manifest: {path}; rebuild this profile")
        inputs.update(dependencies)
        boards.add(profile["board"])
        profiles.append(path.parent.relative_to(ROOT / "build").as_posix())
    missing = supported - boards
    if missing:
        raise SystemExit("Build missing profiles before auditing: " + ", ".join(sorted(missing)))
    paths = subprocess.check_output(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", "uC"], cwd=ROOT)
    files = sorted({p.decode("utf-8") for p in paths.split(b"\0") if p and (ROOT/p.decode("utf-8")).is_file()})
    source_files = {p for p in files if Path(p).suffix.lower() in (".c", ".h", ".s", ".cpp")}
    absent = sorted(source_files-inputs)
    result = {
        "scope": "Current tools/build.py profiles; rebuild after source or build changes. Absence is not deletion approval.",
        "profiles": profiles,
        "compiled_inputs": sorted(inputs),
        "unused_candidates": [p for p in absent if p not in RETAINED_WIRING and not p.startswith(("uC/qpn/", "uC/amplifiers/finnpa/"))],
        "retained_wiring_headers": [p for p in absent if p in RETAINED_WIRING],
        "retained_qpn_alternatives": [p for p in absent if p.startswith("uC/qpn/")],
        "finnpa_not_reviewed": [p for p in absent if p.startswith("uC/amplifiers/finnpa/")],
        "retained_models": [p for p in files if Path(p).suffix==".qm"],
        "tracked_build_artifacts": [p for p in files if Path(p).suffix.lower() in (".o", ".elf", ".hex", ".eep", ".map", ".lss", ".sym", ".lst")],
        "ide_caches_sessions": [p for p in files if Path(p).suffix.lower() in (".pcs", ".kdevses")],
    }
    output = ROOT/"build/uc-input-audit.json"
    output.write_text(json.dumps(result, indent=2)+"\n", encoding="utf-8")
    print(f"Checked {len(profiles)} build profiles and {len(inputs)} compiler inputs.")
    print(f"Found {len(result['unused_candidates'])} source/header candidates; retained wiring headers, QPN and FinnPA separately.")
    print(output)
    return result


if __name__ == "__main__":
    audit()
