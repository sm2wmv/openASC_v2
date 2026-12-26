# Radio power, frequency status and BCD/CAT segments

Branch `codex/radio-band-features`, based on packaged commit `6862c9a`.
Front-panel version **2.1.3-dev**, setup readback **8**, Configurator INI **3**.
The matching test package includes firmware, Configurator, Controller, background
CAT Bridge and Qt runtimes. The previous 2.1.2 package is preserved. Controller
layout, background CAT Bridge behavior and WMV wire protocol are unchanged.

## Radio power on band entry

In the Configurator's **Radio features** tab, enable automatic radio power and
set the desired watts for each band. **Unchanged** (zero) skips the command and
this feature's PTT inhibit for that band. The global default is disabled; all
band values default to Unchanged. Radio power is independent of the power-meter
bargraph scale and protection thresholds.

The box has two menu entries:

- **Radio power**: ON/OFF for the complete feature. Selecting ON also applies or
  retries the current band's saved setting, while receiving.
- **Band power**: shows only the selected band and its saved watts, or Unchanged.
  Turn the encoder to edit and press it to save. The change is used at the next
  band entry; selecting Radio power ON can apply it sooner. A band change while
  editing cancels the draft so it cannot be saved to a different band.

Menu changes are saved in EEPROM and survive restart. PTT must be released to
commit them. Selecting None cancels the pending power operation; the ordinary
no-band interlock remains. Restart reloads the enabled setting and begins a new
verification when a band is selected. Segment and antenna changes within the
same band do not reapply power.

On a nonzero band's entry, the panel inhibits PTT, obtains fresh TX-band context,
sends the power command with a readback, and checks TX-band context again before
releasing **only this feature's inhibit**. Other sequencing, relay delivery,
storage, band-conflict and amplifier guards retain control. The status field
shows `CAT power: verifying` or `CAT power: not verified` during the operation or
after failure.

No reply, rejection, wrong band or wrong power leaves the power inhibit latched.
Each attempt has a two-second reply deadline and a twelve-second overall
allowance, with at most three initial context requests. In the next firmware
build, a failed operation retries automatically after five seconds while
receiving, keeping PTT inhibited until the complete verification succeeds.
The retry obtains fresh TX-band context and retains the original band-entry
power target; editing Band power does not change an already pending target.
After TX, a failed operation waits five seconds before retrying. Existing
preamp transactions finish first. No new power commands are queued during TX;
the active attempt's timers pause then. Radio power OFF or band None cancels
retries. Rapid band changes supersede the target. UART reply ownership still
prevents issuing commands over an unfinished exchange, including across retries.
The packaged 2.1.3 firmware instead requires Radio power ON to retry explicitly.
Selecting ON still applies the current band's saved setting immediately in RX.
The next build also removes the `Select ON to retry` and `Next band change`
menu hints; the Band power page shows the current band and its watts.

After confirmation, the panel does **not** monitor or enforce power. A later
front-panel power adjustment, CAT power change or CAT outage does not reapply
the value or create a power-policy inhibit. Ordinary radio-presence/band-off
behavior still applies. These checks verify the radio's reported setting, not
measured RF output.

### Supported radio commands

