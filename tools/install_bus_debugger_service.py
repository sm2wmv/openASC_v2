#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Install the passive monitor as a system service on a Raspberry Pi."""
import argparse
import getpass
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from urllib.request import ProxyHandler, build_opener

UNIT = "openasc-bus-debugger.service"
ROOT = Path(__file__).resolve().parents[1]


def render_unit(directory, user, port="/dev/ttyUSB0", http_port=8765):
    # Keep unit values literal: reject systemd specifiers, variable expansion,
    # whitespace and control characters rather than interpreting user input.
    if not re.fullmatch(r"/[A-Za-z0-9_./-]+", directory) or ".." in directory.split("/"):
        raise ValueError("Install directory must be an absolute Linux path without spaces or parent traversals")
    if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_-]*", user) or user == "root":
        raise ValueError("Choose a non-root service user, such as pi")
    if not re.fullmatch(r"/dev/[A-Za-z0-9_./:-]+", port) or ".." in port.split("/"):
        raise ValueError("Serial port must be a /dev/ device path")
    if not 1024 <= http_port <= 65535:
        raise ValueError("HTTP port must be between 1024 and 65535 for an unprivileged service")
    return f"""[Unit]
Description=openASC passive WMV bus debugger
After=network.target
StartLimitIntervalSec=0

[Service]
Type=simple
User={user}
SupplementaryGroups=dialout
WorkingDirectory={directory}
Environment=PYTHONUNBUFFERED=1
ExecStart={directory}/.venv/bin/python {directory}/tools/bus_debugger.py --port {port} --host 0.0.0.0 --http-port {http_port} --exit-on-error
Restart=on-failure
RestartSec=3
KillSignal=SIGINT
TimeoutStopSec=10

[Install]
WantedBy=multi-user.target
"""


def wait_ready(http_port, serial_port, timeout=8):
    opener = build_opener(ProxyHandler({}))
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            with opener.open(f"http://127.0.0.1:{http_port}/api/status", timeout=1) as response:
                status = json.load(response)
            if status.get("source") == serial_port and status.get("state") in ("live", "reconnecting"):
                return status
        except (OSError, ValueError):
            pass
        time.sleep(0.2)
    raise RuntimeError(f"Service was enabled but did not become ready. Check: sudo journalctl -u {UNIT} -n 40 --no-pager")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--directory", default=str(ROOT), help="Debugger directory containing tools/ and .venv/")
    parser.add_argument("--user", default=os.environ.get("SUDO_USER") or getpass.getuser())
    parser.add_argument("--port", default="/dev/ttyUSB0")
    parser.add_argument("--http-port", type=int, default=8765)
    parser.add_argument("--print-unit", action="store_true", help="Print the unit for review; do not install anything")
    args = parser.parse_args(argv)
    try:
        unit = render_unit(args.directory.rstrip("/"), args.user, args.port, args.http_port)
        if args.print_unit:
            print(unit, end="")
            return 0
        if sys.platform != "linux" or not shutil.which("systemctl"):
            raise RuntimeError("Run this installer on the Raspberry Pi with systemd")
        import grp
        import pwd
        account = pwd.getpwnam(args.user)
        if account.pw_uid == 0:
            raise ValueError("The monitor should run as the Pi login user, not root")
        grp.getgrnam("dialout")
        directory = Path(args.directory)
        python = directory / ".venv/bin/python"
        if not python.is_file() or not (directory / "tools/bus_debugger.py").is_file():
            raise RuntimeError("Install the debugger and create its .venv first; see docs/BUS_DEBUGGER.md")
        # Check dependencies before modifying the service definition.
        subprocess.run([str(python), "-c", "import serial"], check=True)
        active = subprocess.run(["systemctl", "is-active", "--quiet", UNIT]).returncode == 0
        if not active:
            with socket.socket() as probe:
                probe.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
                try:
                    probe.bind(("0.0.0.0", args.http_port))
                except OSError as exc:
                    raise RuntimeError(f"Port {args.http_port} is busy. Stop the foreground monitor with Ctrl+C, then run this installer again.") from exc
        sudo = [] if os.geteuid() == 0 else ["sudo"]
        with tempfile.TemporaryDirectory(prefix="openasc-service-") as temporary:
            source = Path(temporary) / UNIT
            source.write_text(unit, encoding="utf-8")
            subprocess.run(sudo + ["install", "-o", "root", "-g", "root", "-m", "644", str(source), f"/etc/systemd/system/{UNIT}"], check=True)
        subprocess.run(sudo + ["systemctl", "daemon-reload"], check=True)
        subprocess.run(sudo + ["systemctl", "enable", UNIT], check=True)
        subprocess.run(sudo + ["systemctl", "restart", UNIT], check=True)
        status = wait_ready(args.http_port, args.port)
        print(f"Enabled at boot and started: {UNIT}")
        print(f"Serial: {args.port}; web: http://<Pi-IP>:{args.http_port}")
        print(status["message"])
        return 0
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Service setup failed: {exc}\n")


if __name__ == "__main__":
    raise SystemExit(main())
