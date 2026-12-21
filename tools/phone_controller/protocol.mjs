// SPDX-License-Identifier: GPL-3.0-or-later
// Shared wire contract: uC/{controller_protocol,panel_protocol,remote_commands}.h.
export const CMD = Object.freeze({BUTTON: 0xb1, RX_NAME: 0xb2, KEYPAD: 0xb3,
  STATUS: 0xb4, BAND: 0xb5, REBOOT: 0xb6, CONNECTED: 0xb9, HEADING: 0xba, STOP: 0xbb,
  CW: 0xbc, CCW: 0xbd, ARRAY: 0xbe, PEERS: 0xbf, MODE: 0xc0,
  PANEL: 0xc2, HELLO: 0xd0, DETAILS: 0xd1, READ: 0xd2, REPLY: 0xd3, WRITE: 0xd4, ACTION: 0xd5});
export const VERSION = 1;
export const ITEM = Object.freeze({BAND_MODE: 0, RADIO_PTT: 1, AMP_PTT: 2, BACKLIGHT: 3,
  METER: 6, ANT_DISABLED: 7, RADIO_POWER: 11, BAND_POWER: 12, RX_PREAMP: 13,
  INFO: 16, NETWORK: 17, ANTENNA: 18, SUB_NAME: 19, SUB_POSITION: 20, SEGMENT: 21, CLEAR_ERRORS: 22});
export const RESULT = ['Applied', 'Invalid value', 'Band changed; reload settings',
  'Release PTT before applying', 'Box or physical editor is busy',
  'Changed on the box or another controller; reload settings', 'Not supported by this configuration'];
export const BANDS = ['None', '160m', '80m', '40m', '30m', '20m', '17m',
  '15m', '12m', '10m', '60m', '6m'];
export const BUTTONS = Object.freeze({rxMode: 21, txrx: 22, rxNone: 47,
  ampPower: 37, ampStandby: 38, ampReset: 40, segmentPrevious: 66, segmentNext: 67});
export const textValue = data => data.toString('latin1').replace(/[\x00-\x1f\x7f]/g, '').trim();

export function encode(command, data = []) {
  const payload = Buffer.from(data);
  if (!Number.isInteger(command) || command < 0 || command > 255 || payload.length > 44)
    throw new Error('Invalid command frame');
  return Buffer.concat([Buffer.from([0xfe, 0xfe, command, payload.length]), payload, Buffer.from([0xfd])]);
}
export function actionPayload(session, context, command, data = []) {
  if (!/^[a-f0-9]{8}$/.test(session) || !Number.isInteger(context) || context < 0 || context > 65535)
    throw new Error('Native control needs a session and band context');
  return Buffer.concat([Buffer.from([VERSION]), Buffer.from(session, 'hex'),
    Buffer.from([context >> 8, context & 255, command]), Buffer.from(data)]);
}

