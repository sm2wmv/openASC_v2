// SPDX-License-Identifier: GPL-3.0-or-later
import {CMD, ITEM, VERSION, RESULT, applyFrame, freshState, textValue} from './protocol.mjs';
export class ControlError extends Error {
  constructor(message, status = 409) { super(message); this.status = status; }
}
export const SETTING_LIMITS = Object.freeze({0: 1, 1: 1, 2: 1, 3: 100, 6: 254, 7: 15, 11: 1, 12: 200, 13: 3, 22: 0});
export const SETTING_PAGES = Object.freeze({radio: [0, 1, 11, 12, 13], antennas: [7],
  amplifier: [2, 16], display: [3, 6], network: [17], information: [16]});

// One request at a time, bounded queue, read retries only. This class never
// queues actions, reconnects, or silently retries an unacknowledged mutation.
export class NativeClient {
  constructor(state, send, now = Date.now) {
    this.state = state; this.send = send; this.now = now;
    this.queue = []; this.pending = null; this.requestId = 0; this.nextSend = 0;
  }
  cancel(message = 'Band or connection changed; reload settings') {
    this.pending?.reject?.(new ControlError(message));
    for (const r of this.queue) r.reject?.(new ControlError(message));
    this.pending = null; this.queue = [];
  }
  read(item, index = 0, option = 0) {
    const same = r => r && !r.write && r.item === item && r.index === index && r.option === option;
    if (same(this.pending) || this.queue.some(same) || this.queue.length >= 64) return;
    this.queue.push({item, index, option, attempts: 0});
  }
  loadMissingMetadata() {
    const s = this.state;
    if (!s.information) this.read(ITEM.INFO);
    if (s.band) s.antennaInfo.forEach((a, index) => {
      if (!a) this.read(ITEM.ANTENNA, index);
      else a.options.forEach((name, option) => { if (name === null) this.read(ITEM.SUB_NAME, index, option); });
    });
  }
  get writing() { return this.pending?.write || this.queue.some(r => r.write); }
  write(item, expected, value, index = 0) {
    if (this.writing) throw new ControlError('Another setting is being applied. Try again shortly.');
    if (this.queue.length >= 64) throw new ControlError('Box request queue is full. Try again shortly.', 429);
    return new Promise((resolve, reject) => {
      const r = {item, index, option: 0, expected, value, write: true, resolve, reject, queuedAt: this.now()};
      const firstRead = this.queue.findIndex(q => !q.write);
      this.queue.splice(firstRead < 0 ? this.queue.length : firstRead, 0, r);
      this.tick();
    });
  }
  receive(frame) {
    const s = this.state, {command, data} = frame, oldContext = s.bandContext, oldBand = s.band;
    if (command !== CMD.REPLY) {
      if (!applyFrame(s, frame, this.now())) return false;
      if (command === CMD.PANEL && (oldContext !== s.bandContext || oldBand !== s.band)) {
        this.cancel(); s.antennaInfo = [null, null, null, null]; s.settings = {}; s.information = null; s.network = null;
        this.loadMissingMetadata();
      }
      return true;
    }
    const r = this.pending;
    if (!r || data.length < 13 || data.length > 44 || data[0] !== VERSION ||
        data.subarray(1, 5).toString('hex') !== s.wireSession ||
        data.readUInt16BE(5) !== r.id || data.readUInt16BE(7) !== r.context ||
        r.context !== s.bandContext || data[9] !== r.item || data[10] !== r.index ||
        data[11] !== r.option || data[12] >= RESULT.length) return false;
    const value = data.subarray(13), result = data[12];
    if (result === 0 && !this.store(r, value)) return false;
    this.pending = null; this.nextSend = this.now() + 40;
    if (r.write) {
      if (result === 0) r.resolve();
      else {
        delete s.settings[r.item];
        this.read(r.item, r.index);
        r.reject(new ControlError(RESULT[result]));
      }
    } else if (result === 4 && ++r.attempts < 3) {
      this.queue.push(r); this.nextSend = this.now() + 500;
    }
    return true;
  }
  store(r, data) {
    const s = this.state;
    if (r.item === ITEM.ANTENNA) {
      if (data.length < 5 || data.length > 15 || data[1] > 2 || data[2] > 8) return false;
      s.antennaInfo[r.index] = {flags: data[0], type: data[1], count: data[2], direction: data.readUInt16BE(3),
        name: textValue(data.subarray(5)), options: Array(data[2]).fill(null)};
      for (let i = 0; i < data[2]; i++) this.read(ITEM.SUB_NAME, r.index, i);
    } else if (r.item === ITEM.SUB_NAME) {
      const antenna = s.antennaInfo[r.index];
      if (!antenna || r.option >= antenna.count || data.length > 20) return false;
      antenna.options[r.option] = textValue(data);
    } else if (r.item === ITEM.INFO) {
      if (data.length < 7 || data.length > 31) return false;
      s.information = {address: data[0], radioModel: data[1], catEnabled: Boolean(data[2] & 1),
        preampAvailable: Boolean(data[2] & 2), ampEnabled: Boolean(data[3]),
        ampFunctions: data[4], ampPresets: data[5], ethernetEnabled: Boolean(data[6]), firmware: textValue(data.subarray(7))};
    } else if (r.item === ITEM.NETWORK) {
      if (data.length !== 16) return false;
      s.network = {ip: [...data.subarray(0, 4)].join('.'), gateway: [...data.subarray(4, 8)].join('.'),
        subnet: [...data.subarray(8, 12)].join('.'), ports: [data.readUInt16BE(12), data.readUInt16BE(14)]};
    } else {
      if (data.length !== 2) return false;
      if (r.item !== ITEM.SUB_POSITION) s.settings[r.item] = {value: data.readUInt16BE(), at: this.now()};
      // Submenu highlights follow the next D1 snapshot, not an assumed action result.
    }
    return true;
  }
  tick() {
    const now = this.now(), s = this.state;
    if (!freshState(s, now)) {
      if (this.writing) this.cancel('Box status expired; reload settings');
      return;
    }
    this.queue = this.queue.filter(r => {
      if (r.write && (s.busy || now - r.queuedAt >= 1800)) {
        r.reject(new ControlError('Box was busy; the queued edit was cancelled. Reload settings.'));
        return false;
      }
      return true;
    });
    if (this.pending && now - this.pending.sentAt >= 1500) {
      const r = this.pending; this.pending = null;
      if (!r.write && ++r.attempts < 3) {
        const i = this.queue.findIndex(q => !q.write);
        this.queue.splice(i < 0 ? this.queue.length : i, 0, r);
      }
      else if (r.write) {
        delete s.settings[r.item]; this.read(r.item, r.index);
        r.reject(new ControlError('No confirmation received. Reload settings before trying again.', 504));
      }
    }
    if (this.pending || s.busy || !this.queue.length || now < this.nextSend) return;
    const r = this.queue.shift();
    // PTT may have started while an edit was waiting behind a passive read.
    if (r.write && s.pttFlags && ![ITEM.BACKLIGHT, ITEM.METER].includes(r.item)) {
      r.reject(new ControlError('Release PTT before applying')); return;
    }
    this.requestId = this.requestId % 65535 + 1;
    const data = Buffer.alloc(r.write ? 16 : 12);
    data[0] = VERSION; Buffer.from(s.wireSession, 'hex').copy(data, 1);
    data.writeUInt16BE(this.requestId, 5); data.writeUInt16BE(s.bandContext, 7);
    data[9] = r.item; data[10] = r.index; data[11] = r.option;
    if (r.write) { data.writeUInt16BE(r.expected, 12); data.writeUInt16BE(r.value, 14); }
    Object.assign(r, {id: this.requestId, context: s.bandContext, sentAt: now}); this.pending = r;
    try { this.send(r.write ? CMD.WRITE : CMD.READ, data); }
    catch (error) { this.cancel(error.message); }
  }
}
