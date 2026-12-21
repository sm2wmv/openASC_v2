// SPDX-License-Identifier: GPL-3.0-or-later
import net from 'node:net';
import {randomUUID, randomBytes} from 'node:crypto';
import {CMD, ITEM, VERSION, BANDS, BUTTONS, Decoder, emptyState, encode, freshState, actionPayload} from './protocol.mjs';
import {NativeClient, ControlError, SETTING_LIMITS, SETTING_PAGES} from './native.mjs';
import {AnalyzerMeter, meterConfig} from './powermeter.mjs';
export {ControlError} from './native.mjs';
const integer = (value, min, max) => Number.isInteger(value) && value >= min && value <= max;
// Front panels normally send a full band list at least every 1.5 seconds.
const PEER_TIMEOUT = 6000;
export const DEMO_CONFIG = {name: 'Demo station', antennas: ['Main Yagi', 'Dipole', 'Vertical', 'Spare'],
  boxNames: {7: 'B1', 8: 'B2', 9: 'C', 10: 'D'},
  powerMeter: {pickup: 5, scale: 2000, holdMs: 500, averageSamples: 4},
  rotators: [{index: 0, label: 'Main Yagi', type: 'rotator'},
    {index: 2, label: '4-square', type: 'array', directions: ['NE', 'SE', 'SW', 'NW']}]};

export function validateConfig(input = {}) {
  const c = {name: 'openASC', box: {host: '', port: 64336}, boxNames: {},
    antennas: ['Antenna 1', 'Antenna 2', 'Antenna 3', 'Antenna 4'], rotators: [], bands: {}, ...input};
  c.box = {host: '', port: 64336, ...input.box};
  c.powerMeter = meterConfig(input.powerMeter);
  if (typeof c.name !== 'string' || c.name.length > 60 || typeof c.box.host !== 'string' ||
      c.box.host.length > 253 || !integer(c.box.port, 1, 65535)) throw new Error('Invalid station name or box address/port');
  if (!c.boxNames || typeof c.boxNames !== 'object' || Array.isArray(c.boxNames) ||
      Object.entries(c.boxNames).some(([address, name]) =>
        !integer(Number(address), 1, 254) || String(Number(address)) !== address ||
        typeof name !== 'string' || !name.trim() || name.length > 24))
    throw new Error('boxNames must map bus addresses 1–254 to names of 1–24 characters');
  const validateLayout = layout => {
    if (layout.powerMeter !== undefined) layout.powerMeter = meterConfig(layout.powerMeter, true);
    if (layout.antennas !== undefined && (!Array.isArray(layout.antennas) || layout.antennas.length !== 4 ||
      layout.antennas.some(n => typeof n !== 'string' || n.length > 40))) throw new Error('antennas must contain four names');
    if (layout.rotators !== undefined) {
      if (!Array.isArray(layout.rotators) || layout.rotators.length > 4) throw new Error('rotators must be an array of up to four entries');
      const used = new Set();
      for (const r of layout.rotators) {
        if (!r || !integer(r.index, 0, 3) || used.has(r.index) || !['rotator', 'array'].includes(r.type) ||
            typeof r.label !== 'string' || r.label.length > 40) throw new Error('Invalid rotator entry');
        used.add(r.index);
        if (r.type === 'array' && (!Array.isArray(r.directions) || r.directions.length < 1 || r.directions.length > 8 ||
          r.directions.some(n => typeof n !== 'string' || n.length > 30))) throw new Error('Array needs 1–8 direction names');
      }
    }
  };
  validateLayout(c);
  if (!c.bands || typeof c.bands !== 'object' || Array.isArray(c.bands)) throw new Error('Invalid bands configuration');
  for (const [band, layout] of Object.entries(c.bands)) {
    if (!BANDS.includes(band) || !layout || typeof layout !== 'object') throw new Error('Invalid band layout');
    validateLayout(layout);
  }
  return c;
}