// Box replies have a 16-bit length; outbound commands have an 8-bit length.
// Native frames are bounded to 44 payload bytes; there is no LCD decoder.
export class Decoder {
  buffer = Buffer.alloc(0);
  push(chunk) {
    if (this.buffer.length + chunk.length > 8192) throw new Error('Receive buffer limit exceeded');
    this.buffer = Buffer.concat([this.buffer, chunk]);
    const frames = [];
    for (;;) {
      const start = this.buffer.indexOf(Buffer.from([0xfe, 0xfe]));
      if (start < 0) {
        this.buffer = this.buffer.at(-1) === 0xfe ? Buffer.from([0xfe]) : Buffer.alloc(0); break;
      }
      this.buffer = this.buffer.subarray(start);
      if (this.buffer.length < 5) break;
      const length = this.buffer.readUInt16BE(3);
      if (length > 44) { this.buffer = this.buffer.subarray(1); continue; }
      if (this.buffer.length < length + 6) break;
      if (this.buffer[length + 5] !== 0xfd) { this.buffer = this.buffer.subarray(1); continue; }
      frames.push({command: this.buffer[2], data: Buffer.from(this.buffer.subarray(5, length + 5))});
      this.buffer = this.buffer.subarray(length + 6);
    }
    return frames;
  }
}
export function emptyState() {
  return {connected: false, connecting: false, error: '', session: '', wireSession: '',
    connectedAt: 0, panelAt: 0, detailsAt: 0, statusAt: 0, bandContext: null, detailsContext: null,
    band: 0, mode: 0, ptt: null, pttFlags: 0, busy: false, leds: 0, rx: 0,
    selectedAntennas: 0, rxEnabled: false, split: false, txrxAllowed: false,
    address: 0, segment: 0, pickup: 0, frequency: 0, errorBits: 0,
    amp: {}, subPositions: [0, 0, 0, 0], rxNames: {}, rotators: {}, peers: [], peersAt: null,
    antennaInfo: [null, null, null, null], settings: {}, information: null, network: null};
}
export function freshState(state, now = Date.now(), limit = 3000) {
  return state.connected && state.panelAt > 0 && state.detailsAt > 0 &&
    state.bandContext === state.detailsContext && now - state.panelAt < limit && now - state.detailsAt < limit;
}
export function applyFrame(state, {command, data}, now = Date.now()) {
  if (command === CMD.PANEL || command === CMD.DETAILS) {
    if (!state.wireSession || data.length < 5 || data[0] !== VERSION ||
        data.subarray(1, 5).toString('hex') !== state.wireSession) return false;
    if (command === CMD.PANEL) {
      if (data.length !== 44 || data[5] >= BANDS.length || data[9] > 1 || data[11] > 12) return false;
      const rotators = {};
      for (let i = 0; i < 4; i++) {
        const offset = 16 + i * 7, kind = data[offset], age = data[offset + 6];
        if (kind > 2) return false;
        if (kind) rotators[i] = {kind, address: data[offset + 1], subaddress: data[offset + 2],
          heading: data.readUInt16BE(offset + 3), flags: data[offset + 5],
          receivedAt: now, sampleAge: age === 255 ? null : age * 100};
      }
      Object.assign(state, {band: data[5], address: data[6], selectedAntennas: data[7],
        pttFlags: data[8], ptt: data[8] ? 2 : data[10] & 8 ? 1 : 0, mode: data[9],
        rxEnabled: Boolean(data[10] & 1), split: Boolean(data[10] & 2),
        txrxAllowed: Boolean(data[10] & 4), busy: Boolean(data[10] & 16), rx: data[11],
        bandContext: data.readUInt16BE(12), segment: data[14], pickup: data[15], rotators, panelAt: now});
    } else {
      if (data.length !== 32 || data[23] > 2) return false;
      Object.assign(state, {detailsContext: data.readUInt16BE(5), frequency: data.readUInt32BE(7),
        amp: {flags: data[11], state: data[12], band: data[13], segment: data[14], antennas: data[15], known: Boolean(data[16])},
        errorBits: data.readUInt16BE(17), blockingBand: data[19], blockingAddress: data[20],
        leds: data.readUInt16BE(21), subPositions: [...data.subarray(24, 28)],
        busFailure: {reason: data[28], address: data[29], command: data[30], attempts: data[31]}, detailsAt: now});
    }
    state.statusAt = state.bandContext === state.detailsContext ? Math.min(state.panelAt, state.detailsAt) : 0;
  } else if (command === CMD.RX_NAME) {
    if (data.length < 1 || data.length > 14 || data[0] >= 12) return false;
    state.rxNames[data[0] + 1] = textValue(data.subarray(1));
  } else if (command === CMD.PEERS) {
    if (data.length !== 12 && data.length !== 24) return false;
    // Each BF report replaces the entire list, including any vacated slots.
    const peers = [];
    for (let i = 0; i < 6; i++) {
      const address = data[i], band = data[i + 6];
      if (!address || address === 255 || band >= BANDS.length || peers.some(p => p.address === address)) continue;
      peers.push({address, band, antennas: data.length === 24 ? data[i + 12] : 0,
        rx: data.length === 24 ? data[i + 18] & 127 : 0,
        transmitting: data.length === 24 && Boolean(data[i + 18] & 128)});
    }
    state.peers = peers;
    state.peersAt = now;
  } else return false; // Legacy status, headings and display never authorize native control.
  return true;
}
