// SPDX-License-Identifier: GPL-3.0-or-later
// Same passive analyzer contract and sample rules as c/common/analyzerpower.cpp.
export const PICKUP_SCALES = [150, 1000, 1500, 2000, 3000, 5000, 10000, 15000];
const uint = (n, max = Number.MAX_SAFE_INTEGER) => Number.isSafeInteger(n) && n >= 0 && n <= max;
export function meterConfig(input = {}, partial = false) {
  if (!input || typeof input !== 'object' || Array.isArray(input)) throw new Error('Invalid powerMeter configuration');
  const c = partial ? {...input} : {url: '', pickup: 'box', scale: 0, holdMs: 500, averageSamples: 1, ...input};
  if (c.url !== undefined) {
    if (typeof c.url !== 'string' || c.url.length > 512) throw new Error('Invalid power meter analyzer URL');
    if (c.url) {
      let u; try { u = new URL(c.url); } catch { throw new Error('Invalid power meter analyzer URL'); }
      if (!['http:', 'https:'].includes(u.protocol) || u.username || u.password || u.search || u.hash || u.pathname !== '/')
        throw new Error('Use an HTTP/HTTPS analyzer base URL without credentials, path or query');
      c.url = u.origin;
    }
  }
  for (const [key, min, max] of [['pickup', 0, 254], ['scale', 0, 65535], ['holdMs', 0, 10000], ['averageSamples', 1, 16]])
    if (c[key] !== undefined && !(key === 'pickup' && c[key] === 'box') && (!uint(c[key], max) || c[key] < min))
      throw new Error(`Invalid powerMeter.${key}`);
  return c;
}

export class PowerReading {
  constructor({holdMs = 500, averageSamples = 1} = {}) {
    this.holdMs = holdMs; this.averageSamples = averageSamples; this.clear();
  }
  clear() { this.received = null; this.peakUntil = 0; this.peak = 0; this.history = []; }
  fresh(now) { return this.received !== null && now >= this.received && now - this.received < 2000; }
  sample(forward, reflected, swr, scale, pickup, stamp, now) {
    if (![forward, reflected, swr].every(n => uint(n, 65535)) || !uint(scale, 65535) || !scale ||
      !uint(pickup, 254) || !pickup || !Number.isFinite(stamp) || stamp > now || now - stamp >= 2000) return false;
    if (this.scale !== scale || this.pickup !== pickup || !this.fresh(now)) this.clear();
    if (this.received !== null && stamp < this.received) return false;
    if (this.received === null || forward >= this.peak || stamp >= this.peakUntil) {
      this.peak = forward; this.peakUntil = stamp + this.holdMs;
    }
    Object.assign(this, {forward, reflected, swr, scale, pickup, received: stamp});
    this.history.push(forward); while (this.history.length > this.averageSamples) this.history.shift();
    return true;
  }
  snapshot(now) {
    const fresh = this.fresh(now);
    const age = this.received === null ? null : Math.max(0, now - this.received);
    // As on the Status Panel, allow one missed two-second idle report. Only
    // measured zeros get this display grace period, never the peak or bars.
    const idle = age !== null && now >= this.received && age < 5000 && this.forward === 0
      ? {forward: 0, reflected: this.reflected === 0 ? 0 : null} : null;
    return {fresh, age, idle,
      forward: fresh ? this.forward : null, reflected: fresh ? this.reflected : null,
      average: fresh ? this.history.reduce((a, b) => a + b, 0) / this.history.length : null,
      peak: fresh ? (now < this.peakUntil ? this.peak : this.forward) : null,
      peakRemaining: fresh ? Math.max(0, this.peakUntil - now) : 0,
      swr: fresh && this.forward > 0 && this.swr >= 100 ? this.swr / 100 : null,
      scale: this.scale || 0};
  }
}

async function readJson(response) {
  if (response.status !== 200 || !response.body) {
    await response.body?.cancel().catch(() => {});
    throw new Error('Analyzer HTTP error');
  }
  const reader = response.body.getReader(), chunks = []; let size = 0;
  try {
    for (;;) {
      const {done, value} = await reader.read(); if (done) break;
      size += value.byteLength;
      if (size > 262144) throw new Error('Analyzer response is too large');
      chunks.push(Buffer.from(value));
    }
  } finally { await reader.cancel().catch(() => {}); }
  const object = JSON.parse(Buffer.concat(chunks).toString('utf8'));
  if (!object || typeof object !== 'object' || Array.isArray(object)) throw new Error('Invalid analyzer response');
  return object;
}