export function stationProfiles(input, demo = false) {
  const entries = input.profiles === undefined ? [{...input, id: 'default'}] : input.profiles;
  if (!Array.isArray(entries) || !entries.length || entries.length > 32) throw new Error('Provide 1–32 box profiles');
  const defaults = demo ? {...DEMO_CONFIG} : {};
  if (input.boxNames !== undefined) defaults.boxNames = input.boxNames;
  const ids = new Set();
  const profiles = entries.map(entry => {
    if (!entry || typeof entry.id !== 'string' || !/^[a-zA-Z0-9_-]{1,40}$/.test(entry.id) || ids.has(entry.id))
      throw new Error('Each profile needs a unique id (letters, numbers, dash or underscore)');
    ids.add(entry.id);
    return {id: entry.id, config: validateConfig({...defaults, ...entry})};
  });
  const selected = input.defaultProfile ?? profiles[0].id;
  if (!ids.has(selected)) throw new Error('defaultProfile does not match a profile id');
  return {profiles, selected};
}

export class Bridge {
  constructor({config = {}, demo = false, now = Date.now, manualTimeout = 1200, maxHold = 15000,
    staleAfter = 3000, idleAfter = 600000} = {}) {
    const stations = stationProfiles(config, demo);
    this.profiles = stations.profiles; this.profileId = stations.selected;
    this.config = this.profiles.find(p => p.id === this.profileId).config;
    this.context = randomUUID();
    this.meter = new AnalyzerMeter({now});
    this.demo = demo; this.now = now; this.manualTimeout = manualTimeout;
    this.maxHold = maxHold; this.staleAfter = staleAfter; this.idleAfter = idleAfter;
    this.state = emptyState(); this.socket = null; this.manual = null;
    this.native = null; this.settingsReadAt = new Map(); this.wasFresh = false;
    this.cancelled = new Map(); this.targets = new Map(); this.lastUser = now();
    this.timer = setInterval(() => this.tick(), 100); this.timer.unref();
  }
  layout() {
    const configured = {...this.config, ...this.config.bands[BANDS[this.state.band]]};
    const antennas = this.state.antennaInfo.map((a, i) => a?.name || configured.antennas[i]);
    const rotators = [];
    if (this.state.band) for (let index = 0; index < 4; index++) {
      const report = this.state.rotators[index], a = this.state.antennaInfo[index];
      if (report?.kind === 1) rotators.push({index, label: antennas[index], type: 'rotator'});
      else if (a?.count && a.options.every(n => n !== null)) rotators.push({index, label: antennas[index],
        type: a.type === 1 ? 'array' : 'stack', directions: a.options});
    }
    return {...configured, antennas, rotators};
  }
  fresh() { return freshState(this.state, this.now(), this.staleAfter); }
  expireStatus() {
    this.stopManual(); this.native?.cancel('Box status expired; reload settings');
    this.state.peers = []; this.state.peersAt = null;
    this.state.session = randomUUID(); this.state.settings = {}; this.settingsReadAt.clear(); this.wasFresh = false;
  }
  syncMeter() {
    const band = BANDS[this.state.band];
    const settings = {...this.config.powerMeter, ...this.config.bands[band]?.powerMeter};
    if (settings.pickup === 'box') settings.pickup = this.state.pickup;
    const stationFresh = this.fresh();
    const active = stationFresh && this.state.band > 0 && settings.pickup > 0 && (this.demo || Boolean(settings.url));
    const reason = !settings.url && !this.demo ? 'Set the analyzer URL in this profile' :
      !stationFresh ? 'Connect to the box to read power' : !this.state.band ? 'Select an operating band' : 'No pickup mapped for this band';
    this.meter.configure(`${this.context}:${this.state.session}:${this.state.bandContext}`, settings, active, reason, this.demo);
  }
  selectProfile(id) {
    const profile = this.profiles.find(p => p.id === id);
    if (!profile) throw new ControlError('Unknown box profile', 400);
    if (id === this.profileId) return;
    this.disconnect(); // Flush any manual STOP to the previous box first.
    this.context = randomUUID(); this.profileId = id; this.config = profile.config;
    this.syncMeter();
  }
  snapshot() {
    this.syncMeter();
    const now = this.now(), layout = this.layout();
    const {wireSession, peers, peersAt, ...publicState} = this.state;
    const fresh = this.fresh(), names = this.config.boxNames;
    const peersFresh = fresh && peersAt !== null && now >= peersAt && now - peersAt < PEER_TIMEOUT;
    return {...publicState, serverTime: now, demo: this.demo, name: this.config.name,
      boxName: fresh ? names[this.state.address] || '' : '',
      peers: peersFresh ? peers.filter(p => p.address !== this.state.address)
        .sort((a, b) => a.address - b.address)
        .map(p => ({...p, name: names[p.address] || `Box ${p.address}`})) : [],
      nativeStatus: !this.state.connected ? '' : fresh ? this.state.busy ? 'Box setup / shutdown in progress' : '' :
        this.state.bandContext !== null ? 'Waiting for current box state' :
        now - this.state.connectedAt >= 3000 ? 'Update front-panel firmware to 2.2.0-dev or newer for native control.' : 'Waiting for native box status…',
      context: this.context, profileId: this.profileId,
      profiles: this.profiles.map(p => ({id: p.id, name: p.config.name, endpoint: this.demo ? 'Simulated box' : `${p.config.box.host}:${p.config.box.port}`})),
      power: this.meter.snapshot(),
      endpoint: this.demo ? 'Simulated box' : `${this.config.box.host}:${this.config.box.port}`,
      fresh,
      statusAge: this.state.statusAt ? Math.max(0, now - this.state.statusAt) : null,
      antennas: layout.antennas, controls: layout.rotators, bands: BANDS,
      manual: this.manual ? {index: this.manual.index, direction: this.manual.direction} : null,
      rotators: Object.fromEntries(Object.entries(this.state.rotators).map(([k, v]) =>
        [k, {...v, age: v.sampleAge === null ? null : (v.sampleAge || 0) + Math.max(0, now - v.receivedAt)}]))};
  }
  connect() {
    if (this.state.connected || this.state.connecting) return;
    if (!this.demo && !this.config.box.host) throw new ControlError('Start the bridge with --box HOST or a station configuration.', 400);
    this.state = {...emptyState(), session: randomUUID(), connecting: true};
    this.settingsReadAt.clear(); this.wasFresh = false;
    this.state.wireSession = randomBytes(4).toString('hex');
    this.native = new NativeClient(this.state, (command, data) => this.sendFrame(command, data), this.now);
    this.lastUser = this.now();
    if (this.demo) {
      Object.assign(this.state, {connecting: false, connected: true, band: 5, mode: 1, bandContext: 1, detailsContext: 1,
        panelAt: this.now(), detailsAt: this.now(), connectedAt: this.now(), pickup: this.config.powerMeter.pickup === 'box' ? 5 : this.config.powerMeter.pickup,
        address: 1, segment: 1, frequency: 14200000, selectedAntennas: 1, rxEnabled: true, txrxAllowed: true,
        peersAt: this.now(), peers: [{address: 7, band: 2}, {address: 8, band: 7}, {address: 9, band: 3}, {address: 10, band: 0}],
        ptt: 0, leds: 2 | (1 << 13), rx: 1, statusAt: this.now(),
        information: {firmware: '2.2.0-dev (demo)', radioModel: 6, catEnabled: true, preampAvailable: true,
          ampEnabled: true, ampFunctions: 11, ampPresets: 6}, amp: {flags: 1, state: 0, band: 5, segment: 0, antennas: 1, known: true},
        network: {ip: '192.168.1.50', gateway: '192.168.1.1', subnet: '255.255.255.0', ports: [64335, 64336]},
        rxNames: {1: 'North America', 2: 'Europe', 3: 'Asia / Pacific', 4: 'South America'},
        rotators: {0: {kind: 1, heading: 45, flags: 0, sampleAge: 0, receivedAt: this.now()},
          2: {kind: 2, heading: 0, flags: 0, sampleAge: 0, receivedAt: this.now()}}});
      this.demoMetadata();
      return;
    }
    const socket = new net.Socket(); this.socket = socket;
    const decoder = new Decoder();
    const deadline = setTimeout(() => socket.destroy(new Error('Box connection timed out')), 10000);
    deadline.unref();
    socket.setNoDelay(true); socket.setKeepAlive(true, 5000);
    socket.on('connect', () => {
      clearTimeout(deadline);
      if (this.socket !== socket) return;
      this.state.connected = true; this.state.connecting = false;
      this.state.connectedAt = this.now();
      this.sendFrame(CMD.HELLO, Buffer.concat([Buffer.from([VERSION]), Buffer.from(this.state.wireSession, 'hex')]));
    });
    socket.on('data', chunk => {
      if (this.socket !== socket) return;
      try {
        if (this.wasFresh && !this.fresh()) this.expireStatus();
        // TCP chunks may split or combine the bounded native frames.
        for (let offset = 0; offset < chunk.length; offset += 4096)
          for (const frame of decoder.push(chunk.subarray(offset, offset + 4096))) {
            const oldContext = this.state.bandContext, oldBand = this.state.band;
            this.native.receive(frame);
            if (oldContext !== this.state.bandContext || oldBand !== this.state.band) {
              this.stopManual(); this.state.session = randomUUID(); this.settingsReadAt.clear();
            }
            if (this.state.ptt === 2 || this.state.busy) this.stopManual();
          }
      } catch (error) { socket.destroy(error); }
    });
    socket.on('error', error => { if (this.socket === socket) this.state.error = `Box connection: ${error.message}`; });
    socket.on('close', () => {
      clearTimeout(deadline);
      if (this.socket !== socket) return;
      this.socket = null; this.manual = null; this.targets.clear();
      this.native?.cancel('Box disconnected; reload settings');
      Object.assign(this.state, {connected: false, connecting: false, statusAt: 0, panelAt: 0, detailsAt: 0, session: randomUUID()});
      if (!this.state.error) this.state.error = 'The box closed the connection. Reconnect when ready.';
      this.syncMeter();
    });
    socket.connect(this.config.box.port, this.config.box.host);
  }
  disconnect(reason = '', closeDelay = 0) {
    this.stopManual();
    this.native?.cancel('Box disconnected; reload settings'); this.native = null;
    const socket = this.socket; this.socket = null;
    if (socket) {
      // F4 drops unread data on TCP close. After a reboot request give the
      // box time to process it, with this session already invalidated.
      const end = closeDelay ? setTimeout(() => socket.end(), closeDelay).unref() : null;
      if (!end) socket.end();
      const timer = setTimeout(() => socket.destroy(), closeDelay + 500).unref();
      socket.once('close', () => { clearTimeout(end); clearTimeout(timer); });
    }
    this.targets.clear();
    this.state = {...emptyState(), error: reason};
    this.syncMeter();
  }
  sendFrame(command, data) {
    if (!this.state.connected) throw new ControlError('Connect to the box first.');
    if (!this.socket || this.socket.destroyed || this.socket.writableLength > 4096) {
      this.disconnect('Box connection is blocked.'); throw new ControlError('Box connection is blocked.');
    }
    this.socket.write(encode(command, data));
  }
  send(command, data = [], context = this.state.bandContext) {
    if (!this.state.connected || context === null) throw new ControlError('Waiting for native box status.');
    if (this.demo) return this.simulate(command, Buffer.from(data));
    this.sendFrame(CMD.ACTION, actionPayload(this.state.wireSession, context, command, data));
  }
  cancel(gesture) {
    if (typeof gesture !== 'string' || !/^[a-zA-Z0-9-]{8,80}$/.test(gesture)) throw new ControlError('Invalid hold identifier', 400);
    // Bounded replay tombstones: a late START cannot overtake its STOP.
    if (!this.cancelled.has(gesture) && this.cancelled.size >= 256) throw new ControlError('Too many recent holds. Wait a minute.', 429);
    this.cancelled.set(gesture, this.now());
  }
  stopManual() {
    const held = this.manual;
    if (!held) return;
    this.manual = null;
    this.cancelled.set(held.gesture, this.now());
    if (this.state.connected) {
      try { this.send(CMD.STOP, [held.index], held.bandContext); } catch { /* Connection failure is surfaced by send(). */ }
    }
  }
  command(body, client = '') {
    if (!body || typeof body !== 'object' || Array.isArray(body)) throw new ControlError('Invalid command', 400);
    const {action, session} = body;
    // A command from a phone still showing box A must never operate box B.
    // RELEASE is a gesture-specific cleanup and remains safe across switches.
    if (action !== 'release' && (this.profiles.length > 1 || body.context !== undefined) && body.context !== this.context)
      throw new ControlError('The selected box changed. Wait for the current profile.');
    if (action === 'profile') { this.selectProfile(body.profileId); return; }
    if (action === 'connect') { this.connect(); return; }
    if (action === 'disconnect') { this.disconnect(); return; }
    if (action === 'release') {
      this.cancel(body.gesture);
      if (this.manual?.gesture === body.gesture && this.manual.client === client) this.stopManual();
      return;
    }
    if (action === 'stop') {
      this.stopManual();
      this.native?.cancel('Stopped; reload settings');
      this.native?.loadMissingMetadata();
      this.state.session = randomUUID(); // Reject commands already in flight before STOP.
      // STOP is deliberately permitted with stale telemetry and any session.
      if (this.state.connected && this.state.bandContext !== null) for (let i = 0; i < 4; i++) this.send(CMD.STOP, [i]);
      this.lastUser = this.now(); return;
    }
    if (!this.snapshot().fresh || !session || session !== this.state.session)
      throw new ControlError('Waiting for current box status. Reconnect if it does not return.');
    if (this.state.busy) throw new ControlError('Box setup / shutdown in progress.');
    if (action === 'settings') {
      if (!Object.hasOwn(SETTING_PAGES, body.page)) throw new ControlError('Unknown settings page', 400);
      if (this.demo) return;
      if (this.now() - (this.settingsReadAt.get(body.page) ?? -Infinity) >= 2000) {
        this.settingsReadAt.set(body.page, this.now());
        for (const item of SETTING_PAGES[body.page])
          if (this.state.band || ![ITEM.BAND_POWER, ITEM.ANT_DISABLED].includes(item)) this.native.read(item);
      }
      return; // Passive reads never extend the inactivity lease.
    }
    if (action === 'setting' || action === 'sub') return this.edit(body);
    if (this.state.ptt === 2) throw new ControlError('The radio is transmitting. Wait for receive.');
    this.lastUser = this.now();
    const index = body.index;
    if (['heading', 'hold', 'renew', 'array'].includes(action)) {
      const control = this.layout().rotators.find(r => r.index === index);
      if (!integer(index, 0, 3) || !control) throw new ControlError('The box has not reported a direction control for this antenna.', 400);
      if (action === 'array') {
        if (control.type !== 'array' || !integer(body.direction, 0, control.directions.length - 1))
          throw new ControlError('Invalid array direction', 400);
        throw new ControlError('Reload the phone page to use acknowledged submenu controls.');
      }
      if (control.type !== 'rotator') throw new ControlError('This is a fixed-direction array.', 400);
      if (action === 'heading') {
        if (!integer(body.heading, 0, 359)) throw new ControlError('Enter a heading from 0 to 359 degrees.', 400);
        if (this.manual) throw new ControlError('Release the manual rotation button first.');
        this.send(CMD.HEADING, [index, body.heading >> 8, body.heading & 255]); return;
      }
      if (typeof body.gesture !== 'string' || !/^[a-zA-Z0-9-]{8,80}$/.test(body.gesture)) throw new ControlError('Invalid hold identifier', 400);
      if (this.cancelled.has(body.gesture)) throw new ControlError('Hold ended. Release and press again.');
      if (action === 'renew') {
        if (!this.manual || this.manual.gesture !== body.gesture || this.manual.client !== client || this.manual.index !== index)
          throw new ControlError('Hold expired. Release and press again.');
        if (this.now() > this.manual.expires || this.now() - this.manual.started >= this.maxHold) {
          this.stopManual(); throw new ControlError('Hold expired. Release and press again.');
        }
        this.manual.expires = this.now() + this.manualTimeout; return;
      }
      if (!['cw', 'ccw'].includes(body.direction) || !client) throw new ControlError('Invalid hold', 400);
      if (this.manual) throw new ControlError('A manual rotation is already active.');
      if (this.cancelled.size >= 256) throw new ControlError('Too many recent holds. Wait a minute.', 429);
      this.send(body.direction === 'cw' ? CMD.CW : CMD.CCW, [index]);
      this.manual = {index, client, gesture: body.gesture, direction: body.direction,
        bandContext: this.state.bandContext, started: this.now(), expires: this.now() + this.manualTimeout}; return;
    }
    if (this.manual) throw new ControlError('Release manual rotation before changing the station.');
    if (action === 'reboot') {
      if (body.context !== this.context || body.confirmAddress !== this.state.address)
        throw new ControlError('Confirm the current box before rebooting.');
      if (this.native?.writing) throw new ControlError('Wait for the setting to finish before rebooting.');
      if (!this.demo) this.send(CMD.REBOOT);
      this.disconnect(this.demo ? 'Demo box restarted. Tap Connect to box to continue.' :
        'Reboot requested. Reconnect once the box has restarted.', 1000);
    } else if (action === 'tx' || action === 'rxSplit') {
      if (!integer(index, 0, 3)) throw new ControlError('Invalid antenna', 400);
      if (!this.state.band || !(this.state.antennaInfo[index]?.flags & 1)) throw new ControlError('Antenna is not available on this band.');
      if (action === 'rxSplit' && !this.state.txrxAllowed) throw new ControlError('TX/RX mode is disabled in this box.');
      this.send(CMD.BUTTON, [index + (action === 'tx' ? 13 : 17)]);
    } else if (action === 'rx') {
      if (!integer(index, 1, 12) || !Object.hasOwn(this.state.rxNames, index)) throw new ControlError('Unknown receive antenna', 400);
      this.send(CMD.BUTTON, [index]);
    } else if (action === 'band') {
      if (!integer(body.band, 0, 11)) throw new ControlError('Invalid band', 400);
      this.send(CMD.BAND, [body.band]);
    } else if (action === 'auto') this.send(CMD.MODE, [1]);
    else if (action === 'button' && Object.hasOwn(BUTTONS, body.name)) {
      if (body.name === 'txrx' && !this.state.txrxAllowed) throw new ControlError('TX/RX mode is disabled in this box.');
      if (body.name.startsWith('amp')) {
        const info = this.state.information, bit = {ampPower: 1, ampStandby: 2, ampReset: 8}[body.name];
        if (!info?.ampEnabled || !(info.ampFunctions & bit) || (body.name !== 'ampPower' && !(this.state.amp.flags & 1)))
          throw new ControlError('Amplifier control is unavailable.');
      }
      if (body.name.startsWith('segment') && !this.state.band) throw new ControlError('Select an operating band first.');
      this.send(CMD.BUTTON, [BUTTONS[body.name]]);
    } else if (action === 'keypad' && integer(index, 0, 20)) this.send(CMD.KEYPAD, [index]);
    else throw new ControlError('Unsupported command', 400);
  }
  tick() {
    const now = this.now();
    const fresh = this.fresh();
    if (this.wasFresh && !fresh) this.expireStatus();
    if (!this.wasFresh && fresh && !this.demo) this.native?.loadMissingMetadata();
    this.wasFresh = fresh;
    for (const [key, time] of this.cancelled) if (now - time > 60000) this.cancelled.delete(key);
    if (this.manual && (now > this.manual.expires || now - this.manual.started >= this.maxHold || !this.snapshot().fresh)) this.stopManual();
    if (this.state.connected && now - this.lastUser > this.idleAfter) this.disconnect('Disconnected after 10 minutes without a control action.');
    if (!this.demo || !this.state.connected) {
      this.native?.tick();
      this.syncMeter(); void this.meter.poll(); return;
    }
    this.state.statusAt = this.state.panelAt = this.state.detailsAt = this.state.peersAt = now;
    for (const [index, r] of Object.entries(this.state.rotators)) {
      const target = this.targets.get(Number(index));
      if (this.manual?.index === Number(index)) {
        r.heading = (r.heading + (this.manual.direction === 'cw' ? 1 : 359)) % 360;
      } else if (target !== undefined) {
        const distance = (target - r.heading + 540) % 360 - 180;
        if (Math.abs(distance) <= 1) { r.heading = target; r.flags = 0; this.targets.delete(Number(index)); }
        else { r.heading = (r.heading + Math.sign(distance) + 360) % 360; r.flags = distance > 0 ? 8 : 16; }
      }
      r.receivedAt = now;
    }
    this.syncMeter(); void this.meter.poll();
  }
  simulate(cmd, data) {
    const s = this.state, v = data[0];
    if (cmd === CMD.BAND) {
      s.band = v; s.mode = 0; s.frequency = 0; s.bandContext = (s.bandContext + 1) & 65535; s.detailsContext = s.bandContext;
      s.session = randomUUID(); this.demoMetadata();
    }
    if (cmd === CMD.MODE) { s.mode = v; s.settings[ITEM.BAND_MODE] = {value: v, at: this.now()}; }
    if (cmd === CMD.BUTTON) {
      if (v >= 1 && v <= 12) { s.rx = v; s.leds |= 1 << 13; }
      if (v >= 13 && v <= 20) s.leds ^= 1 << (v - 12);
      if (v === 21) s.leds ^= 1 << 13;
      if (v === 22) s.leds ^= 1 << 12;
      if (v === 47) { s.rx = 0; s.leds &= ~(1 << 13); }
      if (v === 37) s.amp.flags ^= 1;
      if (v === 38) s.amp.flags ^= 2;
      if (v === 40) s.amp.state = 0;
      if (v === 66) s.segment = Math.max(1, s.segment - 1);
      if (v === 67) s.segment = Math.min(6, s.segment + 1);
    }
    const r = s.rotators[v];
    if (r && cmd === CMD.HEADING) this.targets.set(v, data.readUInt16BE(1));
    if (r && cmd === CMD.ARRAY) r.heading = data[1];
    if (r && (cmd === CMD.CW || cmd === CMD.CCW)) { this.targets.delete(v); r.flags = cmd === CMD.CW ? 8 : 16; }
    if (r && cmd === CMD.STOP) { r.flags = 0; this.targets.delete(v); }
    s.selectedAntennas = (s.leds >> 1 & 15) | (s.leds >> 5 & 15) << 4;
    s.rxEnabled = Boolean(s.leds & 1 << 13); s.split = Boolean(s.leds & 1 << 12);
    s.statusAt = s.panelAt = s.detailsAt = this.now();
  }
  demoMetadata() {
    const s = this.state, c = {...this.config, ...this.config.bands[BANDS[s.band]]};
    s.antennaInfo = c.antennas.map((name, i) => ({name, flags: 1, type: i === 2 ? 1 : i === 1 ? 2 : 0,
      count: i === 2 ? 4 : i === 1 ? 3 : 0, options: i === 2 ? ['NE', 'SE', 'SW', 'NW'] : i === 1 ? ['Upper', 'Lower', 'Both'] : []}));
    if (!s.band) s.antennaInfo = [null, null, null, null];
    s.settings = Object.fromEntries(Object.keys(SETTING_LIMITS).map(id => [id, {value: 0, at: this.now()}]));
    for (const [id, value] of [[0, s.mode], [1, 1], [2, 1], [3, 80], [12, 100]]) s.settings[id].value = value;
    if (!s.band) { delete s.settings[ITEM.BAND_POWER]; delete s.settings[ITEM.ANT_DISABLED]; }
  }
  edit(body) {
    if (this.manual) throw new ControlError('Release manual rotation before changing the station.');
    let {item, index = 0, expected, value} = body;
    if (body.action === 'sub') item = ITEM.SUB_POSITION;
    if (!integer(expected, 0, 65535) || !integer(value, 0, 65535)) throw new ControlError('Invalid setting value', 400);
    if (item === ITEM.SUB_POSITION) {
      const a = this.state.antennaInfo[index];
      if (!integer(index, 0, 3) || !this.state.band || !a || !a.count || value >= a.count || a.options[value] === null)
        throw new ControlError('Submenu choice is not available.', 400);
    } else {
      if (!integer(item, 0, 255) || !Object.hasOwn(SETTING_LIMITS, item) || index !== 0 || value > SETTING_LIMITS[item])
        throw new ControlError('Invalid setting', 400);
      if ([ITEM.BAND_POWER, ITEM.ANT_DISABLED].includes(item) && !this.state.band) throw new ControlError('Select an operating band first.');
      if (item !== ITEM.CLEAR_ERRORS && !this.state.settings[item]) throw new ControlError('Read the current setting before applying.');
    }
    if (this.state.ptt === 2 && ![ITEM.BACKLIGHT, ITEM.METER].includes(item)) throw new ControlError('The radio is transmitting. Wait for receive.');
    this.lastUser = this.now();
    if (!this.demo) return this.native.write(item, expected, value, index);
    const current = item === ITEM.SUB_POSITION ? this.state.subPositions[index] : this.state.settings[item].value;
    if (current !== expected) throw new ControlError('Changed on the box or another controller; reload settings');
    if (item === ITEM.SUB_POSITION) {
      this.state.subPositions[index] = value;
      if (this.state.rotators[index]?.kind === 2) this.state.rotators[index].heading = value;
    } else {
      this.state.settings[item] = {value, at: this.now()};
      if (item === ITEM.BAND_MODE) this.state.mode = value;
      if (item === ITEM.METER) this.state.pickup = value || 5;
      if (item === ITEM.CLEAR_ERRORS) this.state.errorBits = 0;
    }
  }
  close() { clearInterval(this.timer); this.disconnect(); this.meter.close(); }
}
