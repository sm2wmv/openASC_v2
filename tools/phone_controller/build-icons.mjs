// SPDX-License-Identifier: GPL-3.0-or-later
// Rasterize the simple antenna mark for home-screen icons. No build dependencies.
import {deflateSync} from 'node:zlib';
import {writeFile} from 'node:fs/promises';
function crc32(bytes) {
  let c = 0xffffffff;
  for (const byte of bytes) {
    c ^= byte;
    for (let bit = 0; bit < 8; bit++) c = (c >>> 1) ^ ((c & 1) ? 0xedb88320 : 0);
  }
  return (c ^ 0xffffffff) >>> 0;
}
function chunk(name, data) {
  const body = Buffer.concat([Buffer.from(name), data]);
  const header = Buffer.alloc(4), end = Buffer.alloc(4);
  header.writeUInt32BE(data.length); end.writeUInt32BE(crc32(body));
  return Buffer.concat([header, body, end]);
}
const segments = [[32,17,32,48],[22,48,42,48],[25,39,39,39],[28,30,36,30],
  [15,17,13,22],[13,22,13,29],[13,29,15,34],[49,17,51,22],[51,22,51,29],[51,29,49,34],
  [22,20,20,24],[20,24,20,27],[20,27,22,31],[42,20,44,24],[44,24,44,27],[44,27,42,31]];
function ink(x, y) {
  return segments.some(([a,b,c,d]) => {
    const t = Math.max(0, Math.min(1, ((x-a)*(c-a)+(y-b)*(d-b))/((c-a)**2+(d-b)**2)));
    return Math.hypot(x-a-t*(c-a), y-b-t*(d-b)) <= 1.5;
  });
}
for (const size of [192, 512]) {
  const pixels = Buffer.alloc((size * 4 + 1) * size);
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    let coverage = 0;
    for (const dy of [.25, .75]) for (const dx of [.25, .75]) coverage += ink((x+dx)*64/size, (y+dy)*64/size) ? .25 : 0;
    const offset = y * (size * 4 + 1) + 1 + x * 4;
    for (let i = 0; i < 3; i++) pixels[offset+i] = Math.round([32,58,50][i]*(1-coverage)+[112,225,186][i]*coverage);
    pixels[offset+3] = 255;
  }
  const header = Buffer.alloc(13); header.writeUInt32BE(size); header.writeUInt32BE(size,4); header[8]=8; header[9]=6;
  await writeFile(new URL(`./public/icon-${size}.png`, import.meta.url), Buffer.concat([
    Buffer.from([137,80,78,71,13,10,26,10]), chunk('IHDR',header), chunk('IDAT',deflateSync(pixels)), chunk('IEND',Buffer.alloc(0))]));
}