export class AnalyzerMeter {
  constructor({now = Date.now, fetcher = fetch} = {}) {
    this.now = now; this.fetcher = fetcher; this.generation = 0; this.key = '';
    this.reading = new PowerReading(); this.active = false; this.status = 'Power meter not configured';
    this.inflight = null;
  }
  configure(key, config, active, reason = 'Connect to the box to read power', demo = false) {
    const signature = JSON.stringify([key, config, active, demo]);
    if (signature === this.key) { if (!active) this.status = reason; return; }
    this.key = signature; ++this.generation; this.inflight?.abort();
    this.config = config; this.active = active; this.demo = demo;
    this.reading = new PowerReading(config); this.resetCapture();
    this.nextRequest = 0; this.backoff = 1000;
    this.status = active ? (demo ? 'Simulated pickup' : 'Waiting for analyzer') : reason;
  }
  resetCapture() {
    this.apiReady = false; this.cursor = 0; this.nextStation = 0;
    this.source = ''; this.lastStamp = null; this.reading.clear();
  }
  station(object) {
    const now = this.now(); this.nextStation = now + 1000;
    if (object.mode !== 'live' || object.state !== 'live' || !uint(object.total) ||
      typeof object.source !== 'string' || !Number.isFinite(object.as_of) || object.as_of < 0) {
      this.resetCapture(); this.nextRequest = now + 1000;
      this.status = 'Analyzer is not capturing live traffic'; return;
    }
    if (!this.apiReady || object.total < this.cursor || object.source !== this.source) {
      this.cursor = object.total; this.lastStamp = null; this.reading.clear();
    }
    this.apiReady = true; this.source = object.source; this.serverTime = object.as_of; this.anchor = now;
    this.status = this.reading.fresh(now) ? 'Live pickup samples' : 'Waiting for pickup samples';
  }
  records(object) {
    if (!Array.isArray(object.records) || object.records.length > 256 || !uint(object.cursor) ||
      object.cursor < this.cursor || !uint(object.missed) || object.missed > 0) {
      this.resetCapture(); this.status = 'Analyzer capture gap'; return;
    }
    const now = this.now(), serverNow = this.serverTime + (now - this.anchor) / 1000;
    let previous = this.cursor;
    for (const record of object.records) {
      if (!record || !uint(record.id) || record.id <= previous || record.id > object.cursor) continue;
      previous = record.id;
      const p = record.payload;
      if (record.source !== this.config.pickup || record.command !== 112 || record.status !== 'valid' ||
        !Array.isArray(p) || p.length !== 7 || !p.every(b => uint(b, 255)) || !Number.isFinite(record.timestamp)) continue;
      const age = (serverNow - record.timestamp) * 1000;
      const scale = this.config.scale || PICKUP_SCALES[p[0]];
      if (!scale || age < -500 || age >= 2000 || (this.lastStamp !== null && record.timestamp < this.lastStamp)) continue;
      if (this.reading.sample((p[1] << 8) | p[2], (p[3] << 8) | p[4], (p[5] << 8) | p[6],
        scale, record.source, now - Math.max(0, age), now)) this.lastStamp = record.timestamp;
    }
    this.cursor = object.cursor;
    this.status = this.reading.fresh(now) ? 'Live pickup samples' : 'Waiting for fresh pickup data';
  }
  async poll() {
    const now = this.now();
    if (!this.active || this.inflight || now < this.nextRequest) return;
    if (this.demo) {
      const forward = Math.round(650 + 200 * Math.sin(now / 310) + 100 * Math.sin(now / 170));
      this.reading.sample(forward, Math.round(forward * .015), 128, this.config.scale || 2000,
        this.config.pickup, now, now); return;
    }
    const generation = this.generation, station = !this.apiReady || now >= this.nextStation;
    const url = new URL(station ? '/api/station' : '/api/records', this.config.url);
    if (!station) url.search = new URLSearchParams({after: this.cursor, source: this.config.pickup,
      command: 112, status: 'valid', limit: 256}).toString();
    const abort = new AbortController(); this.inflight = abort;
    const timer = setTimeout(() => abort.abort(), 2000); timer.unref?.();
    try {
      const response = await this.fetcher(url, {signal: abort.signal, redirect: 'error', headers: {Accept: 'application/json'}});
      const object = await readJson(response);
      if (generation !== this.generation) return;
      this.nextRequest = this.now() + 100; this.backoff = 1000;
      if (station) this.station(object); else this.records(object);
    } catch {
      if (generation !== this.generation) return;
      this.resetCapture(); this.status = 'Bus analyzer unavailable';
      this.nextRequest = this.now() + this.backoff; this.backoff = Math.min(this.backoff * 2, 10000);
    } finally { clearTimeout(timer); if (this.inflight === abort) this.inflight = null; }
  }
  snapshot() {
    const reading = this.reading.snapshot(this.now());
    return {...reading, scale: reading.scale || this.config?.scale || 2000,
      pickup: this.config?.pickup || 0, configured: Boolean(this.config?.url) || this.demo,
      source: this.demo ? 'Demo pickup' : this.config?.url || '',
      holdMs: this.config?.holdMs ?? 500, averageSamples: this.config?.averageSamples ?? 1,
      status: this.active && !reading.fresh && this.status === 'Live pickup samples' ? 'Waiting for fresh pickup data' : this.status};
  }
  close() { ++this.generation; this.active = false; this.inflight?.abort(); this.reading.clear(); }
}
