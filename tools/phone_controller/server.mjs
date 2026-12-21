#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-or-later
import http from 'node:http';
import https from 'node:https';
import {readFile} from 'node:fs/promises';
import {randomBytes, timingSafeEqual} from 'node:crypto';
import {pathToFileURL} from 'node:url';
import {networkInterfaces} from 'node:os';
import {Bridge, ControlError} from './bridge.mjs';

const PUBLIC = new URL('./public/', import.meta.url);
const FILES = {'/': ['index.html', 'text/html; charset=utf-8'],
  '/app.js': ['app.js', 'text/javascript; charset=utf-8'],
  '/style.css': ['style.css', 'text/css; charset=utf-8'],
  '/manifest.webmanifest': ['manifest.webmanifest', 'application/manifest+json'],
  '/icon.svg': ['icon.svg', 'image/svg+xml'], '/icon-192.png': ['icon-192.png', 'image/png'],
  '/icon-512.png': ['icon-512.png', 'image/png']};

export function createApp({bridge, key, tls} = {}) {
  if (!bridge || (!bridge.demo && (!key || key.length < 16))) throw new Error('Live control needs an access key of at least 16 characters.');
  const expected = Buffer.from(key || '');
  let burst = 0, burstAt = 0;
  function authorized(req) {
    if (bridge.demo && !key) return true;
    const supplied = Buffer.from(String(req.headers['x-openasc-key'] || ''));
    return supplied.length === expected.length && timingSafeEqual(supplied, expected);
  }
  async function handler(req, res) {
    const security = {'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff',
      'Referrer-Policy': 'no-referrer', 'X-Frame-Options': 'DENY',
      'Content-Security-Policy': "default-src 'self'; connect-src 'self'; img-src 'self' data:; style-src 'self'; script-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'"};
    function reply(status, body, type = 'application/json; charset=utf-8') {
      if (res.destroyed || res.writableEnded) return;
      const payload = typeof body === 'string' || Buffer.isBuffer(body) ? body : JSON.stringify(body);
      res.writeHead(status, {...security, 'Content-Type': type, 'Content-Length': Buffer.byteLength(payload)});
      res.end(payload);
    }
    try {
      const url = new URL(req.url, 'http://localhost');
      if (req.method === 'GET' && url.pathname === '/api/info') return reply(200, {demo: bridge.demo, locked: Boolean(key)});
      if (url.pathname.startsWith('/api/')) {
        if (!authorized(req)) return reply(401, {error: 'Enter the access key shown on the bridge computer.'});
        if (req.method === 'GET' && url.pathname === '/api/state') return reply(200, bridge.snapshot());
        if (req.method !== 'POST' || url.pathname !== '/api/command') return reply(404, {error: 'Not found'});
        if (req.headers.origin) {
          const origin = new URL(req.headers.origin);
          if (origin.host !== req.headers.host || !['http:', 'https:'].includes(origin.protocol))
            return reply(403, {error: 'Use the controller page on this bridge.'});
        }
        if (req.headers['sec-fetch-site'] === 'cross-site') return reply(403, {error: 'Cross-site commands are not allowed.'});
        if ((req.headers['content-type'] || '').split(';')[0] !== 'application/json')
          return reply(415, {error: 'JSON is required.'});
        let size = 0; const chunks = [];
        for await (const chunk of req) {
          size += chunk.length;
          if (size > 2048) return reply(413, {error: 'Request is too large.'});
          chunks.push(chunk);
        }
        let command;
        try { command = JSON.parse(Buffer.concat(chunks).toString('utf8')); }
        catch { return reply(400, {error: 'Invalid JSON'}); }
        if (Date.now() - burstAt > 1000) { burstAt = Date.now(); burst = 0; }
        if (!['stop', 'release', 'disconnect'].includes(command?.action) && ++burst > 20)
          return reply(429, {error: 'Too many commands. Wait a moment.'});
        const client = String(req.headers['x-openasc-client'] || '');
        if (!/^[a-zA-Z0-9-]{8,80}$/.test(client)) return reply(400, {error: 'Invalid phone session'});
        await bridge.command(command, client);
        return reply(200, bridge.snapshot());
      }
      if (req.method !== 'GET' || !Object.hasOwn(FILES, url.pathname)) return reply(404, {error: 'Not found'});
      const [name, type] = FILES[url.pathname];
      reply(200, await readFile(new URL(name, PUBLIC)), type);
    } catch (error) {
      if (error instanceof ControlError) reply(error.status, {error: error.message});
      else reply(500, {error: 'The bridge could not complete this request.'});
    }
  }
  const server = tls ? https.createServer(tls, handler) : http.createServer(handler);
  server.requestTimeout = 5000; server.headersTimeout = 5000; server.timeout = 10000;
  return server;
}

