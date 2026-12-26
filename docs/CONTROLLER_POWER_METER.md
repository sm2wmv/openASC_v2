# Controller power meter

The Controller now uses the Status Panel's power meter engine and segmented bar.
It reads captured measurements from the Raspberry Pi bus analyzer without adding
queries to the WMV bus, radio or box. Controller and Status Panel clients can use
either free TCP socket. The native Controller requires the matching 2.2.0-dev
front-panel firmware; see [ETHERNET_CONTROL.md](ETHERNET_CONTROL.md).

## Setup

Open **Settings > Power meter**, enable **Power source**, and select
**Raspberry Pi analyzer**. Enter the same HTTP/HTTPS URL used by the Status Panel,
including the port, for example `http://raspberrypi:8765`.

Under Display, set the pickup's decimal bus address for each band. **All bands**
applies that address and scale to every band; address 0 disables the meter on that
band. **Auto** scaling follows the pickup type, or select a fixed range. The
Controller retains its existing per-band mapping in `settings.ini`. The Status
Panel instead follows the pickup address in the box's native status snapshot.

Manual scales include **100 W** and **200 W**. The former manual 150 W selection
now selects 200 W; other saved scale selections retain their values. Automatic
scaling still interprets the original pickup type 0 as 150 W.

Use **Windows > Power meter** to show the independently movable meter. Settings
take effect on OK without restarting. Cancel discards pending changes. Existing
enabled TCP gateway configurations retain **Legacy bus gateway** until changed;
their hostname, port, pickup mappings and scales remain available.

When moving to the Pi analyzer, change Source explicitly to **Raspberry Pi
analyzer** and use its HTTP URL. A legacy gateway and the analyzer must not
both open the same serial adapter: competing readers can take bytes from each
other. The HTTP source shares the analyzer's existing capture and does not open
a second serial connection.

## Display behaviour

- The filled forward bar shows current power, optionally averaged over 1–16
  received samples. The light marker and large number hold the sampled peak.
- Peak hold defaults to 500 ms, adjustable in 100 ms steps up to 10 seconds;
  zero disables it. Averaging does not slow the peak detector.
- Text and bar refresh intervals are independent, 50–1,000 ms. Defaults are
  100 ms. Refreshing never extends the age or hold of a sample.
- The 80 bar segments turn amber at 75% and red at 90%. Reflected power and SWR
  show current values; reflected full scale is one tenth of the forward scale.
  SWR is unavailable when forward power is zero or the sensor reports no valid ratio.
- Idle pickups report every two seconds. A measured zero stays visible for up
  to five seconds to allow for a missed report and delivery delays. Nonzero
  readings, bars and peak markers expire after two seconds without a sample.
  Band, pickup, source and connection changes clear the readings immediately.
  Hover over the meter for the source and connection details.

Updated pickups append the highest forward reading sampled between queued
reports. The marker and number use that peak. With peak hold disabled, the
number follows live watts. Original seven-byte pickups use live watts as the
peak input. A sampled peak can miss RF peaks between ADC conversions.

## Transport and validation

Controller and Status Panel share `c/common/analyzerpower`, `powermeter` and
`powerbar`. The analyzer client uses one asynchronous request at a time, at least
100 ms between requests, two-second timeouts and retry backoff up to ten seconds.
It starts at the live capture cursor, filters valid seven- or nine-byte `0x70` records by
pickup, and rejects malformed, old, wrong-source and out-of-order samples.
Capture gaps, source resets and reconnects discard old peaks. HTTP or box
heartbeats cannot renew a measurement. The Controller also clears the meter if
the box's periodic status is absent for 15 seconds (three normal status periods).

The legacy passive TCP gateway processes bounded batches so peaks are retained
without an ever-growing display delay. Reconnect attempts are limited to once
every five seconds. Neither input sends commands to the bus.

Qt tests use loopback-only fake boxes and analyzers to check sample filtering,
peak/average separation, expiry, context changes, settings migration and cancel,
plus layout at normal and 150% scaling. Existing Controller and Status Panel
tests cover their other controls. Physical station testing remains separate.
