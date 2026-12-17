"""Compile and execute production C on the host. No third-party Python packages."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
ROOT = Path(__file__).resolve().parents[1]
LEGACY_COMMIT = "6440242"


def run_suite(compiler, name, sources, extra=()):
    out = ROOT / "build" / "tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / (name + (".exe" if os.name == "nt" else ""))
    env = dict(os.environ)
    env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic", "-O2", "-g",
                    "-I", str(ROOT / "uC"), *extra,
                    *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], env=env, check=True)
    subprocess.run([str(exe)], env=env, check=True, timeout=30)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", default=os.environ.get("CC") or shutil.which("gcc") or "C:/Qt/Tools/mingw1120_64/bin/gcc.exe")
    args = parser.parse_args()
    mock = ["-I", str(ROOT / "tests/avr_mock")]
    run_suite(args.compiler, "sequencer", ["uC/front_panel/ptt_engine.c", "tests/sequencer_test.c"])
    run_suite(args.compiler, "finnpa-presets", ["uC/amplifiers/finnpa/ctrl_board/presets.c", "tests/finnpa_presets_test.c"], mock)
    run_suite(args.compiler, "finnpa-uart", ["uC/amplifiers/finnpa/ctrl_board/usart.c", "tests/finnpa_uart_test.c"], mock)
    run_suite(args.compiler, "finnpa", ["uC/amplifiers/finnpa/ctrl_board/"+s+".c" for s in ("controller", "presets", "ext_control", "motor_control")]+["tests/finnpa_test.c"], mock)
    run_suite(args.compiler, "amplifier-presets", ["uC/front_panel/amplifier_presets.c", "tests/amplifier_presets_test.c"], mock)
    run_suite(args.compiler, "avr-finnpa-adapter", ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus_usart.c", "tests/avr_adapter_test.c"], [*mock, "-DDEVICE_TYPE_AMP_CTRL_BOARD2"])
    run_suite(args.compiler, "amplifier-bus-policy", ["uC/wmv_bus/bus.c", "uC/wmv_bus/protocol.c", "uC/front_panel/bus_service.c", "tests/amplifier_bus_policy_test.c"], mock)
    run_suite(args.compiler, "application", ["uC/front_panel/application.c", "uC/front_panel/amplifier_presets.c", "uC/front_panel/sequencer.c", "uC/front_panel/ptt_engine.c", "uC/front_panel/event_handler.c", "uC/wmv_bus/bus_ping.c", "tests/application_test.c", "uC/front_panel/errors.c"], mock)
    run_suite(args.compiler, "inputs", ["uC/front_panel/input_actions.c", "uC/front_panel/rotary_encoder.c", "tests/input_actions_test.c"], mock)
    run_suite(args.compiler, "boot-retention", ["uC/amplifiers/finnpa/ctrl_board/presets.c", "tests/boot_retention_test.c"], mock)
