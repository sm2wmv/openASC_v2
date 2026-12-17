// SPDX-License-Identifier: GPL-3.0-or-later
import net from 'node:net';
import {once} from 'node:events';
import assert from 'node:assert/strict';
import {CMD, ITEM, VERSION} from '../protocol.mjs';
export const waitFor = async predicate => {
  for (let i = 0; i < 400; i++) { if (predicate()) return; await new Promise(resolve => setTimeout(resolve, 5)); }
  assert.fail('Timed out waiting for fixture');
};
export const reply = (cmd, input) => {
  const data = Buffer.from(input);
  return Buffer.concat([Buffer.from([254, 254, cmd, data.length >> 8, data.length & 255]), data, Buffer.from([253])]);
};
export function panel(session, {context = 17, band = 5, ptt = 0, pickup = 5, busy = false, age = 0} = {}) {
  const data = Buffer.alloc(44);
  data[0] = VERSION; Buffer.from(session, 'hex').copy(data, 1);
  data[5] = band; data[6] = 4; data[7] = 1; data[8] = ptt; data[9] = 1;
  data[10] = 5 | (busy ? 16 : 0); data[11] = 1; data.writeUInt16BE(context, 12); data[14] = 2; data[15] = pickup;
  data[16] = 1; data[17] = 22; data.writeUInt16BE(270, 19); data[22] = age;
  data[30] = 2; data[36] = 0;
  return data;
}
export function details(session, {context = 17} = {}) {
  const data = Buffer.alloc(32); data[0] = VERSION; Buffer.from(session, 'hex').copy(data, 1);
  data.writeUInt16BE(context, 5); data.writeUInt32BE(14200000, 7);
  data[11] = 1; data[13] = 5; data[15] = 1; data[16] = 1; data.writeUInt16BE(8194, 21);
  return data;
}
export function nativeState(state, options = {}) {
  return Buffer.concat([reply(CMD.PANEL, panel(state.wireSession, options)), reply(CMD.DETAILS, details(state.wireSession, options))]);
}
export async function fakeBox({legacy = false, respond = true} = {}) {
  const box = {frames: [], sockets: [], session: '', context: 17,
    values: {0: 1, 1: 1, 2: 1, 3: 80, 6: 0, 7: 0, 11: 0, 12: 100, 13: 0, 20: 0, 22: 0}};
  box.server = net.createServer(socket => {
    box.sockets.push(socket); let buffer = Buffer.alloc(0);
    box.sendStatus = (options = {}) => socket.write(Buffer.concat([
      reply(CMD.PANEL, panel(box.session, {context: box.context, ...options})),
      reply(CMD.DETAILS, details(box.session, {context: box.context, ...options}))]));
    socket.on('data', chunk => {
      buffer = Buffer.concat([buffer, chunk]);
      while (buffer.length >= 5 && buffer.length >= buffer[3] + 5) {
        const command = buffer[2], data = Buffer.from(buffer.subarray(4, buffer[3] + 4));
        box.frames.push({command, data}); buffer = buffer.subarray(buffer[3] + 5);
        if (command === CMD.HELLO) {
          box.session = data.subarray(1).toString('hex');
          if (legacy) socket.write(reply(CMD.STATUS, [0, 0, 2, 5, 1, 1, 1]));
          else {
            const p = reply(CMD.PANEL, panel(box.session)); socket.write(p.subarray(0, 3));
            socket.write(Buffer.concat([p.subarray(3), reply(CMD.DETAILS, details(box.session)), reply(CMD.RX_NAME, [0, 69, 85])]));
          }
        } else if (respond && [CMD.READ, CMD.WRITE].includes(command)) {
          if (command === CMD.WRITE && box.holdWrites) continue;
          const item = data[9], index = data[10]; let result = 0, value;
          if (item === ITEM.INFO) value = Buffer.concat([Buffer.from([4, 6, 3, 1, 11, 6, 1]), Buffer.from('2.2.0-dev')]);
          else if (item === ITEM.ANTENNA) value = Buffer.concat([Buffer.from([1, index === 2 ? 1 : 0, index === 2 ? 4 : 0, 0, 90]), Buffer.from('Box ant ' + index)]);
          else if (item === ITEM.SUB_NAME) value = Buffer.from(['NE', 'SE', 'SW', 'NW'][data[11]]);
          else if (item === ITEM.NETWORK) value = Buffer.from([192,168,1,50,192,168,1,1,255,255,255,0,251,79,251,80]);
          else {
            if (command === CMD.WRITE) {
              if (data.readUInt16BE(12) !== box.values[item]) result = 5;
              else box.values[item] = data.readUInt16BE(14);
            }
            value = Buffer.alloc(2); value.writeUInt16BE(box.values[item] || 0);
          }
          socket.write(reply(CMD.REPLY, Buffer.concat([data.subarray(0, 12), Buffer.from([result]), value])));
        }
      }
    });
  });
  box.server.listen(0, '127.0.0.1'); await once(box.server, 'listening');
  box.address = {host: '127.0.0.1', port: box.server.address().port};
  box.close = () => { box.sockets.forEach(s => s.destroy()); box.server.close(); };
  return box;
}
