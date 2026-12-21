// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';
const $ = selector => document.querySelector(selector);
const $$ = selector => [...document.querySelectorAll(selector)];
const uid = () => `${Date.now().toString(36)}-${Math.random().toString(36).slice(2)}-${Math.random().toString(36).slice(2)}`;
let key = '';
try { key = sessionStorage.getItem('openasc-key') || ''; } catch { /* Private browsing may disable storage. */ }
const client = uid();
let state = null, available = false, lastPoll = 0, pending = false, hold = null;
let layoutSignature = '', rxSignature = '', controlsSignature = '';
let pollTimer = null, toastTimer = null, pollRunning = false;
const directionCards = new Map();
let profileSignature = '', peerSignature = '';
let settingsPage = 'radio', settingsRunning = false, settingsContext = '', submenuSignature = '';
const settingRows = new Map(), settingDrafts = new Map();
const rebootDialog = $('#reboot-dialog');
let rebootTarget = null;

function saveKey(value) {
  key = value;
  try { value ? sessionStorage.setItem('openasc-key', value) : sessionStorage.removeItem('openasc-key'); } catch { /* Memory-only pairing still works. */ }
}
function notify(message, error = false) {
  clearTimeout(toastTimer);
  $('#toast').textContent = message; $('#toast').classList.toggle('error', error); $('#toast').hidden = false;
  toastTimer = setTimeout(() => { $('#toast').hidden = true; }, error ? 5500 : 2800);
}
async function request(path, body, {keepalive = false} = {}) {
  const abort = new AbortController();
  const timer = setTimeout(() => abort.abort(), 4000);
  try {
    const response = await fetch(path, {method: body === undefined ? 'GET' : 'POST', cache: 'no-store',
      headers: {'Content-Type': 'application/json', 'X-OpenASC-Key': key, 'X-OpenASC-Client': client},
      body: body === undefined ? undefined : JSON.stringify(body), signal: abort.signal, keepalive});
    const result = await response.json();
    if (response.status === 401) { showLogin(); throw new Error(result.error); }
    if (!response.ok) throw new Error(result.error || 'The bridge rejected this request.');
    return result;
  } finally { clearTimeout(timer); }
}
function accept(next) {
  // An older poll must not roll the screen back after a newer command reply.
  if (state && next.serverTime < state.serverTime) return;
  if (state && (next.context !== state.context || next.session !== state.session)) stopHold();
  state = next; available = true; lastPoll = Date.now(); render();
}
function ready() { return Boolean(available && state?.fresh && state.statusAge + Date.now() - lastPoll < 3000); }
function showLogin() {
  available = false; stopHold(); updateEnabled();
  if (!$('#login-dialog').open) $('#login-dialog').showModal();
}
async function poll() {
  if (pollRunning || $('#login-dialog').open) return;
  pollRunning = true;
  try { accept(await request('/api/state')); }
  catch {
    available = false; stopHold(); updateEnabled(); renderPower();
    $('#connection-label').textContent = 'Bridge offline';
    $('#connection-dot').className = 'status-dot warn';
    $('#live-label').textContent = 'Offline';
    $('#connection-notice').textContent = 'Bridge connection lost. Controls are paused until status returns.';
    $('#connection-notice').hidden = false;
  } finally { pollRunning = false; }
}
async function send(action, extra = {}, {urgent = false} = {}) {
  if (pending && !urgent) return false;
  if (!urgent) pending = true;
  updateEnabled();
  try {
    accept(await request('/api/command', {action, session: state?.session, context: state?.context, ...extra}));
    if (action === 'setting' || action === 'sub') notify(state.demo ? 'Demo setting applied.' : 'Setting confirmed by the box.');
    return true;
  } catch (error) {
    notify(error.name === 'AbortError' ? 'Bridge did not respond. Check the connection.' : error.message, true);
    return false;
  } finally { if (!urgent) pending = false; updateEnabled(); }
}
function makeButton(text, data = {}, className = '') {
  const button = document.createElement('button'); button.type = 'button'; button.textContent = text;
  button.className = className; button.dataset.control = '';
  Object.assign(button.dataset, data); return button;
}
function pressed(element, value) { element.setAttribute('aria-pressed', String(Boolean(value))); }
function render() {
  const s = state, fresh = ready();
  $('#demo-banner').hidden = !s.demo;
  $('#station-name').textContent = s.boxName && s.boxName !== s.name ? `${s.boxName} · ${s.name}` : s.name;
  $('#connection-station').textContent = s.name;
  $('#box-address').textContent = s.endpoint;
  const profileSig = JSON.stringify(s.profiles);
  if (profileSig !== profileSignature) {
    profileSignature = profileSig; $('#profile-select').replaceChildren();
    for (const profile of s.profiles) $('#profile-select').add(new Option(profile.name, profile.id));
  }
  $('#profile-select').value = s.profileId;
  const status = !available ? 'Bridge offline' : s.connecting ? 'Connecting' : !s.connected ? 'Disconnected' : fresh ? (s.demo ? 'Demo online' : 'Connected') : 'Status stale';
  $('#connection-label').textContent = status;
  $('#connection-state').textContent = status;
  $('#connection-dot').className = `status-dot ${fresh ? 'on' : s.connected || s.connecting ? 'warn' : ''}`;
  $('#live-label').textContent = fresh ? (s.demo ? 'Simulated' : 'Live status') : 'Offline';
  const notice = s.error || s.nativeStatus || (s.connecting ? 'Connecting to the box…' : !s.connected ? 'Open Connect to connect to your box.' : !fresh ? 'Waiting for current box status. Control buttons are paused.' : '');
  $('#connection-notice').hidden = !notice; $('#connection-notice').textContent = notice;
  $('#connect-toggle').textContent = s.connecting ? 'Cancel connection' : s.connected ? 'Disconnect from box' : 'Connect to box';
  $('#status-age').textContent = s.statusAge === null ? 'Not received' : `${Math.floor(s.statusAge / 1000)} seconds ago`;
  $('#band-value').textContent = s.statusAt ? s.bands[s.band] : '—';
  const ptt = !fresh ? 'Status unknown' : s.ptt === 2 ? 'Transmitting' : s.ptt === 1 ? 'TX inhibited' : 'Receiving';
  $('#ptt').textContent = ptt; $('#ptt').className = `badge ${s.ptt === 2 ? 'tx' : s.ptt === 1 ? 'inhibit' : ''}`;
  if ($('#band-select').options.length === 1) {
    const order = [0, 1, 2, 10, 3, 4, 5, 6, 7, 8, 9, 11];
    for (const id of order) $('#band-select').add(new Option(s.bands[id], id));
  }
  if (document.activeElement !== $('#band-select')) $('#band-select').value = s.statusAt ? s.band : '';
  pressed($('#auto-button'), s.mode === 1 && s.statusAt);
  $('#auto-button').textContent = s.mode === 1 ? 'Auto band · on' : 'Auto band';
  $('#band-hint').textContent = !fresh ? 'Connect to see the box’s current band.' : s.mode === 1 ? 'Following the box’s automatic band selection.' : 'Manual band selection. Tap Auto to follow the box.';
  $('#frequency-value').textContent = fresh && s.frequency ? (s.frequency / 1000000).toFixed(5) + ' MHz' : 'Frequency —';
  $('#segment-value').textContent = fresh && s.band ? 'Segment ' + s.segment : 'Segment —';
  renderPeerBands();
  const signature = JSON.stringify(s.antennas);
  if (signature !== layoutSignature) {
    layoutSignature = signature; $('#tx-antennas').replaceChildren(); $('#split-antennas').replaceChildren();
    s.antennas.forEach((name, index) => {
      const b = makeButton('', {action: 'tx', index}, 'antenna-button');
      const small = document.createElement('small'); small.textContent = `ANT ${index + 1}`;
      const label = document.createElement('span'); label.textContent = name;
      const mark = document.createElement('span'); mark.className = 'selection-mark'; mark.setAttribute('aria-hidden', 'true');
      b.append(small, label, mark); $('#tx-antennas').append(b);
      const split = makeButton(String(index + 1), {action: 'rxSplit', index});
      split.setAttribute('aria-label', `Receive combination ${index + 1}: ${name}`); $('#split-antennas').append(split);
    });
  }
  $$('#tx-antennas button').forEach((b, i) => { const on = fresh && (s.selectedAntennas & (1 << i)); pressed(b, on); b.querySelector('.selection-mark').textContent = on ? '✓' : '○'; });
  $$('#split-antennas button').forEach((b, i) => pressed(b, fresh && (s.selectedAntennas & (1 << (i + 4)))));
  const rxSig = JSON.stringify(s.rxNames);
  if (rxSig !== rxSignature) {
    rxSignature = rxSig; $('#rx-antennas').replaceChildren();
    for (const [id, name] of Object.entries(s.rxNames)) $('#rx-antennas').append(makeButton(name || `RX ${id}`, {action: 'rx', index: id}));
  }
  $('#rx-empty').hidden = Object.keys(s.rxNames).length > 0;
  $$('#rx-antennas button').forEach(b => pressed(b, fresh && s.rx === Number(b.dataset.index)));
  const rxOn = fresh && s.rxEnabled;
  pressed($('#rx-toggle'), rxOn); $('#rx-toggle').textContent = rxOn ? 'RX on' : 'RX off';
  pressed($('#txrx-button'), fresh && s.split);
  $('#split-section').hidden = !(fresh && s.split);
  $('#box-error').textContent = !fresh ? 'Status unavailable' : s.errorBits ? 'Box reports an error' : 'No reported error';
  $('#box-error').classList.toggle('alert', fresh && Boolean(s.errorBits));
  $('#aux-status').textContent = fresh && s.leds & (1 << 9) ? 'AUX on' : 'AUX off';
  $('#rotation-status').textContent = fresh && s.leds & (1 << 10) ? 'Rotating' : 'Rotation idle';
  const controlSig = `${s.context}:${s.bandContext}:${s.band}:${JSON.stringify(s.controls)}`;
  if (controlSig !== controlsSignature) {
    controlsSignature = controlSig; stopHold(); buildDirectionCards();
  }
  $('#direction-empty').hidden = s.controls.length > 0;
  $('#direction-controls').hidden = s.controls.length === 0;
  renderDirection(); renderSettings(); renderPower();
  updateEnabled();
}
function renderPeerBands() {
  const peers = state.peers.filter(p => p.name && p.address !== state.address);
  const signature = JSON.stringify(peers.map(p => [p.address, p.name, p.band, p.transmitting]));
  if (signature === peerSignature) return;
  peerSignature = signature;
  const list = $('#peer-bands dl');
  list.replaceChildren();
  for (const peer of peers) {
    const item = document.createElement('div'), label = document.createElement('dt'), band = document.createElement('dd');
    label.textContent = peer.name;
    label.title = `Bus address ${peer.address}`;
    band.textContent = state.bands[peer.band];
    const tx = document.createElement('abbr');
    if (peer.transmitting) {
      band.className = 'transmitting';
      tx.title = 'Transmitting';
      tx.textContent = 'TX';
    } else if (!peer.band) band.className = 'no-band';
    band.append(tx);
    item.append(label, band); list.append(item);
  }
}
const watts = (value, unit = '') => value == null ? '' : Math.round(value).toLocaleString('en-US') + unit;
function renderBar(id, value, peak, scale, fresh) {
  const bar = $(id), count = bar.children.length;
  const filled = fresh ? Math.min(count, Math.ceil(value / scale * count)) : 0;
  const marker = fresh && peak > 0 ? Math.min(count - 1, Math.max(0, Math.ceil(peak / scale * count) - 1)) : -1;
  for (let i = 0; i < count; i++) {
    bar.children[i].classList.toggle('lit', i < filled);
    bar.children[i].classList.toggle('peak', i === marker);
  }
  bar.setAttribute('aria-valuemax', String(scale));
  if (fresh) bar.setAttribute('aria-valuenow', String(Math.min(scale, value))); else bar.removeAttribute('aria-valuenow');
  bar.setAttribute('aria-valuetext', fresh ? watts(value, ' watts') : 'Unavailable');
}
function renderPower() {
  const p = state?.power;
  const elapsed = Math.max(0, Date.now() - lastPoll);
  const age = p?.age == null ? Infinity : p.age + elapsed;
  const connected = ready();
  const fresh = connected && p?.fresh && age < 2000;
  const display = fresh ? p : connected && age < 5000 ? p?.idle : null;
  const peak = fresh && elapsed < p.peakRemaining ? p.peak : display?.forward;
  const scale = p?.scale || 2000, reverseScale = Math.max(1, Math.floor(scale / 10));
  $('#power-peak').textContent = watts(peak);
  $('#power-current').textContent = watts(display?.forward, ' W');
  $('#power-reflected').textContent = watts(display?.reflected, ' W');
  $('#power-swr').textContent = fresh && p.swr != null ? `${p.swr.toFixed(2)} : 1` : '';
  $('#forward-scale-mid').textContent = watts(scale / 2);
  $('#forward-scale').textContent = `${watts(scale)} W`;
  $('#reflected-scale').textContent = `${watts(reverseScale)} W`;
  $('#power-source').textContent = p?.source ? p.source + (p.pickup ? ` · Pickup ${p.pickup}` : '') : 'Analyzer not configured for this profile.';
  $('#power-settings').textContent = `Peak hold: ${p?.holdMs ?? 500} ms · Average: ${p?.averageSamples ?? 1} samples`;
  renderBar('#forward-bar', p?.average, peak, scale, fresh);
  renderBar('#reflected-bar', p?.reflected, 0, reverseScale, fresh);
}
function buildDirectionCards() {
  const container = $('#direction-controls'); container.replaceChildren(); directionCards.clear();
  for (const control of state.controls) {
    const card = document.createElement('section'), title = document.createElement('h2');
    const header = document.createElement('div'), label = document.createElement('div');
    const antenna = document.createElement('p'), type = document.createElement('span');
    card.className = 'direction-card'; card.dataset.index = control.index;
    title.id = 'direction-title-' + control.index; title.textContent = control.label;
    card.setAttribute('aria-labelledby', title.id);
    header.className = 'section-title'; antenna.className = 'eyebrow'; antenna.textContent = 'ANT ' + (control.index + 1);
    type.className = 'tag'; type.textContent = {rotator: 'ROTATOR', array: 'ARRAY', stack: 'STACK'}[control.type];
    label.append(antenna, title); header.append(label, type); card.append(header);
    if (control.type === 'rotator') {
      card.append($('#direction-rotator-template').content.cloneNode(true));
      const input = card.querySelector('.target-heading'), form = card.querySelector('.heading-form');
      input.id = 'target-heading-' + control.index; card.querySelector('.heading-label').htmlFor = input.id;
      form.addEventListener('submit', event => {
        event.preventDefault();
        if (input.reportValidity() && !input.disabled) send('heading', {index: control.index, heading: Number(input.value)});
      });
      card.querySelectorAll('[data-hold]').forEach(button => bindHold(button, button.dataset.hold, control.index));
    } else {
      const grid = document.createElement('div'); grid.className = 'antenna-grid direction-choices';
      control.directions.forEach((name, value) => grid.append(makeButton(name || 'Choice ' + (value + 1),
        {action: 'sub', index: control.index, value})));
      card.append(grid);
    }
    container.append(card); directionCards.set(control.index, card);
  }
}
function renderDirection() {
  for (const control of state.controls) {
    const card = directionCards.get(control.index); if (!card) continue;
    if (control.type !== 'rotator') {
      card.querySelectorAll('.direction-choices button').forEach((button, i) => {
        button.dataset.expected = state.subPositions[control.index];
        pressed(button, ready() && state.subPositions[control.index] === i);
      });
      continue;
    }
    const report = state.rotators[control.index];
    const headingFresh = ready() && report?.age !== null && report?.age + Date.now() - lastPoll < 5000 && report.heading <= 359;
    card.querySelector('.heading-value').textContent = headingFresh ? `${report.heading}°` : '—';
    card.querySelector('.compass-needle').setAttribute('transform', `rotate(${headingFresh ? report.heading : 0} 120 120)`);
    const motion = report?.flags & 16 ? 'Turning CCW' : report?.flags & 8 ? 'Turning CW' : report ? 'Stopped' : 'No heading received';
    card.querySelector('.rotator-state').textContent = !ready() ? 'Connection unavailable' : headingFresh ? motion : 'Heading unavailable';
    card.querySelector('.heading-age').textContent = report?.age !== null && report?.age !== undefined ?
      `Sensor report ${Math.floor((report.age + Date.now() - lastPoll) / 1000)}s ago` : 'Waiting for a heading report from the box.';
  }
}
const fieldDefinitions = [
  {item: 0, page: 'radio', label: 'Band selection', choices: ['Manual', 'Auto']},
  {item: 1, page: 'radio', label: 'Radio PTT output', choices: ['Disabled', 'Enabled']},
  {item: 11, page: 'radio', label: 'Set radio power on band change', choices: ['Disabled', 'Enabled']},
  {item: 12, page: 'radio', label: 'Power for this band (W)', max: 200, hint: '0 leaves the radio power unchanged.'},
  {item: 13, page: 'radio', label: 'Preamp with RX antenna', choices: ['Disabled', 'IPO / preamp off', 'AMP 1', 'AMP 2']},
  {item: 7, page: 'antennas', label: 'Available antennas'},
  {item: 2, page: 'amplifier', label: 'Amplifier PTT output', choices: ['Disabled', 'Enabled']},
  {item: 3, page: 'display', label: 'Box backlight (%)', max: 100},
  {item: 6, page: 'display', label: 'Box power pickup address', max: 254, hint: '0 follows the pickup configured for the current band.'}
];
function initSettings() {
  for (const definition of fieldDefinitions) {
    const {item, page, label, choices, max, hint} = definition;
    const form = document.createElement('form'); form.className = 'setting-card';
    form.dataset.settingsPage = page;
    const title = document.createElement('label'); title.textContent = label;
    const id = 'setting-' + item; title.htmlFor = id; form.append(title);
    const inputs = [];
    if (item === 7) {
      const group = document.createElement('div'); group.className = 'antenna-checks'; group.id = id;
      for (let i = 0; i < 4; i++) {
        const checkLabel = document.createElement('label'), input = document.createElement('input'), name = document.createElement('span');
        input.type = 'checkbox'; input.dataset.control = ''; name.textContent = 'Antenna ' + (i + 1);
        checkLabel.append(input, name); group.append(checkLabel); inputs.push(input);
      }
      form.append(group);
    } else {
      const input = document.createElement(choices ? 'select' : 'input');
      input.id = id; input.dataset.control = '';
      if (choices) choices.forEach((text, value) => input.add(new Option(text, value)));
      else { input.type = 'number'; input.inputMode = 'numeric'; input.min = 0; input.max = max; input.step = 1; input.required = true; }
      inputs.push(input); form.append(input);
    }
    if (hint) { const note = document.createElement('p'); note.className = 'hint'; note.textContent = hint; form.append(note); }
    const status = document.createElement('p'); status.className = 'hint setting-feedback'; form.append(status);
    const button = document.createElement('button'); button.type = 'submit'; button.className = 'setting-apply';
    button.textContent = 'Apply'; button.dataset.control = ''; form.append(button);
    const row = {form, inputs, button, status, baseline: null};
    settingRows.set(item, row); $('#settings-fields').append(form);
    for (const input of inputs) input.addEventListener('input', () => {
      if (row.baseline === null) return;
      const value = item === 7 ? inputs.reduce((mask, check, i) => mask | (check.checked ? 0 : 1 << i), 0) : Number(inputs[0].value);
      if (value === row.baseline) settingDrafts.delete(item);
      else settingDrafts.set(item, {expected: row.baseline, value});
      renderSettings(); updateEnabled();
    });
    form.addEventListener('submit', async event => {
      event.preventDefault(); const draft = settingDrafts.get(item);
      if (!draft || button.disabled || !form.reportValidity()) return;
      if (await send('setting', {item, ...draft})) { settingDrafts.delete(item); renderSettings(); updateEnabled(); }
    });
  }
}
function renderSettings() {
  const s = state, fresh = ready();
  const context = s.context + ':' + s.session;
  if (settingsContext !== context) {
    settingsContext = context; settingDrafts.clear();
    for (const row of settingRows.values()) row.baseline = null;
  }
  $$('[data-settings-page]').forEach(section => { section.hidden = section.dataset.settingsPage !== settingsPage; });
  $('#settings-status').textContent = !fresh ? (s.nativeStatus || 'Connect to read the current settings.') :
    s.busy ? 'Box setup / shutdown in progress.' : s.bands[s.band] + ' · Changes apply to the box when you tap Apply.';
  for (const [item, row] of settingRows) {
    const current = s.settings[item], draft = settingDrafts.get(item);
    if (!draft) {
      row.baseline = current?.value ?? null;
      if (item === 7) row.inputs.forEach((input, i) => { input.checked = Boolean(current && !(current.value & 1 << i)); });
      else if (document.activeElement !== row.inputs[0]) row.inputs[0].value = current?.value ?? '';
    }
    if (item === 7) row.inputs.forEach((input, i) => { input.nextElementSibling.textContent = s.antennas[i]; });
    if (item === 12) row.inputs[0].max = s.information?.radioModel === 6 ? 200 : 110;
    row.status.textContent = draft ? (current && current.value !== draft.expected ? 'Changed elsewhere. Reload before applying.' : 'Unsaved change') :
      !fresh ? 'Waiting for box status' : item === 13 && !s.information?.preampAvailable ? 'Unavailable for this radio' :
      !current ? 'Reading from box…' : 'Read from box';
  }
  const signature = JSON.stringify(s.antennaInfo);
  if (signature !== submenuSignature) {
    submenuSignature = signature; $('#submenus').replaceChildren();
    s.antennaInfo.forEach((a, index) => {
      if (!a?.count || a.options.some(n => n === null)) return;
      const group = document.createElement('div'), label = document.createElement('p'), grid = document.createElement('div');
      label.textContent = a.name || 'Antenna ' + (index + 1); label.className = 'hint'; grid.className = 'antenna-grid';
      a.options.forEach((name, value) => grid.append(makeButton(name || 'Choice ' + (value + 1), {action: 'sub', index, value})));
      group.append(label, grid); $('#submenus').append(group);
    });
    if (!$('#submenus').children.length) $('#submenus').textContent = 'No submenu choices for this band.';
  }
  $$('#submenus button').forEach(button => {
    const position = s.subPositions[Number(button.dataset.index)]; button.dataset.expected = position;
    pressed(button, fresh && position === Number(button.dataset.value));
  });
  const ampState = {1: 'Error', 2: 'Tuning', 4: 'Warmup', 5: 'Cooldown'}[s.amp.state] ||
    (s.amp.flags & 2 ? 'Operate' : 'Standby');
  $('#amp-status').textContent = 'Amplifier · ' + (!fresh ? 'Unavailable' : !s.information?.ampEnabled ? 'Disabled' :
    !(s.amp.flags & 1) ? 'Power off' : ampState);
  $('#amp-detail').textContent = fresh && s.information?.ampEnabled ? 'Band: ' + (s.bands[s.amp.band] || 'Unknown') +
    ' · Preset: ' + (s.amp.segment + 1) + ' · Antennas: ' + (s.amp.known ? s.amp.antennas : 'Not reported') : '';
  $('#firmware-info').textContent = fresh && s.information ? 'Firmware ' + s.information.firmware + ' · Bus address ' + s.address : 'Waiting for box information…';
  const errors = ['Bus resend', 'No bus sync', 'Bus TX queue full', 'Bus receive full', 'Internal communication resend',
    'Antenna driver timeout', 'Band driver timeout', 'High VSWR', 'Band in use', 'Internal communication TX full',
    'Internal communication RX full', 'Event queue full', 'High reflected power', 'Amplifier error', 'Rotator error', 'Settings storage'];
  $('#box-errors').replaceChildren();
  const messages = fresh ? errors.flatMap((message, i) => {
    if (!(s.errorBits & 1 << i)) return [];
    if (i === 8) message += ' · ' + s.bands[s.blockingBand] + ' · Box ' + s.blockingAddress;
    if (i === 0 && s.busFailure?.reason) message += ' · Address ' + s.busFailure.address +
      ' · Command 0x' + s.busFailure.command.toString(16) + ' · Attempts ' + s.busFailure.attempts;
    return [message];
  }) : ['Status unavailable'];
  for (const message of messages.length ? messages : ['No reported errors']) {
    const li = document.createElement('li'); li.textContent = message; $('#box-errors').append(li);
  }
  $('#network-details').replaceChildren();
  if (fresh && s.network) for (const [label, value] of [['IP address', s.network.ip], ['Gateway', s.network.gateway],
    ['Subnet', s.network.subnet], ['TCP ports', s.network.ports.join(' / ')]]) {
    const row = document.createElement('div'), term = document.createElement('dt'), description = document.createElement('dd');
    term.textContent = label; description.textContent = value; row.append(term, description); $('#network-details').append(row);
  }
}
async function refreshSettings() {
  if (settingsRunning || !ready() || state.busy || $('#panel-front').hidden || document.hidden) return;
  settingsRunning = true;
  try { accept(await request('/api/command', {action: 'settings', page: settingsPage, context: state.context, session: state.session})); }
  catch { /* The state poll reports connection changes; reads have no side effects. */ }
  finally { settingsRunning = false; }
}
$('#settings-page').addEventListener('change', event => { settingsPage = event.target.value; renderSettings(); updateEnabled(); refreshSettings(); });
$('#settings-reload').addEventListener('click', () => { settingDrafts.clear(); renderSettings(); updateEnabled(); refreshSettings(); });
setInterval(refreshSettings, 2000);

