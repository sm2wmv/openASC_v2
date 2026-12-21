# openASC Phone Controller

A local web app for operating an openASC v2 box from a phone, tablet or PC.
Run the small bridge on a Raspberry Pi or Windows/Linux PC on the station network,
then open its address in your phone browser. No npm packages or build step are needed.
Requires **Node.js 22 or newer** and the **native Controller protocol in front-panel
firmware 2.2.0-dev or newer**. Update the desktop Controller with that firmware too.
This bridge does not flash firmware.

## Try the demo

From this directory:

```text
node server.mjs --demo
```

Open **http://127.0.0.1:8088** on the bridge computer. The demo simulates antennas,
bands, receive selection, rotator motion and an array; it never creates a box TCP
connection. It also simulates native settings, named array/stack choices and power
readings. Keypad commands do not emulate configured assignments. To try it from a phone on the
same Wi-Fi, add `--listen 0.0.0.0` and open one of the printed **Phone** addresses.
On Windows, double-click `Start-Demo.cmd`, or run this from the workspace root:

```powershell
.\openASC_v2_bands\tools\phone_controller\Start-Demo.cmd
```

The Windows launchers look for `.runtime/node.exe` beside the controller first,
then Node.js on PATH or in its usual install locations. A local portable runtime
there lets the controller run even when PowerShell does not recognize `node`.
The `.runtime/` directory is private to the checkout and ignored by Git.

`Run-Controller.cmd` accepts the same arguments as `node server.mjs`. For example,
to try the demo from a phone on the same station network, run from this directory:

```powershell
.\Run-Controller.cmd --demo --listen 0.0.0.0
```

Open the printed **Phone** address on the phone; `127.0.0.1` only works on the
computer running the bridge. Leave the launcher running during use.

## Connect a real box

Use the IP/hostname and port shown in the box's Ethernet menu. For example:

```text
node server.mjs --box openasc.local --box-port 64336 --listen 0.0.0.0
```

On Windows the equivalent, without requiring Node.js on PATH, is:

```powershell
.\Run-Controller.cmd --box openasc.local --box-port 64336 --listen 0.0.0.0
```

1. Keep this process running on the PC or Pi.
2. Open the printed **Phone** address on the phone, for example
   `http://192.168.1.20:8088` (the **bridge** address, not the box address).
3. Enter the access key printed by the bridge or the one you set in `OPENASC_PHONE_KEY`.
4. Open **Connect**, then tap **Connect to box**.

The bridge starts disconnected and never reconnects automatically. It shares one
box connection among paired browsers. All paired browsers can operate the station;
manual rotation is owned by the browser that started the hold. The box and desktop
Controller can still change state, and the phone follows the reported state.

The default listener is `127.0.0.1` (this computer only). `--listen 0.0.0.0`
allows station-network access. If Windows asks about Node network access, allow
your **private station network**. No firewall rules are installed by this project.

### Which box port?

| Box connection | Use |
| --- | --- |
| Main, e.g. 64335 | Native status, names, settings and commands; one client. |
| Control, e.g. 64336 | Identical native interface; one additional client. |

Use the port shown by your box; 64335/64336 are examples, not discovery results.
If Main is 65535, Control is 65534. Use different ports for the desktop Controller
and phone bridge. Neither endpoint sends LCD pixels. The physical display and menu
continue independently; Local mode no longer changes network traffic.
See [Ethernet control](../../docs/ETHERNET_CONTROL.md).
The bridge sends a native HELLO and requires both session-matched snapshots.
Older firmware stays disabled and shows an update message; there is no legacy
command fallback.

## Controls

- **Station:** four TX combinations, 160/80/60/40/30/20/17/15/12/10/6 m, other boxes' bands,
  Auto, up to 12 receive antennas, RX enable, separate TX/RX combinations, and a
  power meter with forward power, reflected power and SWR, CAT frequency and segment.
- **Direction:** all available antennas in order on one page, with absolute heading, N/E/S/W target presets, held CW/CCW,
  STOP for all four antenna slots, and named array/stack choices from the box.
- **Settings:** native radio, antenna availability, amplifier PTT/actions, backlight
  and pickup settings; network information and latched errors; and 21 keys using the
  box's programmed keypad assignments. The phone does not drive the physical menu knob.
- **Connect:** named box profiles, connection status, endpoint, disconnect/reconnect
  and phone lock.

Presets fill the heading field; **Turn** sends it. Selecting a manual band changes
the box's band policy to Manual. TX/RX names and submenu options come from the box.
Highlights and headings reflect box reports, never an assumed successful command.
Native ACTION packets do not acknowledge individual control actions. Check the
reported state after a command. Firmware can reject an action because of PTT,
band locks, setup or shutdown. See **Settings → Errors & information** for
reported faults and any available band conflict or bus failure details.

**Settings → Errors & information → Reboot box** asks you to confirm the station,
endpoint and bus address. A reboot disconnects controllers and reloads the box's
last saved settings. The bridge sends one request, then disconnects. The box
does not acknowledge the restart. Tap **Connect → Connect to box** once it is
back online. Demo mode only restarts the simulated box.

