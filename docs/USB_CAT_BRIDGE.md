# USB CAT bridge

`openASC_CAT_Bridge` is a separate background application, independent of the
Configurator and Controller. It connects two existing PC serial ports:

```text
openASC front-panel USB COM port ↔ openASC CAT Bridge ↔ Router 2nd CAT COM port
                                                              ↕
logger ↔ Router primary CAT COM port ↔ microHAM MK2R+ ↔ radio
```

Router sees openASC as a second CAT client and handles sharing with the logger.
The utility does not create virtual COM ports, interpret CAT, or replace Router.
Create/assign the 2nd CAT port in Router itself. This is the documented use of
Router's software CAT splitter; both clients must use matching serial settings.
See the [MK2R+ manual, CAT & 2nd CAT](https://www.microham.com/Downloads/MK2R_English_Manual.pdf),
printed pages 28–29. Enable **Forward autoinformation to CAT port** for the port
used by the bridge. In the tested FTDX101/MK2R+ setup, the trace showed outgoing
`FT;IF;OI;` polls but no return traffic until this option was enabled; matching
replies then arrived within about 60–130 ms. Router documents this option as
forwarding unsolicited updates. The capture establishes the working setting,
but does not establish why Router also withheld the apparent polling replies.

## First setup

1. Use front-panel **2.1.2-dev or later** and its matching Configurator.
   No motherboard/driver firmware update or hardware modification is needed.
2. In the Configurator, enable **CAT interface**, choose the radio model and
   **CAT connection: USB via PC bridge**. Select **CAT-poll** for band decoding,
   or **BCD** with front-panel 2.1.3 to keep BCD band selection while CAT supplies
   segments and radio features; see [RADIO_BAND_FEATURES.md](RADIO_BAND_FEATURES.md).
   Set baud rate and stop bits to match the radio and Router. Send the settings.
3. Exit setup mode and disconnect the Configurator's serial connection.
4. Start `openASC_CAT_Bridge.exe`. Select the **same USB COM port normally used
   to configure the front panel**, and Router's **2nd CAT** virtual COM port for
   that radio. The motherboard's other USB serial channel is not used.
5. Match baud rate and stop bits. Data format is 8 bits, no parity and no flow
   control. Select **Save and start**. Close the window to leave the utility
   running in the notification area; **Exit** in its tray menu stops it.
6. To start automatically, check **Start in the background when I sign in** and
   save. Keep the executable and Qt runtime files in a stable folder. Windows
   startup is per user; this is a tray application, not a pre-login service.
   The Linux source supports desktop-session autostart as well.

Only launch one bridge instance. Starting it again opens the existing settings
window. It retries unavailable/busy/disconnected ports every two seconds, so
Router and the box can start later. It does not show repeated error dialogs.
Both Router and the bridge must remain running for USB CAT to work.

## Configure the box later

While CAT is still connected, hold **Rotate + Sub** for three seconds and let
the box enter **Setup in progress**. This gives any active preamp override its
normal controlled-restoration opportunity. Then choose **Pause for configuration**
in the bridge's tray menu: both COM ports are closed and released. Connect the
Configurator as usual, read/write settings and exit configuration mode. Disconnect
the Configurator, then choose **Resume** in the bridge menu. The bridge window
does not need to remain open during normal operation.

The USB UART switches to the existing setup protocol/baud rate only in setup
mode. Sharing this port between two simultaneously open applications is not
supported. Pausing the bridge is not a request to change bands or radio settings.

## Live CAT traffic diagnostics

Open **CAT traffic…** in the bridge settings window or tray menu. Capture starts
when this window opens and stops when it closes; the serial bridge continues
forwarding either way. **Capture traffic** can pause the trace without pausing
the connection. **Clear** resets the captured byte counters and retained rows.

The view shows timestamps and both directions independently:

- **openASC → Radio/Router**: bytes received from the box's USB port.
- **Radio/Router → openASC**: bytes received from Router's second CAT port.

It shows readable CAT text, with escaped control/binary bytes, and optional
**Show hex bytes**. Serial reads can split one command over several rows or put
several commands into one row; this is a raw trace, not a CAT command parser.
Data from Router is what Router delivers to this client, rather than a direct
probe of the radio's physical serial connector. A received row is not evidence
that the destination radio accepted the command. Connection errors and retries
appear as Bridge events; the connected status includes ports, baud and stop bits.

Each direction has a captured-byte count and last-received timestamp. The view
keeps at most 1,000 rows, with 128 raw bytes per row; the discarded-row counter
makes truncation visible. Logging adds no requests, changes no data, and does
not replay commands. **Copy log** and **Save log…** export the retained trace
including ASCII and hex, regardless of which columns are visible.

For a box with no CAT response, open the window and wait through a few polls:

1. If both byte counters stay zero, check that the bridge reports Connected,
   the front panel has **CAT interface enabled**, **USB via PC bridge** selected,
   and its baud/stop bits agree with Router and the bridge. Leave setup mode and
   release TX if the box's TX polling pause is enabled.
2. Requests from openASC but no radio/Router bytes point to the Router/radio side:
   check the selected second CAT port and Router's radio connection/configuration,
   including **Forward autoinformation to CAT port** for that port.
3. If both directions contain data, save the log for protocol/firmware diagnosis.
   FTDX101 polling normally includes `FT;IF;OI;`; K3 uses `IF;FA;FB;`.

Front-panel **2.1.3** continues frequency polling with **BCD band decoding** and
CAT enabled. BCD still chooses the band; matching fresh CAT data chooses its
segment. TX policy and temporary preamp/power transactions can defer ordinary
frequency polls. The diagnostic bridge requires no additional firmware update.

## Behavior and limitations

- The radio connector remains the default CAT source for older INIs/EEPROMs.
  In USB mode it is inactive; the USB data stream is observed as radio replies
  and is never echoed back to Router or forwarded onto the radio connector.
- USB CAT-poll keeps polling even if the logger has enabled radio auto-info.
  Router already isolates clients, so the inline bridge's passive AI fallback
  is unnecessary. The existing no-poll-during-TX and missing-radio policies
  still apply. Incomplete ASCII replies are discarded at the normal gap timeout;
  unanswered requests can expire so polling recovers when the PC reconnects.
- Front-panel **2.1.4-dev** serializes FTDX101 USB `FT;`, `IF;` and `OI;`
  queries, including band-power context checks: wait for a matching reply,
  leave a 100 ms gap, then request the next item. A two-second missing reply
  cancels the unsent remainder. TX polling policy applies between queries;
  control context checks always pause during TX. Forwarded automatic updates
  do not need to stop for 100 ms before a new USB query can be sent.
  Other radio profiles and inline query batches retain their format.
  The user's working [Power-Set-FTDX101MP program](https://github.com/sm2wmv/Power-Set-FTDX101MP/blob/main/mainwindow.cpp)
  sends `FA;` and `PC;` back-to-back once per second and reads buffered replies
  every 250 ms, at 38400 8N1 without flow control. Therefore batching alone is
  not established as the cause: its command set differs from openASC's TX-VFO
  and clarifier-aware context reads. Keep those TX-context checks rather than
  replacing them with MAIN frequency, which is not necessarily the TX VFO.
  The 2.1.4 retest still failed with both Forward autoinformation checkboxes
  disabled, including after swapping the CAT ports and slowing DXLog to a
  1,000 ms update interval. In cat3.log, openASC is H1: all nine FT requests
  receive FT0 from the radio within 15–31 ms, but Router labels every answer
  A-RX and subsequently times out all nine H1 requests. Docklight also misses
  occasional IF/FT replies in this setup; sending them rapidly yields more
  replies. This behavior is reproducible without the openASC bridge/firmware.
  The user then confirmed communication works with Forward autoinformation
  enabled. Keep it enabled on the port used by openASC; the checkbox is per
  port, so recheck it after exchanging clients. Query pacing alone did not
  solve this setup's missing replies. No separate probe is needed for this
  resolved forwarding problem.
- Pending the next firmware package, FTDX101 USB preamp operations use a 25 ms
  gap after a matching reply instead of 100 ms. They may discard the unsent
  remainder of a routine frequency poll, but wait for an already-sent query
  and never interrupt a band-power context check. The four-step preamp switch
  retains both MAIN-band checks, the original-setting read and the write with
  readback; its three inter-step gaps total 75 ms instead of 300 ms. Ordinary
  FT/IF/OI polling and power verification keep their 100 ms pacing. These
  changes add no CAT queries or WMV traffic; actual latency also includes
  Router/radio response time. Inline CAT and K3 pacing are unchanged.
- The utility forwards raw bytes, with no newline conversions, generated CAT
  commands or DTR/RTS forwarding. Both serial control outputs are set inactive.
  It does not key the radio or add any WMV bus messages.
- Buffers are bounded. A failure closes both ports and discards queued bytes;
  it never replays old queued commands after reconnection. Stop/pause releases
  both ports. Long unframed MP/MKV binary replies still require box CAT
  reinitialization after framing loss; see [RADIO_CAT.md](RADIO_CAT.md).
- The current utility supports one box/Router-port pair. Linux source is
  supported, but Windows is the tested desktop target and microHAM Router
  availability is platform dependent. FTDX101/MK2R+ communication is confirmed
  with forwarding enabled; the shorter preamp timing and other radio profiles
  still need hardware verification.

## Build and tests

Use the same Qt 6 toolchain as the Configurator, including Widgets, SerialPort,
Network and Test. If SerialPort was built separately, set `Qt6SerialPort_DIR`.

```sh
cmake -S c/openASC_CAT_bridge -B build/cat-bridge -DCMAKE_BUILD_TYPE=Release
cmake --build build/cat-bridge
ctest --test-dir build/cat-bridge --output-on-failure
```

Tests cover binary/ASCII byte preservation in both directions, partial writes,
backpressure, bounded queues, disconnect/pause without command replay, invalid
port choices, missing-port retry state and the settings window. Diagnostic tests
also cover capture on/off without changing forwarding, partial/write-failed
traffic, escaping and hex, bounded retention, counters, export and window controls.
Windows login
registration is only changed by **Save and start**, not by automated tests.
Bridge preferences are separate from station INI files, in per-user
`openASC/CAT Bridge.ini`. Windows autostart uses the current user's Run key;
Linux uses `~/.config/autostart/openasc-cat-bridge.desktop` (or `XDG_CONFIG_HOME`).