export async function main(argv = process.argv.slice(2)) {
  const options = {};
  const flags = new Set(['demo', 'help']);
  const values = new Set(['config', 'profile', 'box', 'box-port', 'listen', 'port', 'tls-cert', 'tls-key']);
  for (let i = 0; i < argv.length; i++) {
    const name = argv[i].replace(/^--/, '');
    if (!argv[i].startsWith('--') || (!flags.has(name) && !values.has(name))) throw new Error(`Unknown option: ${argv[i]}`);
    if (flags.has(name)) options[name] = true;
    else {
      if (!argv[i + 1] || argv[i + 1].startsWith('--')) throw new Error(`Missing value for --${name}`);
      options[name] = argv[++i];
    }
  }
  if (options.help) {
    console.log(`openASC Phone Controller (Node.js 22 or newer)
  node server.mjs --demo
  node server.mjs --box openasc.local --box-port 64336 --listen 0.0.0.0
  node server.mjs --config station.json --listen 0.0.0.0

Options: --profile ID, --port 8088, --tls-cert certificate.pem --tls-key private-key.pem
Set OPENASC_PHONE_KEY to a persistent access key (at least 16 characters).
The live box is contacted only when you tap Connect. See README.md.`);
    return;
  }
  let config = options.config ? JSON.parse(await readFile(options.config, 'utf8')) : {};
  if (config.profiles && (options.box || options['box-port'])) throw new Error('Set box addresses inside profiles; use --profile ID to select one.');
  if (options.profile) config.defaultProfile = options.profile;
  config = {...config, box: {...config.box}};
  if (options.box) config.box.host = options.box;
  if (options['box-port']) config.box.port = Number(options['box-port']);
  const port = Number(options.port ?? 8088);
  if (!Number.isInteger(port) || port < 0 || port > 65535) throw new Error('Invalid HTTP port');
  if (Boolean(options['tls-cert']) !== Boolean(options['tls-key'])) throw new Error('Provide both --tls-cert and --tls-key');
  const tls = options['tls-cert'] ? {cert: await readFile(options['tls-cert']), key: await readFile(options['tls-key'])} : undefined;
  const demo = Boolean(options.demo);
  if (demo && !config.profiles) config = {profiles: [
    {...config, id: 'demo-a'}, {...config, id: 'demo-b', name: 'Demo station B',
      antennas: ['Tower Yagi', 'Loop', 'Dipole', 'Spare'], powerMeter: {pickup: 8, scale: 1500, averageSamples: 4}}
  ], defaultProfile: options.profile || 'demo-a'};
  const key = process.env.OPENASC_PHONE_KEY || (demo ? '' : randomBytes(18).toString('base64url'));
  const bridge = new Bridge({config, demo});
  if (demo) bridge.connect();
  const server = createApp({bridge, key, tls});
  const listen = options.listen || '127.0.0.1';
  await new Promise((resolve, reject) => { server.once('error', reject); server.listen(port, listen, resolve); });
  const scheme = tls ? 'https' : 'http';
  const actualPort = server.address().port;
  console.log(`openASC Phone Controller — ${demo ? 'DEMO (no hardware)' : 'ready; box disconnected'}`);
  console.log(`Local: ${scheme}://127.0.0.1:${actualPort}`);
  if (listen === '0.0.0.0') for (const list of Object.values(networkInterfaces()))
    for (const iface of list || []) if (!iface.internal && iface.family === 'IPv4') console.log(`Phone: ${scheme}://${iface.address}:${actualPort}`);
  if (key && !process.env.OPENASC_PHONE_KEY) console.log(`Access key: ${key}`);
  if (!demo) console.log(`Box: ${bridge.config.box.host || '(set --box HOST)'}:${bridge.config.box.port}`);
  let stopping = false;
  const stop = () => {
    if (stopping) return; stopping = true;
    bridge.close(); server.close(); server.closeIdleConnections();
  };
  process.once('SIGINT', stop); process.once('SIGTERM', stop);
  server.on('error', error => { console.error(error.message); stop(); process.exitCode = 1; });
  return {server, bridge, stop};
}

if (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url)
  main().catch(error => { console.error(error.message); process.exitCode = 1; });