Settings are read when a category opens and refreshed every two seconds while it is
visible. **Apply** waits for the box's acknowledgement. Each edit carries the original
value, so another controller or the physical editor can reject a conflicting edit.
Use **Reload settings · discard edits** to accept the current value and start again.
Band/connection changes discard drafts. Array/stack selections use the same
acknowledged, conditional write. The bridge sends one read/write at a time,
prioritizes edits, retries reads only, and never retries an unconfirmed write.
A missing acknowledgement requires a fresh read before another attempt.

## Other boxes

The **Station** page shows the bands of other openASC boxes below the frequency
and segment. The connected box supplies the full list over its existing connection.
Viewing the list opens no other box connections and sends no extra bus commands.

A red band with a **TX** label means that box reported transmit PTT. The display
follows the box's periodic status reports, so brief transmissions between reports
may be missed. Older band lists without PTT information show no TX label.

To label the boxes, add a `boxNames` map to your station JSON. Use decimal WMV
bus addresses (1–254) and names of up to 24 characters.

```json
"boxNames": {"7": "B1", "8": "B2", "9": "C", "10": "D"}
```

The top-level map applies to all profiles. A profile can replace it with its own
map for a different bus. The connected box's name appears above **Station control**.
Other boxes are listed in address order, with **Box 12** as an example of a
default name. **None** means the box reported no selected band. When a box drops
out of the report, its entry disappears. The row hides when the connection goes
stale or no band list has arrived for six seconds.

## Box profiles

Copy `profiles.example.json` to your private `station.json`, replace the example
names and box addresses, then start with `--config station.json`.
Each profile supports the same `box`, `antennas`, `rotators`, `bands` and `powerMeter`
settings as a single-box configuration. Up to 32 profiles are supported. Each needs
a unique `id`; `defaultProfile` selects the initial one. You can override that initial
choice with `--profile box-b`.

Choose **Connect > Box profile**, then tap **Connect to box**. Switching profiles
sends any pending manual-rotation STOP to the old box, closes its connection, and
clears native settings, antenna status and power readings. It does not automatically
connect to the new box. Commands from a browser still showing the previous profile
are rejected. There is one selected profile shared by all phones using this bridge;
run separate bridge instances on different HTTP ports if simultaneous independent
box control is needed. The selection is kept for the current bridge process;
restarting uses `defaultProfile` again.

The original single-box configuration and `--box` command still work. With a
multi-profile file, put each address in its profile instead of using `--box`.
The demo contains two simulated profiles, so you can try switching without hardware.

## Power meter

The meter uses the **same passive Raspberry Pi analyzer HTTP API as the desktop
Controller**. The bridge never opens the USB adapter or sends power queries to the
WMV bus. It can run beside the analyzer on the Pi, or use the analyzer over the LAN
from another Linux/Windows computer. No extra box TCP socket is used.

Set these fields in your station configuration (or inside each box profile):

```json
"powerMeter": {
  "url": "http://raspberrypi:8765",
  "pickup": "box",
  "scale": 0,
  "holdMs": 500,
  "averageSamples": 4
}
```

Use the analyzer's HTTP/HTTPS base URL. If it runs on the bridge computer,
`http://127.0.0.1:8765` works. `pickup: "box"` (the default when omitted) follows the
active pickup address in native box status, including per-band mappings and the
box's manual override. A numeric `pickup` keeps your explicit **decimal bus address**
(1–254); 0 still disables it. Existing numeric profiles retain their behavior.
An empty URL disables input.
`scale: 0` follows the pickup type (150/1000/1500/2000/3000/5000/10000/15000 W), or
set a fixed full-scale wattage. The reflected bar has one tenth of the forward range.

Mappings can vary by band using a partial override, for example:

```json
"bands": {"80m": {"powerMeter": {"pickup": 6, "scale": 2000}}}
```

The large number and bright bar marker hold the peak of received samples;
the filled forward bar averages `averageSamples` (1–16). `holdMs` is 0–10000 ms.
Current forward power, reflected power and SWR are shown separately. SWR is hidden
when forward power is zero or the sensor ratio is invalid. These are sensor samples,
not a reconstruction of RF PEP. The phone polls the bridge every 250 ms.

Unavailable readings stay blank. Idle pickups report every two seconds, so the
meter keeps a measured zero visible for up to five seconds. Nonzero readings,
bars and peak markers clear after two seconds without a sample. Polls do not
refresh sample age or the box inactivity timer. Box disconnects, stale box status,
profile/band/pickup changes, analyzer errors and capture gaps clear prior readings.
The analyzer must be capturing **live** traffic; replay/demo analyzer captures are
rejected. The phone controller's own `--demo` supplies clearly marked simulated power.
The reader starts at the live capture cursor, filters seven-byte `0x70` records by
pickup, rejects malformed/old/out-of-order samples, and uses bounded requests with
timeouts and retry backoff. Legacy raw-TCP power gateways are not supported here.
See [desktop meter behaviour](../../docs/CONTROLLER_POWER_METER.md).

