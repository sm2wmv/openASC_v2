"""Build and validate the 17 December 2026 station test package in separate release directories."""
import concurrent.futures
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
WORK = BUILD / "station1217"
LOGS = WORK / "logs"
QT = Path("C:/Qt/6.5.0/mingw_64")
QTTOOLS = Path("C:/Qt/Tools")
MINGW = QTTOOLS / "mingw1120_64/bin"
SERIAL = ROOT.parent / "openASC_v2/build/qt-serialport"
CMAKE = QTTOOLS / "CMake_64/bin/cmake.exe"
CTEST = CMAKE.with_name("ctest.exe")
AVR = Path("C:/WinAVR-20100110/bin/avr-gcc.exe")
APPS = {
    "Controller": ("openASC_Controller_v2", "openASC_Controller_v2.exe"),
    "Configurator": ("openASC_Configurator", "openASC_Configurator.exe"),
    "Status-Panel": ("openASC_StatusPanel", "openASC_StatusPanel.exe"),
    "CAT-Bridge": ("openASC_CAT_bridge", "openASC_CAT_Bridge.exe"),
}
ENV = os.environ.copy()
ENV["PATH"] = os.pathsep.join(map(str, (QT / "bin", MINGW, SERIAL / "bin"))) + os.pathsep + ENV["PATH"]


def run(label, command):
    log = LOGS / (label + ".log")
    print("Starting", label, flush=True)
    with log.open("wb") as stream:
        result = subprocess.run(command, cwd=ROOT, env=ENV, stdout=stream, stderr=subprocess.STDOUT)
    if result.returncode:
        print(log.read_text(encoding="utf-8", errors="replace")[-3500:], flush=True)
        raise RuntimeError(f"{label} exited with {result.returncode} (see {log})")
    print("Passed", label, flush=True)


def build_app(label):
    source = ROOT / "c" / APPS[label][0]
    target = WORK / label
    args = [CMAKE, "-S", source, "-B", target, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
            f"-DCMAKE_PREFIX_PATH={QT.as_posix()}", f"-DCMAKE_CXX_COMPILER={(MINGW/'c++.exe').as_posix()}",
            f"-DCMAKE_MAKE_PROGRAM={(QTTOOLS/'Ninja/ninja.exe').as_posix()}"]
    if label in ("Configurator", "CAT-Bridge"):
        args.append(f"-DQt6SerialPort_DIR={(SERIAL/'lib/cmake/Qt6SerialPort').as_posix()}")
    run(label + "-configure", args)
    run(label + "-build", [CMAKE, "--build", target, "--parallel", "2"])


def test_app(label):
    run(label + "-tests", [CTEST, "--test-dir", WORK / label, "--output-on-failure"])


def build_boards():
    for board in ('front_panel', 'motherboard'):
        run(board + "-avr", [sys.executable, "-u", ROOT / "tools/build.py", board, "--compiler", AVR])

def desktop(label):
    build_app(label)
    test_app(label)

if __name__ == "__main__":
    LOGS.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as apps, concurrent.futures.ThreadPoolExecutor(max_workers=2) as hardware:
        avr=hardware.submit(build_boards)
        jobs={a:apps.submit(desktop,a) for a in ["Configurator","Controller","Status-Panel","CAT-Bridge"]}
        jobs["Configurator"].result()
        host=hardware.submit(run,"firmware-host-tests",[sys.executable,"-u",ROOT/"tools/test.py","--compiler",MINGW/"gcc.exe"])
        avr.result()
        for result in jobs.values(): result.result()
        host.result()
    print("ALL BUILDS AND TESTS PASSED",flush=True)
