# Front-panel 2.0.3 test update

This build includes all 2.0.2 fixes plus faster TX antenna switching and per-band
power-meter bargraph scales. Update the front panel and use the included
Configurator for the new setting. Motherboard, driver and Controller binaries
are unchanged from 2.0.2; the original motherboard and drivers remain usable.

## Switching timing

After old TX-path outputs are cleared and both links acknowledge them, wait
5 ms before activating replacement outputs. This also applies to startup
recovery clears. The final 200 ms delay before releasing PTT is retained.
The timing constants are independent; normal changes remove 195 ms of waiting.
Lost/delayed acknowledgements still prevent activation, and dedicated RX antennas
still switch without PTT inhibition. No bus frame or timing format changes.

## Power-meter scale

In the Configurator's first tab, choose the PowerMeter band and set **Bar full
scale**. **From power meter** (zero) uses its reported range; enter watts for a
custom maximum, such as 3000 W or 10000 W. All bands applies the value to every
band. The reflected bar retains one-third of the forward scale. Filled bars
and peak markers use this setting; numeric power and protection are unchanged.

Values survive INI save/load and box-to-GUI readback. Missing old settings default
to From power meter. A separate 23-byte record fits in unused EEPROM space, so
the table and legacy records do not move and no forced configuration is needed.
The firmware uses two extra bytes of static RAM. See CONFIGURATOR.md for the
readback v4 and setup-extension details; uploads need front-panel 2.0.3 or later.

For testing, compare TX antenna changes with 2.0.2, confirm the normal PTT holdoff,
then try different full scales on two bands and switch between them. Check that
the displayed watts stay the same while the bar height changes. Read the box
back into the GUI and save/reload its INI to verify the scale selections.

Host tests cover acknowledgement ordering, 5 ms release/200 ms PTT boundaries,
clock wrap, per-band loading, scaling/averaging/peaks, storage corruption,
readback versions 1–4 and INI/upload interoperability. Physical testing is pending.