## Antenna names and rotators

Copy `station.example.json` to your own `station.json`, adjust the box address
and analyzer URL, then run:

```text
node server.mjs --config station.json --listen 0.0.0.0
```

The native protocol reports antenna names, enabled flags, mechanical rotators,
arrays and stack choices. Names/options are read once per band context, while
headings and selections arrive in status snapshots. No manual direction mapping is
needed. Old `antennas`/`rotators` configuration fields remain accepted so existing
profiles load: configured antenna names are placeholders while names load, and
configured rotators never override the box's reported control type. Per-band power
meter overrides under `bands` remain supported.

Keep station-specific JSON outside source control. No box settings or firmware
are written by loading this configuration. `--box` and `--box-port` override its
address when needed.

## Connection and rotation behavior

- Commands require both native snapshots (less than three seconds old), with
  matching session and band context. Each action includes that context on the wire.
  Band/context changes and expired status invalidate pending phone commands.
  The UI also stops enabling controls if the bridge is unreachable.
- Switching commands are blocked while status reports active PTT. Firmware guards
  remain authoritative; this browser is not a hardware interlock.
- Holds renew every 350 ms. The bridge sends STOP after 1.2 seconds without renewal,
  with a maximum continuous hold of 15 seconds. Releasing, dragging off the button,
  changing screens, hiding the page, or losing focus also requests STOP.
- A late START cannot overtake the matching RELEASE. A timed-out hold cannot be
  resumed by a delayed renewal. STOP invalidates commands from the previous session.
- The bridge sends a final manual STOP before intentional TCP disconnect/shutdown.
  A broken bridge-to-box link or a killed bridge process can prevent STOP delivery;
  the box/rotator's own protection and local STOP remain necessary.
- Telemetry and browser polls do not renew user inactivity. The box connection
  closes after 10 minutes without a control action. This does not cancel an
  autonomous heading move; use STOP when you want to stop one.
- Rotator headings use the sensor age reported by the box, rather than the age of
  the last TCP snapshot. Unseen headings or reports at least five seconds old show
  as unavailable. A context change also stops an active manual hold; any queued
  release retains its original context so it cannot act on a different band's slot.

## Phone shortcut and HTTPS

The page works over local HTTP. Bookmark it, or use **Add to Home Screen** if your
phone browser offers that option. The app includes a manifest and home-screen
icons. Full installability requires HTTPS with a certificate trusted by your phone
(localhost is only exempt on the device hosting the server), as documented by
[MDN](https://developer.mozilla.org/en-US/docs/Web/Progressive_web_apps/Guides/Making_PWAs_installable).

For a trusted certificate:

```text
node server.mjs --config station.json --listen 0.0.0.0 --tls-cert certificate.pem --tls-key private-key.pem
```

An existing HTTPS reverse proxy can also forward to `127.0.0.1:8088`; preserve the
original Host header. Keep the bridge and box on a trusted LAN or VPN. HTTP does
not encrypt the access key or control traffic. Do not port-forward this controller
or the box to the public Internet. This app deliberately does not cache commands,
replay failed actions, or provide offline controls.

Access keys are random at every live startup unless `OPENASC_PHONE_KEY` is set to
a private value of at least 16 characters. The key stays in the browser tab's
session storage; **Lock this phone** clears it. A background service should use a
persistent key stored in a restricted environment file. Only a newly generated
key is printed at startup. Demo mode is keyless unless this environment variable is set.

## Run on a Raspberry Pi or Windows PC

Copy this entire directory to the bridge computer and install a supported Node.js
runtime from [nodejs.org](https://nodejs.org/). Check `node --version`. No `npm install`
is needed. The command above is identical on Windows and Linux.

For unattended Linux startup, adapt `openasc-phone.service.example` with your user,
Node path, checkout path and environment-file location, then install it through
your normal systemd workflow. The sample is not installed automatically. On Windows,
the same `node server.mjs ...` command can be run by Task Scheduler with the controller
directory as **Start in**. Keep the bridge computer awake during use.

## Validation

From this directory:

```text
node --test test/*.test.mjs
node --check public/app.js
```

Tests verify the identifiers against the firmware headers, stream fragmentation,
native payload delimiter bytes, malformed inputs, current-status/session/PTT guards, hold
expiry/reordering/ownership, pairing and request-origin checks, and exact outgoing
TCP bytes using a loopback fake box. The firmware-reference test expects this
directory to remain under `tools/` in the repository. No test contacts a real box.
Hardware and real iOS/Android qualification remain required before station use.
Additional tests cover power scaling, SWR validity, peak/average separation,
expiry, capture resets, HTTP failures, late-response cancellation, passive analyzer
requests, profile isolation, and STOP delivery to the old box on a profile switch.
Native tests cover handshake/version/session checks, matching snapshot contexts,
box-supplied names and pickup addresses, compare-and-set edits, conflict/busy/PTT
rejections, read retries, unacknowledged writes, and HTTP acknowledgement handling.

All code is GPL-3.0-or-later, following openASC.
