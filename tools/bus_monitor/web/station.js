/* SPDX-License-Identifier: GPL-3.0-or-later */
'use strict';
const $ = id => document.getElementById(id);
const bandNames = ['160m', '80m', '40m', '30m', '20m', '17m', '15m', '12m', '10m'];
function node(tag, cls, text) {
  const element = document.createElement(tag);
  if (cls) element.className = cls;
  if (text !== undefined) element.textContent = text;
  return element;
}
function add(parent, ...children) { parent.append(...children); return parent; }
function link(text, href, cls) { const a = node('a', cls, text); a.href = href; return a; }
function empty(text) { return node('p', 'empty', text); }
const current = item => item && item.freshness === 'current';
const known = item => item && item.timestamp != null;
const degrees = value => value == null ? '—' : `${value}°`;
const number = value => value == null ? '—' : value.toLocaleString();
function bearing(value) { return value == null ? '' : ['N', 'NNE', 'NE', 'ENE', 'E', 'ESE', 'SE', 'SSE', 'S', 'SSW', 'SW', 'WSW', 'W', 'WNW', 'NW', 'NNW'][Math.round(value / 22.5) % 16]; }
function age(item) {
  if (!known(item)) return 'No status received';
  const seconds = Math.floor(item.age_seconds || 0);
  const elapsed = seconds < 2 ? 'just now' : seconds < 60 ? `${seconds}s ago` : seconds < 3600 ? `${Math.floor(seconds / 60)}m ago` : `${Math.floor(seconds / 3600)}h ago`;
  return `${item.freshness === 'offline' ? 'Shutdown reported · ' : !current(item) ? 'Last known · ' : 'Updated '}${elapsed}`;
}
function badge(item, text) {
  if (!known(item)) return node('span', 'badge muted', 'NOT SEEN');
  if (!current(item)) return node('span', 'badge warn', item.freshness.toUpperCase());
  return node('span', 'badge', text || 'CURRENT');
}
function deviceLink(item) { return link(`BUS ${item.key}`, `/?source=${item.address}`, 'address'); }
function antennaLine(antenna, rotators) {
  const row = node('div', 'antenna');
  add(row, node('span', 'antenna-name', antenna.name));
  const rot = rotators.get(antenna.rotator);
  if (rot) {
    const text = `${degrees(rot.heading)}${known(rot) && !current(rot) ? ' last' : ''}`;
    const a = link(text, `#rotator-${rot.key.replace(':', '-')}`, 'bearing');
    a.title = `${rot.name} · ${age(rot)}`;
    row.append(a);
  } else if (antenna.vertical_array) {
    row.append(node('span', 'subtext', 'Switched array · bearing unknown'));
  } else if (antenna.beam_width === 360) {
    row.append(node('span', 'subtext', 'Omnidirectional'));
  } else if (antenna.fixed_heading != null) {
    row.append(node('span', 'bearing', `${degrees(antenna.fixed_heading)} fixed${antenna.bidirectional ? ' ↔' : ''}`));
  }
  if (antenna.beam_width && antenna.beam_width < 360) row.title = `Configured beam width: ${antenna.beam_width}°`;
  return row;
}
function pathRow(label, entries, fallback, rotators) {
  const row = node('div', 'path-row');
  const values = node('div', 'path-values');
  if (entries.length) entries.forEach(ant => values.append(antennaLine(ant, rotators)));
  else values.append(node('span', 'no-value', fallback));
  return add(row, node('span', `path-label ${label === 'RX' ? 'rx' : ''}`, label), values);
}
function radioCard(radio, rotators, meters) {
  const card = node('article', `card radio-card${current(radio) ? '' : ' not-current'}`);
  card.dataset.radio = radio.key;
  const top = node('div', 'card-top');
  const status = badge(radio, radio.ptt ? 'PTT ON' : 'RX / IDLE');
  if (radio.ptt && current(radio)) status.classList.add('tx');
  add(top, add(node('div'), node('h3', '', radio.name), deviceLink(radio)), status);
  const band = add(node('div', 'radio-band'), node('strong', `band-value${radio.band_id ? '' : ' inactive'}`, radio.band || '—'), node('span', 'band-caption', 'BAND'));
  const paths = node('div', 'paths');
  paths.append(pathRow('TX', radio.tx_antennas, known(radio) ? 'No antenna selected' : 'Awaiting status', rotators));
  const rx = pathRow('RX', radio.rx_combination, known(radio) ? 'No separate combination' : 'Awaiting status', rotators);
  if (radio.rx_antenna) rx.lastChild.append(node('p', 'subtext', `RX input: ${radio.rx_antenna}`));
  paths.append(rx);
  const meter = meters.get(radio.power_meter);
  const bottom = node('div', 'radio-bottom');
  const powerText = known(meter) ? `${number(meter.forward_w)} W` : '— W';
  add(bottom, node('strong', '', powerText), node('small', '', known(meter) ? (!current(radio) ? 'LAST BAND MAPPING' : current(meter) ? 'FWD POWER' : 'LAST POWER') : radio.power_meter ? 'WAITING FOR METER' : 'NO METER MAPPED'));
  if (meter) bottom.title = `${meter.name} · ${age(meter)}`;
  add(card, top, band, paths, bottom, node('div', 'age-line', age(radio)));
  return card;
}
function svg(tag, attrs, text) {
  const item = document.createElementNS('http://www.w3.org/2000/svg', tag);
  Object.entries(attrs || {}).forEach(([key, value]) => item.setAttribute(key, value));
  if (text != null) item.textContent = text;
  return item;
}
function compass(rotator) {
  const face = svg('svg', {viewBox: '0 0 160 160', class: `compass${known(rotator) ? '' : ' unknown'}`, role: 'img', 'aria-label': `${rotator.name}: ${degrees(rotator.heading)} ${bearing(rotator.heading)}, ${age(rotator)}`});
  face.append(svg('circle', {cx:80, cy:80, r:56, class:'ring'}), svg('circle', {cx:80, cy:80, r:42, class:'inner-ring'}));
  for (let angle = 0; angle < 360; angle += 30) face.append(svg('line', {x1:80,y1:24,x2:80,y2:29,transform:`rotate(${angle} 80 80)`,class:'tick'}));
  [[80,11,'N'],[149,81,'E'],[80,150,'S'],[11,81,'W']].forEach(([x,y,text]) => face.append(svg('text',{x,y,class:text==='N'?'north':''},text)));
  if (known(rotator)) {
    const group = svg('g', {transform:`rotate(${rotator.heading % 360} 80 80)`});
    group.append(svg('path', {d:'M80 29 L87 80 L73 80 Z',class:'needle'}),svg('path',{d:'M80 115 L87 80 L73 80 Z',class:'tail'}));
    face.append(group);
    if (!rotator.stopped && (rotator.cw || rotator.ccw)) face.append(svg('line',{x1:80,y1:20,x2:80,y2:60,transform:`rotate(${rotator.target % 360} 80 80)`,class:'target'}));
    face.append(svg('circle',{cx:80,cy:80,r:5,class:'hub'}));
  }
  return face;
}
function rotatorCard(rot, radios) {
  const card = node('article', `card rotator-card${current(rot) ? '' : ' not-current'}`);
  card.id = `rotator-${rot.key.replace(':', '-')}`;
  let state = rot.stopped ? 'STOPPED' : rot.cw && rot.ccw ? 'FLAGS CONFLICT' : rot.cw ? 'TURNING CW' : rot.ccw ? 'TURNING CCW' : 'NO MOTION FLAG';
  if (known(rot) && !rot.allowed) state = 'INHIBITED';
  const top = add(node('div', 'card-top'), add(node('div'), node('h3', '', rot.name), deviceLink(rot)), badge(rot, state));
  if (current(rot) && !rot.allowed) top.lastChild.classList.add('warn');
  const heading = add(node('div', 'heading', degrees(rot.heading)), node('small', '', bearing(rot.heading)));
  const face = add(node('div', 'compass-wrap'), compass(rot), heading, node('p', 'rotator-target', `${rot.stopped ? 'Last target' : 'Target'} ${degrees(rot.target)}`));
  const users = radios.filter(r => known(r) && [...r.tx_antennas, ...r.rx_combination].some(a => a.rotator === rot.key));
  const associations = users.length ? users.map(r => `${r.name} · ${r.band}${current(r) ? '' : ' (last)'}`).join(' / ') : 'No observed radio selection';
  const meta = add(node('div', 'rotator-meta'), node('p', '', associations), node('p', 'subtext', age(rot)));
  if (rot.error && rot.error.active) meta.append(node('p', 'error-text', `Reported error ${rot.error.code}${current(rot.error) ? '' : ' · last known'}`));
  add(card, top, face, meta);
  if (rot.rotation_degrees != null) {
    const details = add(node('details'), node('summary', '', 'Rotation configuration'), node('p', '', `Start ${rot.start_heading || 0}° · travel ${rot.rotation_degrees}°`));
    card.append(details);
  }
  return card;
}
function metric(label, value, unit, primary) {
  return add(node('div', `metric${primary ? ' primary' : ''}`), node('small', '', label), add(node('strong', '', value), node('span', '', unit ? ` ${unit}` : '')));
}
function powerCard(meter, radios) {
  const card = node('article', 'card power-card');
  const heading = add(node('div'), node('h3', '', meter.name), deviceLink(meter));
  card.append(add(node('div', 'power-head'), heading, badge(meter, meter.forward_w ? 'RF PRESENT' : 'IDLE')));
  card.append(add(node('div', 'power-values'), metric('FORWARD', number(meter.forward_w), 'W', true), metric('REFLECTED', number(meter.reflected_w), 'W'), metric('SWR', meter.swr == null ? '—' : meter.swr.toFixed(2), meter.swr == null ? '' : ': 1')));
  const scale = meter.scale_w || 2000;
  const gauge = node('meter'); gauge.min = 0; gauge.max = scale; gauge.value = Math.min(meter.forward_w || 0, scale);
  gauge.setAttribute('aria-label', `Forward power, scale 0 to ${scale} watts`);
  card.append(gauge, add(node('div', 'scale-labels'), node('span', '', '0 W'), node('span', '', `${number(scale)} W ${meter.scale_w ? 'scale' : 'display scale'}`)));
  const associated = radios.filter(r => r.power_meter === meter.key).map(r => r.name + (current(r) ? '' : ' (last band)')).join(', ');
  card.append(node('p', 'power-note', `${associated ? `Mapped to ${associated}` : 'No active radio mapping'} · ${age(meter)}${meter.forward_w === 0 ? ' · SWR unavailable without RF' : ''}`));
  return card;
}
function equipmentCard(amp) {
  const card = node('article', 'card equipment-card');
  card.append(add(node('div', 'power-head'), add(node('div'), node('h3', '', amp.name), deviceLink(amp)), badge(amp, amp.state)));
  const stats = node('div', 'equipment-stats');
  [['Mains', known(amp) ? amp.mains ? 'On' : 'Off' : '—'], ['Mode', known(amp) ? amp.operate ? 'Operate' : 'Standby' : '—'], ['Band', amp.band || '—']].forEach(([label,value]) => stats.append(add(node('div', '', label), node('strong', '', value))));
  add(card, stats, node('p', 'subtext', age(amp)));
  return card;
}
function render(data, failed) {
  window.BusUtilization.render($('bus-utilization'), data.utilization, failed);
  const rotators = new Map(data.rotators.map(item => [item.key, item]));
  const meters = new Map(data.power_meters.map(item => [item.key, item]));
  $('page-title').replaceChildren(document.createTextNode(data.title), node('span', 'title-dot', '.'));
  $('clock').textContent = `${new Date(data.as_of * 1000).toISOString().slice(11,19)} UTC`;
  const state = $('connection-state');
  state.textContent = failed ? 'UNAVAILABLE' : data.mode === 'replay' ? 'REPLAY' : data.state.toUpperCase();
  state.className = `badge${failed || ['error','reconnecting'].includes(data.state) ? ' warn' : data.mode !== 'live' ? ' muted' : ''}`;
  $('connection-detail').textContent = failed ? 'Capture service unreachable · retrying' : data.message;
  const notice = $('notice');
  notice.hidden = !failed && data.mode === 'live' && data.state === 'live';
  notice.textContent = failed ? 'Connection lost. Displayed readings are last known values.' : data.mode === 'demo' ? 'DEMO · Synthetic station and traffic. No connection to your radios.' : data.mode === 'replay' ? `REPLAY · Recorded state as of ${new Date(data.as_of * 1000).toISOString().replace('T',' ').slice(0,19)} UTC. Ages use the capture timeline.` : 'Capture is not live. Displayed readings are last known values.';
  $('bands').replaceChildren(...bandNames.map((name, index) => {
    const active = data.radios.filter(r => r.band_id === index+1 && current(r));
    const band = node('div', `band${active.length ? ' occupied' : ''}${active.some(r => r.ptt) ? ' transmitting' : ''}`);
    return add(band, node('strong', '', name), node('small', '', active.length ? active.map(r => r.name).join(' / ') : '—'));
  }));
  $('radio-count').textContent = data.radios.length;
  $('rotator-count').textContent = data.rotators.length;
  $('radios').replaceChildren(...(data.radios.length ? data.radios.map(r => radioCard(r, rotators, meters)) : [empty('No main-box status observed yet. Radios appear when their PING status arrives.')]));
  $('rotators').replaceChildren(...(data.rotators.length ? data.rotators.map(r => rotatorCard(r, data.radios)) : [empty('No rotator status observed yet. Headings appear when a rotator broadcasts its status.')]));
  $('power').replaceChildren(...(data.power_meters.length ? data.power_meters.map(m => powerCard(m, data.radios)) : [empty('No power pickup status observed yet.')]));
  const equipment = $('equipment');
  equipment.replaceChildren(...data.amplifiers.map(equipmentCard));
  const stats = node('div', 'equipment-stats');
  [['Valid frames', data.counts.valid || 0], ['Corrupted', data.counts.corrupt || 0], ['Unframed records', data.counts.noise || 0]].forEach(([label,value]) => stats.append(add(node('div', '', label), node('strong', '', number(value)))));
  const capture = add(node('div', 'card capture-card'), stats, node('p', 'subtext', data.ignored_telemetry ? `${data.ignored_telemetry} unsupported status payloads · Inspect the traffic for details` : 'Readings decoded from valid status messages'), link('Open protocol inspector →', '/', 'address'));
  equipment.append(capture);
}
let lastData = null;
let lastReceived = 0;
async function poll() {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 3500);
  try {
    const response = await fetch('/api/station', {cache:'no-store', signal:controller.signal});
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    const data = await response.json();
    lastData = data; lastReceived = Date.now();
    // Keep details open across refreshes without introducing controls that can
    // change hardware. All page and API operations are read-only.
    const open = [...document.querySelectorAll('.rotator-card details[open]')].map(e => e.parentNode.id);
    render(data, false);
    open.forEach(id => { const details = document.getElementById(id)?.querySelector('details'); if (details) details.open = true; });
  } catch (error) {
    if (lastData) {
      const stale = JSON.parse(JSON.stringify(lastData));
      const elapsed = (Date.now() - lastReceived) / 1000;
      if (stale.mode !== 'replay') stale.as_of += elapsed;
      ['radios','rotators','power_meters','amplifiers'].forEach(group => stale[group].forEach(item => {
        if (known(item)) { item.freshness = 'stale'; item.age_seconds += elapsed; }
        if (item.error) item.error.freshness = 'stale';
      }));
      render(stale, true);
    } else {
      window.BusUtilization.render($('bus-utilization'), null, true);
      $('connection-state').textContent = 'UNAVAILABLE';
      $('connection-state').className = 'badge warn';
      $('connection-detail').textContent = 'Capture service unreachable · retrying';
      $('notice').hidden = false;
      $('notice').textContent = 'Waiting for the capture service. The page will reconnect automatically.';
    }
  } finally { clearTimeout(timeout); setTimeout(poll, 1000); }
}
poll();
