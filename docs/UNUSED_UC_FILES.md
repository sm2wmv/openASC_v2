# MCU files outside the current builds

Checked 2026-12-07 using compiler dependency files for all 12 supported board
profiles, all eight sensor-v2 calibrations, and both sensor calibration-log builds.
The 21 builds use 231 repository source/header inputs. Textually included generated
state machines are counted as inputs even though they are not compiled separately.

Of the original 31 source/header candidates, **28 were removed with the user's
approval**. The three wiring-reference headers are retained. The lists below record
the removed files; old IDE file lists and project references have been cleaned up.
No QPN, generated state-machine/model, FinnPA, or wiring-header content was changed
by this cleanup. The repeat audit now reports zero remaining removal candidates.

## Removed motherboard implementations: 14 files

The current motherboard uses `controller.c`, `keyboard.c`, `ps2_decoder.c`, and the
shared `internal_comm`, `comm_interface` and `serial_link` implementations.
Its current makefile also selects these replacements.

* `uC/motherboard/computer_comm.c`
* `uC/motherboard/computer_comm.h`
* `uC/motherboard/computer_comm_commands.h`
* `uC/motherboard/computer_comm_rx_queue.c`
* `uC/motherboard/computer_comm_rx_queue.h`
* `uC/motherboard/computer_comm_tx_queue.c`
* `uC/motherboard/computer_comm_tx_queue.h`
* `uC/motherboard/computer_interface.c`
* `uC/motherboard/computer_interface.h`
* `uC/motherboard/ps2kbd.c`
* `uC/motherboard/ps2kbd.h`
* `uC/motherboard/remote_ctrl.c`
* `uC/motherboard/remote_ctrl.h`
* `uC/motherboard/main.h`

## Removed queue declarations: 4 files

The current shared serial implementations no longer include these headers.

* `uC/comm_interface_rx_queue.h`
* `uC/comm_interface_tx_queue.h`
* `uC/internal_comm_rx_queue.h`
* `uC/internal_comm_tx_queue.h`

## Removed sensor-v2 I2C driver: 3 files

ADS1115 access now uses the bounded `uC/front_panel/twi_master.c` driver with an
ATmega32 adapter. The local copies below are no longer selected by either build path.

* `uC/powermeter/sensor_unit_v2/i2c.c`
* `uC/powermeter/sensor_unit_v2/i2c.h`
* `uC/powermeter/sensor_unit_v2/i2cconf.h`

## Removed global/placeholder headers: 7 files

* `uC/driver_unit_v2/global.h`
* `uC/general_io/global.h`
* `uC/general_io/main.h`
* `uC/powermeter/sensor_unit/global.h`
* `uC/powermeter/sensor_unit_v2/global.h`
* `uC/rotator_rs232/main.h`
* `uC/wmv_bus/global.h` — the differential tests retrieve the original copy from Git history.

## Retained, not removal candidates

* **Wiring references:** `uC/motherboard/board.h`, `uC/driver_unit_v2/board.h`, and
  `uC/general_io/board.h` remain unchanged as hardware documentation.
* **QPN:** `uC/qpn/include/qkn.h` and `uC/qpn/source/qkn.c` implement the alternate
  kernel. The supported boards use the cooperative runtime. Keep the vendor library
  intact; nothing under `uC/qpn` was changed in this pass.
* **Generated models:** `uC/rotator/rotatorsm.qm` and
  `uC/general_io/sk3w_power_amp_ctrl/pasm.qm` remain the editable model sources.
  Their generated `.c`/`.h` files are used by the firmware.
* **FinnPA:** all 13 C/header files under `uC/amplifiers/finnpa/ctrl_board` are outside
  this review/build matrix. Absence from the matrix does not make them obsolete.
* Hardware documents, calibration tables, licenses and build/project files are not
  classified as unused merely because the compiler does not read them.
* `uC/queue.c` and `queue.h` still enter supported builds; they are not unused files.

The tracked IDE cache/session files `uC/uC.kdevelop.pcs` and `uC/uC.kdevses` were
retained; they were not part of the 28-file removal. Neither is needed to compile
firmware. No tracked `.o`, `.elf`,
`.hex`, `.eep`, `.map`, `.lss`, `.sym` or `.lst` files remain in the current MCU tree.

The authorized `uC/powermeter/display_unit` folder has been removed separately.

## Repeat the audit

After rebuilding the supported profiles, run:

```text
python tools/audit_uc_inputs.py
```

It checks each manifest, then writes the complete input/candidate lists to ignored
`build/uc-input-audit.json`. It never removes files. Compiler manifests describe
the last build, so rebuild after source or build-profile changes before relying on
the report. `tools/build.py` produces `inputs.json` beside each profile's output.
