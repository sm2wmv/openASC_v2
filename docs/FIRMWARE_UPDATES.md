# Updating openASC over USB

This is a software-tested build for the 14.7456 MHz ATmega2560 front panel
and ATmega128 motherboard. Bench qualification on a real box is still required.
Use the front-panel configuration port for both boards. The front panel forwards
motherboard updates over the private inter-board UART. Updates do not use
Ethernet, the WMV bus, the radio connector or the second USB COM port.
The separate [Bus unit action](BUS_UPDATES.md) uses the running front-panel
application as a WMV2 gateway for Driver V2, General I/O, the standard SJ2W
rotator, three RS-232 adapters and both power meter pickup generations.

The current panel application uses [WMV2](WMV_PROTOCOL.md). Upgrade the
whole physical bus before reconnecting it. Panel and motherboard updates
still use the existing USB loader format. See [bus migration](BUS_UPDATES.md)
before installing this panel on a station with older peripherals.

## ISP installation checklist

Use this checklist for the first installation of a loader. A working USB
loader pair can install the new panel and motherboard applications. Keep
outputs isolated while moving the whole bus to numbered WMV2 commands.
The motherboard uses its private UART.

| Target | First ISP flash image | Boot configuration |
| --- | --- | --- |
| Front panel, ATmega2560 | `front_panel-isp.hex` | 8 KiB at 0x3E000 |
| Motherboard, ATmega128 | `motherboard-isp.hex` | 8 KiB at 0x1E000 |
| Driver V2, ATmega128 | `driver_unit_v2-isp.hex` | 8 KiB at 0x1E000 |
| General I/O, ATmega128 | [Exact profile](BUS_UPDATES.md#which-files-go-where) ending in `-isp.hex` | 8 KiB at 0x1E000 |
| Standard SJ2W rotator, ATmega128 | `rotator_sj2w-isp.hex` | 8 KiB at 0x1E000 |
| RS-232 rotator, ATmega128 | `rotator_rs232_alfaspid-isp.hex`, `rotator_rs232_prosistel-isp.hex` or `rotator_rs232_green_heron-isp.hex` | 8 KiB at 0x1E000 |
| V1 power meter pickup, ATmega32 | `sensor_unit_PICKUP_UNIT_ID_1-isp.hex` or `sensor_unit_PICKUP_UNIT_ID_2-isp.hex` | 4 KiB at 0x7000 |
| V2 power meter pickup, ATmega32 | `sensor_unit_v2_PICKUP_UNIT_ID_` followed by the calibration and `-isp.hex` | 4 KiB at 0x7000 |

The standard SJ2W and RS-232 rotators use 7.3728 MHz. The General I/O
rotators and both pickup generations use 14.7456 MHz. Preserve the existing
address switches. The standard SJ2W and General I/O SJ2W builds use
different hardware and clocks despite sharing the same address range.
FinnPA and the bare RS-232 bench fixture remain ISP-only with their
conventional application boot settings.

Each combined HEX contains the application, manifest and loader. Flash it once.
An ISP erase may remove an existing loader and clear lock bits. Verify the
entire flash range before setting the boot locks. The HEX does not program
EEPROM, fuses or lock bits. Ordinary Configurator updates use `.ascfw`.

**Driver V2 followers and General I/O** support individual application updates
with a matching WMV2 B2 or B3 loader. To program several followers together,
install the matching **B3** combined HEX once by ISP on each selected board
that lacks B3. A bus upload cannot replace the loader. Use the updated
Configurator, gateway and group-capable applications across the station.
An unselected B2 board can participate once its application supports the
group hold. See [single and group updates](GENERAL_IO_BOOTLOADER.md#choosing-single-or-group-updates).

**Driver V2 at address 1** is the only SYNC master that can be programmed
over the bus. Install the current `driver_unit_v2-isp.hex` once by ISP for
its master-capable B3 loader and matching application. An earlier B3 loader
cannot supply SYNC during programming. The new application alone cannot
add this capability. Use a current gateway and upgrade all peers to firmware
with extended hold support first. The driver master uses 25 slots, so every
unit must have a unique address from 1 to 24. A pickup at 25–31 needs a
different address or a different master with enough slots.

**Standard and RS-232 rotators and power meter pickups** need the combined
B3 image once by ISP for both single and group programming. A previous
pickup image with passive hold support can participate in supported holds
but cannot receive firmware. Match the exact RS-232 controller or the pickup
generation and calibration to the physical board. V2 accepts `1`, `2`,
`SK3W_160M`, `SK3W_80M`, `SK3W_40M`, `SK3W_20M`, `SK3W_15M` or `SK3W_10M`.
Changing the calibration profile requires ISP. See the
[profile and address table](WMV_PROTOCOL.md#bus-firmware-updates).

For the loader-equipped rows, check these **readback** values on the
identified MCU. AVR fuse and lock bit zero means programmed.

* `(high_fuse & 0x07) == 0x00` checks BOOTRST and both BOOTSZ bits.
* `(lock_byte & 0x3C) == 0x2C` checks the recommended boot-write protection
  and application access after programming. These masks are for verification.
  Preserve unrelated settings and access for ISP recovery.
* Check M103C on ATmega128 and the software watchdog configuration below.
  After backing up EEPROM, ensure the reserved maintenance storage is erased
  for a new installation, including migration from passive hold firmware.
  Reserve the last 16 internal EEPROM bytes on rotators, pickups and
  [FinnPA](BUS_UPDATES.md#finnpa-at-address-13).
  See [bus installation](BUS_UPDATES.md#before-first-isp-installation) for panel,
  Driver V2 and General I/O reservations. Do not clear an active maintenance
  record to bypass a hold.

## Before the first update

Take the station off air, disconnect radio and amplifier keying and provide
stable power. The panel stops normal bus service during programming, including
master synchronization. Arrange a maintenance window for the whole bus if this
box is master. Never rely on a software interlock to prevent RF during servicing.
The front loader leaves the external radio inhibit pin (PE5) as an input.
The external level during reset and programming depends on the circuit and
can differ from the idle level selected in the application.

1. Back up the configuration to an INI file. With the ISP programmer, save both
   original flash images, EEPROM contents, fuses and lock bits. Check the MCU
   signatures and board revisions. ISP chip erase can affect internal EEPROM.
2. Fit the paired firmware once using ISP on each board. Use the complete
   `motherboard-isp.hex` on the ATmega128 and `front_panel-isp.hex` on the
   ATmega2560. Each file includes the application, its verification record
   and the bootloader. Verify the entire programmed range with the programmer.
   The portable kit places the files in `Firmware/`.
3. Configure each AVR for boot reset with the largest boot section. Set
   **BOOTRST = 0, BOOTSZ1 = 0, BOOTSZ0 = 0** (programmed). Read the existing
   high fuse first and preserve unrelated bits. Do not copy a full fuse byte
   from a different board. Retain the correct oscillator, SPI programming,
   brownout and board-specific settings. The ATmega128 must use native mode
   with M103C unprogrammed. Both builds expect a software-controlled watchdog.
4. After verification, use **BLB12 = 1, BLB11 = 0** to prevent SPM writes
   to the boot section while allowing the application to read its loader tag.
   Leave **BLB02 = 1, BLB01 = 1** so the loader can read and write application
   flash. Preserve ISP recovery access. Read back the fuses and locks. Keep
   ISP available for the first bench trials.

| Board | Boot reset in words | Boot start in bytes | Verification page | Maximum application |
| --- | --- | --- | --- | --- |
| Front panel | 0x1F000 | 0x3E000 | 0x3DF00 | 253,696 bytes |
| Motherboard | 0xF000 | 0x1E000 | 0x1DF00 | 122,624 bytes |

These addresses reserve 4,096 words (8 KiB) and one 256-byte verification
page per MCU. See Microchip's [ATmega2560 boot and lock tables](https://ww1.microchip.com/downloads/en/devicedoc/atmega640-1280-1281-2560-2561-datasheet-ds40002211a.pdf#page=322)
and [ATmega128 boot and lock tables](https://ww1.microchip.com/downloads/en/DeviceDoc/doc2467.pdf#page=284)
for the part-specific conventions. The build tools never write a device.

## Updating from the Configurator

1. Stop other applications using USB1, including the CAT bridge or logger.
   Release PTT. Select the front-panel serial port and choose **Device > Connect**.
2. If the box is running normally, choose **Device > Enter setup remotely**
   and wait for confirmation. This uses a timed pattern on USB1 DTR (PJ4,
   X8 pin 2 to X9 pin 2). The serial adapter or remote COM driver must pass
   DTR changes. This step keeps setup bytes out of an active CAT stream.
   If DTR is unavailable, hold **Rotate + Sub** for three seconds on the
   running box. Starting with **Sub** held skips live bus initialization.
   Use the separate recovery procedure below for an isolated box or a
   loader waiting for a replacement image. A saved bus maintenance hold takes
   precedence over Sub at power-up. Resume the bus update from the original
   Main box before programming either local board.
3. Choose **Device > Update firmware > Motherboard** and select
   `motherboard.ascfw`, or **Front panel** and select `front_panel.ascfw`.
   The Configurator validates the file, then automatically checks the bus
   before contacting the loader. Review the [board list](#checking-the-bus),
   acknowledge it and select **Continue**. Confirm the board, serial port,
   filename, length and checksum. Use only
   trusted builds on a private connection. CRC checks detect damage but do
   not authenticate the publisher. There is no signature or downgrade check.
4. Keep USB and power connected. The progress dialog reports entry, writing
   and flash verification. A success message means the target verified its
   application and saved the verification record. The port closes and the
   panel returns to setup. Allow time for startup before reconnecting.
5. For a pair, reconnect and repeat for the other board. If the panel has
   restarted in cold setup, return to normal operation with outputs isolated
   and re-enter live setup before scanning. After the last
   update, reconnect and choose **Device > Exit setup**. Check the firmware
   revision, saved settings, bus presence and normal operation before reconnecting
   keying. A later firmware release that changes the configuration layout may
   also require a compatible settings upload.

## Checking the bus

The check takes about four seconds. It starts no station hold and writes
no firmware. It compares each responding unit's WMV2 compatibility revision
with the requirement for that board type embedded in the selected file. A
front-panel update omits the panel being replaced. A motherboard update
also checks the local panel. Remote motherboards are on private UARTs.

* **Update** rows appear first. These boards use a different bus revision.
  The table gives their addresses, board types, installed and required
  revisions and usual programming methods. **Update · bus blocked** means
  the target supports a bus update but the station cannot currently perform
  one. Resolve the issue shown below the list and rescan.
* **Check** rows need manual verification. Older WMV2 panels can only
  inventory image CRCs. Older devices can lack a revision, and older box
  files can lack requirements. When possible, the Configurator compares
  CRCs with validated companion files in the same kit. A CRC difference
  alone cannot establish compatibility or which image is newer.
* **Compatible** means the required bus revision matches. An unrelated
  firmware fix can change the image CRC without changing that revision.

The box compatibility check covers WMV2 application behavior. An older
pickup can be compatible and still lack a loader or station hold support.
The Configurator identifies bus-capable rotators by model and pickups by
generation and calibration. If a panel supplies only CRCs, the Configurator
needs the profile and its companion image for a comparison. Keep the
matching bus files alongside the USB files or in the adjacent `bus-updates`
directory when building from source.

Compare the list with the physical installation. A powered-off, silent or
duplicate unit may be missing. Resolve incomplete scans, conflicts and
missing addresses before station use. Cancel to program other boards first,
or explicitly acknowledge the list to proceed with a staged upgrade while
isolated. Only the selected local board is programmed. A rescan clears
the acknowledgement. A failed scan or an active hold stops the normal path.

## Programming a bus unit

1. Use a current gateway in live setup. Take the station off air, isolate
   RF and PTT, power down the amplifiers and stop all motion. With **any**
   production RS-232 adapter on the bus, physically disconnect motor power
   and leave the controller electronics powered for feedback. This applies
   even when programming a driver or pickup. A steady heading cannot prove
   the motor has stopped. A bare production adapter will block the hold.
2. Choose **Device > Update firmware > Bus unit**. Compare the scan with
   every physical address. Select a row marked **Bus update**, or use
   Ctrl-click or Shift-click for several units that use the same file.
   You can select the Driver V2 master at address 1 alone or together with
   driver followers at 2–15. Leave other masters out of the target list.
   V1 pickups use 16–31 and need a slot count above their address. V2 pickup
   followers use 2–15. A V2 pickup master at 1 can participate in the hold.
3. Select the indicated `.ascfw` file. The Configurator checks the profile,
   reset vector, flash limit and checksum. It rejects mixed models and
   calibrations. Review the target and station lists and confirm physical
   isolation when prompted. A rejected isolation request requires checking
   the gateway firmware. Keep the station isolated while resolving it.
4. The gateway checks support before requesting a hold. Groups require
   group holds across the station and B3 on each target. Groups of standard
   or serial rotators or pickups require extended hold support on every peer.
   This also applies to a single V1 pickup at 26–31 and every update that
   includes the Driver V2 master. Keep power and USB connected until all
   targets verify and the gateway confirms release.
   Check stopped rotators, restored relay states and resumed meter reports
   before restoring motor power or allowing RF.

When driver 1 is selected, the Configurator requires a master-capable
`driver_unit_v2.ascfw`. Compatible older files still work on drivers 2–15.
An older B3 master can appear selectable in the scan. The gateway checks
[master loader support](WMV_PROTOCOL.md#updating-the-driver-v2-sync-master)
before requesting a hold. If a board fails this check, update the indicated
board's firmware and rescan. Driver 1 supplies SYNC from its loader during
programming. Keep the driver powered throughout the transfer.

## If an update stops

* For an interrupted **bus** transfer, keep the station off air and use
  **Recover interrupted update** on the original gateway with the original
  file, target addresses and complete station list. Recovery asks for fresh
  confirmation of RF and motor isolation because the scan can be incomplete.
  Keep any RS-232 controllers powered for feedback. When updating driver 1,
  its loader may be the only source of SYNC. Keep address 1 in the original
  target and station lists even if the driver application is absent. Wait
  for SYNC and reconnect to the same gateway. Do not start a second master.
  Finish [bus recovery](GENERAL_IO_BOOTLOADER.md#recovery-and-testing)
  before updating either board in the box.
* A rejected file has not contacted the loader. A legacy box cannot install
  its first loader through this command. Check the ISP installation and fuses.
* After a cable fault, cancellation or failed verification, keep power on,
  reconnect and repeat the **entire update for the same board**. For a
  bootloader that cannot scan, use **Device > Update firmware > Isolated
  box / USB recovery** and select the target. This explicitly skips the bus
  check. Keep the box isolated until you verify station compatibility.
  Resume any interrupted bus maintenance session first. The loader
  does not resume halfway through a file. If power was lost, restore power,
  wait for startup and use the same front-panel port. During recovery the normal
  setup screen, buttons, shutdown key and settings commands can be unavailable.
* This is single-bank flash. Once the verification page is invalidated,
  the previous application cannot boot until a complete image verifies.
  An invalid motherboard announces recovery so a healthy front panel can
  keep forwarding updates. A missing final reply can also mean the image
  committed and the panel already returned to setup.
* If USB recovery fails, inspect the internal serial wiring, power hold,
  clock, fuses and lock bits. Use the matching combined ISP images to recover.
  Do not flash an ordinary application-only HEX over an installed bootloader
  or change its boot fuses for a routine upgrade.

## Building and testing

From the repository root, run `python tools/build.py updates`. Use the four
files at the top level of `build/updates/`. Its per-board subdirectories
contain intermediate files for inspection. The existing `all`, `front_panel`
and `motherboard` builds remain ISP-only. Build the Qt 6 Configurator using
the instructions in `docs/CONFIGURATOR.md`. Add `--updates` to the Windows
packaging command to include the images and this guide.

Run `python tools/build.py bus-updates` to build the 18 bus profiles in
`build/bus-updates/`. Each pair shares a filename stem. The combined
`-isp.hex` installs the loader and application. The matching `.ascfw` updates
the application through the gateway. ATmega128 bus targets reserve 0x1DF00
for the manifest and support up to 122,624 application bytes. ATmega32
pickups reserve 0x6F00 and support up to 28,416 application bytes. Each
256-byte transfer page on a pickup spans two 128-byte flash pages.

Run `python tools/test.py` for the host firmware tests. Set
`OPENASC_UPDATE_DIR` to the absolute path of `build/updates` before running
`ctest --test-dir build/configurator-release --output-on-failure` to exercise
the real generated packages alongside synthetic images. Use your actual
CMake build directory. The firmware test also replays the Configurator's USB
traffic through the front loader and compares every reply and the complete
simulated flash contents. It checks both targets after cancellation and retry.

On an isolated bench, verify normal cold boot, USB1 DTR setup with CAT on,
PTT rejection, bus recovery, PB7 power hold and inactive keying/relay outputs.
Measure the radio inhibit line during reset and programming with both configured
polarities before reconnecting any keying circuits.
For each target, check a successful transfer and compare flash with the build.
Interrupt a transfer after the first page, power cycle, repeat it over USB
and confirm that settings still read back. Verify the old application never
starts with a partial image and that the second board remains usable.

## Wire and flash details

The Configurator uses 115200 baud 8N1 with one outstanding request. Setup
command `0x70` carries a versioned HELLO with the target and image checksum.
Only the loader can send a positive reply. Normal entry uses the existing
PTT release, route draining and controlled restart path. The top 16 bytes
of SRAM are reserved above the stack for the checked handoff. The motherboard
enters its boot vector directly with interrupts disabled to keep PB7 asserted.
Its 57600 baud 8N1 private link uses command `0xC6`. The 15-byte HELLO fits
the existing internal transport. Subsequent requests encode payload bytes
as hex so a rebooted application cannot interpret embedded relay commands.

The 16-byte `.ascfw` header contains `OASC`, version 1, board 1 or 2, two
zero bytes, a little-endian 32-bit length and a CRC-32 over the first 12 bytes
and application. BEGIN checks the header and invalidates the verification page.
DATA carries up to 32 ordered bytes. HELLO, BEGIN and FINISH identify the
image by its CRC. The loader checks the reset jump and reads back each programmed
page, pads the last page with erased bytes, then checks the exact length and
full flash CRC on FINISH before committing the header. Each reply includes
the request identity and a CRC. Normal boot verifies the flash image again.
The loader never writes EEPROM or its own boot section. The ordinary live
setup path still saves runtime preferences as usual.