- **FTDX101D/MP**: basic `PCnnn;PC;`, with exact watt readback. The D supports
  5–100 W and MP 5–200 W. They share the existing profile, so the Configurator
  permits 5–200 W; a D that rejects or limits a higher request fails verification.
  See the [Yaesu CAT manual, PC](https://www.yaesu.com/Files/4CB893D7-1018-01AF-FA97E9E9AD48B50C/FTDX101MP_D_CAT_OM_ENG_2308-L.pdf).
- **Elecraft K3**: 1–110 W, subject to the radio's own limit. Read `IC;` first;
  reject mW/transverter, TX TEST and BSET contexts. Send the basic watt command
  `PCnnn;PC;`; accept either basic watts or extended replies with their documented
  units. Do not send the extended SET's PA-bypass digit or change K2/K3 command
  modes. A QRP-limited or incompatible response fails verification. See the
  [Elecraft programmer's reference, IC and PC](https://ftp.elecraft.com/K3S/Manuals%20Downloads/K3S%26K3%26KX3%26KX2%20Pgmrs%20Ref%2C%20G5.pdf).

Other radio profiles retain their frequency support but cannot enable automatic
power in the Configurator. Firmware also rejects an enabled nonzero power policy
for unsupported models or disabled CAT, keeping its inhibit active.

## Frequency and manual segment status

**Misc → Status field → Radio CAT frequency** selects permanent frequency status.
Alternatively set **Radio features → Frequency change** to 1–60 seconds to show
frequency after tuning and then restore the normal status field, for example
amplifier standby/power status. Zero disables the temporary message. Further
frequency changes refresh its deadline.

The value uses the selected profile's frequency meaning: TX frequency including
supported split/XIT for TX-aware profiles, the legacy interpretation otherwise.
The next firmware build displays the selected segment and compact frequency,
for example `S1 TX: 3.503.33` (10-Hz resolution), with no unit. S1 identifies
the box's selected relay segment; it updates even if the frequency is unchanged.
No selected/valid segment is shown as `S-`. Frequency decoding still retains
1-Hz precision internally; packaged 2.1.4 displayed only `14.250.33`.
Data expires after the greater of five seconds or two
configured poll periods plus two seconds; selector-only replies do not refresh
it. Permanent status then shows `S2 CAT: --.---.--`, retaining the selected segment. Passive CAT monitoring can
legitimately become stale when the radio is quiet. No extra polls are added for
the display.

Assign **Previous band segment** and **Next band segment** to AUX buttons under
**External control**. They clamp at the band's configured first/last segment,
use the existing relay-delta/ACK/settling path and never tune the radio. TX blocks
the action. In Auto mode, live CAT segment selection takes precedence; a BCD box
without fresh CAT data permits these manual steps. Pressing a numbered
**Select segment 1–6** key on the keypad or AUX overrides CAT for that band.
The front panel marks the selected segment with an asterisk, for example
`S2* TX: 21.040.30`. A radio dropout releases the outputs. The same band
recovers its manual segment when it returns. Choosing a different band or
explicitly selecting **None** clears the override. CAT frequency reporting
and automatic band selection continue during the override.

A checked **AMP TUNE** flag also recalls that segment's amplifier preset after
an explicit manual selection, including without CAT. Switching to Operate
recalls the manually selected segment during an override. In automatic segment
control, a recall waits for fresh CAT matching both the band and segment.
A new checked segment can redirect the amplifier while it reports TUNING.
The latest selection must be confirmed before PTT is released. See
[CONFIGURATOR.md](CONFIGURATOR.md#amp-tune-per-band-segment) for the guards and
settings format. The Controller shows `S2 - 7.085.00` before its antenna names.

**Manual segment** controls how long its segment number and frequency range
appear, for example `S2 3500-3600 kHz`. Default is three seconds; zero disables
it. This message temporarily takes precedence over frequency changes. Band None
or a band change clears the old segment message. Both features use the existing
status field and respect menu/view ownership and priority messages.

## BCD band decoding alongside CAT

Choose BCD for band decoding and independently enable CAT with the appropriate
radio model/source. BCD remains authoritative for the selected band. In Auto,
fresh CAT frequency can select a segment only if it maps to that BCD band.

On automatic band entry, start at segment 1 unless matching fresh CAT data
is already available or a manual override is being restored. On CAT loss
or disagreement, retain the last segment and BCD band.
A fresh BCD None indication still deselects the band. CAT silence cannot turn
a valid BCD band into None, including while Controller band control is Manual.
Motherboard BCD polls continue during preamp/power transactions. Read-only CAT
polling during TX follows the configured option; BCD and relay changes retain
their existing TX guards.

An enabled nonzero power policy still needs matching CAT band and power readback;
BCD alone cannot satisfy that verification. No new WMV messages, heartbeat rate
changes or driver/motherboard firmware updates are required.

## Storage and validation

The 19-byte CRC-protected record occupies previously unused EEPROM addresses
8229–8247. Layout 6, its ready marker and the 19,712-byte allocation stay intact.
Existing layout-6 configurations boot with defaults. Recognizable corrupt power
records, including one damaged header byte, trigger the storage interlock.

New INIs use format 3, so older Configurators reject them instead of dropping the
power policy silently. The new Configurator imports old INIs and readback 1–7,
but uploads require the matching 2.1.3/readback-8 firmware. Full configuration is
needed only for the existing pre-layout-6 migration or to apply the new settings.

Host tests cover timeout/rejection/wrong-band/readback failure, logger races,
TX pause, rapid changes, other PTT guards, K3 units and basic-only writes, exact
frequency/staleness, status deadlines/wrap, BCD authority, manual segments and
relay deltas, EEPROM CRC/defaults and editing during band changes. Configurator
tests cover GUI/INI/upload/readback round trips, old-record defaults and invalid
settings. AVR and host results do not replace radio/MK2R+ hardware testing.