function updateEnabled() {
  const can = ready() && !state?.busy && state?.ptt !== 2;
  $('#peer-bands').hidden = !ready() || !$('#peer-bands dl').childElementCount;
  $$('[data-control]').forEach(element => { element.disabled = !can || pending || Boolean(hold); });
  if (hold) hold.element.disabled = false;
  $('#txrx-button').disabled ||= !state?.txrxAllowed;
  for (const button of $$('#tx-antennas button, #split-antennas button')) button.disabled ||= !state?.band || !(state?.antennaInfo[Number(button.dataset.index)]?.flags & 1);
  for (const button of $$('[data-name^="amp"]')) {
    const bit = {ampPower: 1, ampStandby: 2, ampReset: 8}[button.dataset.name];
    button.disabled ||= !state?.information?.ampEnabled || !(state.information.ampFunctions & bit) ||
      (button.dataset.name !== 'ampPower' && !(state.amp.flags & 1));
  }
  for (const button of $$('[data-name^="segment"]')) button.disabled ||= !state?.band;
  for (const [item, row] of settingRows) {
    const read = state?.settings[item], supported = item !== 13 || state?.information?.preampAvailable;
    row.button.disabled ||= !read || !supported || !settingDrafts.has(item);
    for (const input of row.inputs) input.disabled ||= !read || !supported;
    if (item === 7) row.inputs.forEach((input, i) => { input.disabled ||= !(state?.antennaInfo[i]?.flags & 1); });
  }
  $('#stop-button').disabled = !available || !state?.connected || state.bandContext === null;
  $('#connect-toggle').disabled = !available || pending;
  $('#profile-select').disabled = !available || pending || Boolean(hold);
  $('#settings-reload').disabled = !ready() || pending;
  $('#reboot-box').disabled ||= Boolean(state?.manual);
  if (rebootDialog.open && ($('#reboot-box').disabled || rebootTarget.session !== state.session ||
      rebootTarget.context !== state.context || rebootTarget.confirmAddress !== state.address)) rebootDialog.close();
  if (!can && hold) stopHold();
}
function switchTab(name) {
  stopHold();
  $$('.tab-panel').forEach(panel => { panel.hidden = panel.id !== `panel-${name}`; });
  $$('[data-tab]').forEach(button => { if (button.dataset.tab === name) button.setAttribute('aria-current', 'page'); else button.removeAttribute('aria-current'); });
  window.scrollTo({top: 0, behavior: 'instant'});
  if (name === 'front') refreshSettings();
}
async function beginHold(element, direction, index) {
  if (hold || !ready() || state.busy || pending || state.ptt === 2) return;
  const gesture = uid();
  const active = {element, gesture, index, session: state.session, context: state.context, timer: null, renewing: false};
  hold = active; element.classList.add('holding'); updateEnabled();
  const ok = await send('hold', {gesture, index, direction}, {urgent: true});
  if (hold !== active) return;
  if (!ok) { stopHold(); return; }
  active.timer = setInterval(async () => {
    if (active.renewing || hold !== active) return;
    active.renewing = true;
    const renewed = await send('renew', {gesture, index}, {urgent: true});
    active.renewing = false;
    if (!renewed && hold === active) stopHold();
  }, 350);
}
function stopHold() {
  const active = hold; if (!active) return;
  hold = null; clearInterval(active.timer); active.element.classList.remove('holding');
  // Idempotent release is sent even if START has not returned yet. The bridge
  // remembers it so a delayed START cannot restart a released gesture.
  request('/api/command', {action: 'release', gesture: active.gesture, session: active.session, context: active.context}, {keepalive: true})
    .then(accept).catch(() => { /* The bridge's hold watchdog also sends STOP. */ });
  updateEnabled();
}
function bindHold(button, direction, index) {
  button.addEventListener('pointerdown', event => {
    if (event.button !== 0 || !event.isPrimary) return;
    if (button.disabled) return;
    event.preventDefault(); button.setPointerCapture(event.pointerId); beginHold(button, direction, index);
  });
  for (const event of ['pointerup', 'pointercancel', 'lostpointercapture']) button.addEventListener(event, stopHold);
  button.addEventListener('pointermove', event => {
    if (hold?.element !== button) return;
    const r = button.getBoundingClientRect();
    if (event.clientX < r.left || event.clientX > r.right || event.clientY < r.top || event.clientY > r.bottom) stopHold();
  });
  button.addEventListener('keydown', event => { if ([' ', 'Enter'].includes(event.key)) { event.preventDefault(); if (!event.repeat && !button.disabled) beginHold(button, direction, index); } });
  button.addEventListener('keyup', event => { if ([' ', 'Enter'].includes(event.key)) { event.preventDefault(); stopHold(); } });
  button.addEventListener('contextmenu', event => event.preventDefault());
  button.addEventListener('blur', stopHold);
}
document.addEventListener('click', event => {
  const button = event.target.closest('button'); if (!button || button.disabled) return;
  if (button.dataset.tab) { switchTab(button.dataset.tab); return; }
  if (button.dataset.preset !== undefined) {
    button.closest('.direction-card').querySelector('.target-heading').value = button.dataset.preset;
    notify('Heading selected. Tap Turn to rotate.'); return;
  }
  const action = button.dataset.action;
  if (action) {
    if (action === 'stop') stopHold();
    const extra = {};
    for (const property of ['index', 'direction', 'item', 'expected', 'value']) if (button.dataset[property] !== undefined) extra[property] = Number(button.dataset[property]);
    if (button.dataset.name) extra.name = button.dataset.name;
    send(action, extra, {urgent: action === 'stop'});
  }
});
$('#connection-button').addEventListener('click', () => switchTab('connection'));
$('#reboot-box').addEventListener('click', () => {
  if (!ready() || $('#reboot-box').disabled) return;
  // Keep the original target even if a different phone changes profiles.
  rebootTarget = {session: state.session, context: state.context, confirmAddress: state.address};
  $('#reboot-target').textContent = `${state.name} · ${state.endpoint} · Bus address ${state.address}`;
  rebootDialog.showModal();
});
$('#reboot-cancel').addEventListener('click', () => rebootDialog.close());
$('#reboot-confirm').addEventListener('click', async () => {
  if (!rebootDialog.open) return;
  rebootDialog.close();
  if (ready() && !$('#reboot-box').disabled && await send('reboot', rebootTarget)) switchTab('connection');
});
$('#band-select').addEventListener('change', async event => {
  const selected = Number(event.target.value);
  await send('band', {band: selected});
  event.target.value = state?.band ?? '';
});
$('#connect-toggle').addEventListener('click', () => {
  stopHold(); send(state?.connected || state?.connecting ? 'disconnect' : 'connect');
});
$('#profile-select').addEventListener('change', async event => {
  const profileId = event.target.value; stopHold();
  if (await send('profile', {profileId})) notify('Profile selected. Tap Connect to use this box.');
  event.target.value = state.profileId;
});
// Controller keypad layout. Each key sends its firmware assignment index.
const keypad = [
  [17, 'E1'], [18, 'E2'], [19, 'E3'], [20, 'E4'],
  [10, 'A'],  [11, 'B'],  [12, 'C'],  [13, 'D'],
  [7, '7'],   [8, '8'],   [9, '9'],   [14, 'E'],
  [4, '4'],   [5, '5'],   [6, '6'],
  [1, '1'],   [2, '2'],   [3, '3'],   [15, 'F'],
  [0, '0'],               [16, 'G']
];
for (const [index, label] of keypad) {
  const key = makeButton(label, {action: 'keypad', index});
  key.setAttribute('aria-label', `Key ${label}`);
  $('#keypad').append(key);
}
$('#login-dialog').addEventListener('cancel', event => event.preventDefault());
$('#login-form').addEventListener('submit', async event => {
  event.preventDefault(); saveKey($('#access-key').value.trim()); $('#login-error').textContent = '';
  try {
    const next = await request('/api/state'); $('#login-dialog').close(); $('#access-key').value = '';
    accept(next); $('#lock-button').hidden = false;
  } catch (error) { saveKey(''); $('#login-error').textContent = error.name === 'AbortError' ? 'Bridge did not respond.' : error.message; }
});
$('#lock-button').addEventListener('click', () => { stopHold(); saveKey(''); showLogin(); });
window.addEventListener('blur', stopHold);
window.addEventListener('pagehide', stopHold);
document.addEventListener('visibilitychange', () => {
  stopHold(); available = false; updateEnabled();
  if (!document.hidden) poll();
});
setInterval(() => {
  if (available && Date.now() - lastPoll > 3000) { available = false; stopHold(); }
  updateEnabled();
  if (state) renderDirection();
  renderPower();
}, 250);
for (const id of ['#forward-bar', '#reflected-bar']) for (let i = 0; i < 80; i++) {
  const segment = document.createElement('i'); segment.setAttribute('aria-hidden', 'true');
  if (i >= 72) segment.className = 'red'; else if (i >= 60) segment.className = 'amber';
  $(id).append(segment);
}
async function start() {
  updateEnabled();
  try {
    const info = await request('/api/info');
    $('#demo-banner').hidden = !info.demo; $('#lock-button').hidden = !info.locked;
    if (info.locked && !key) showLogin(); else await poll();
  } catch { notify('Cannot reach the bridge. Check that it is running.', true); }
  pollTimer = setInterval(() => { if (!document.hidden) poll(); }, 250);
}
initSettings();
start();
