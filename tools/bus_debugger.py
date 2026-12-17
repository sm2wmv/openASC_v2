#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Launch the receive-only openASC bus debugger. See docs/BUS_DEBUGGER.md."""
import sys

if sys.version_info < (3, 7, 2):
    raise SystemExit("The openASC bus debugger requires Python 3.7.2 or newer.")

from bus_monitor.app import main

if __name__ == "__main__":
    raise SystemExit(main())
