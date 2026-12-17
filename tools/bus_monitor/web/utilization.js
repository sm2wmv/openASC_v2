/* SPDX-License-Identifier: GPL-3.0-or-later */
'use strict';
// Shared, read-only view for the inspector and station overview.
window.BusUtilization = (() => {
  const views = new WeakMap();
  const el = (tag, cls, text) => {
    const item = document.createElement(tag);
    if (cls) item.className = cls;
    if (text !== undefined) item.textContent = text;
    return item;
  };
  const svg = (tag, attributes, text) => {
    const item = document.createElementNS('http://www.w3.org/2000/svg', tag);
    for (const [name, value] of Object.entries(attributes)) item.setAttribute(name, value);
    if (text !== undefined) item.textContent = text;
    return item;
  };
  const percent = value => value == null ? '—' : `${value.toFixed(1)}%`;
  const rate = value => value == null ? '—' : value.toLocaleString(undefined, {maximumFractionDigits:1});
  function initialize(container) {
    const heading = el('div', 'usage-heading');
    const title = el('h2', '', 'Bus utilization');
    const state = el('span', 'usage-state');
    const session = el('span', 'usage-session');
    heading.append(title, state, session);
    const body = el('div', 'usage-body');
    const metrics = el('div', 'usage-metrics');
    const fields = {};
    for (const [key, name] of [['current', 'Current · 1s'], ['average', 'Average'], ['peak', 'Peak · 1s']]) {
      const metric = el('div', 'usage-metric');
      const value = el('strong', `usage-${key}`, '—');
      const detail = el('small');
      metric.append(el('span', '', name), value, detail);
      fields[key] = {value, detail};
      metrics.append(metric);
    }
    const history = el('div', 'usage-history');
    const chart = svg('svg', {viewBox: '0 0 720 110', role: 'img', 'aria-label': 'Bus utilization history'});
    const caption = el('div', 'usage-caption');
    caption.append(el('span', '', 'Last 60 seconds · 1-second samples'), el('span', '', 'Now'));
    history.append(chart, caption);
    body.append(metrics, history);
    const note = el('p', 'usage-note');
    const warning = el('p', 'usage-warning');
    const senders = el('section', 'usage-senders');
    const sendersHeading = el('div', 'usage-senders-heading');
    const senderRange = el('span');
    sendersHeading.append(el('h3', '', 'Traffic by sender'), senderRange);
    const scroll = el('div', 'usage-senders-scroll');
    scroll.tabIndex = 0;
    scroll.setAttribute('role', 'region');
    scroll.setAttribute('aria-label', 'Traffic by sender, scroll for more devices or columns');
    const table = el('table', 'usage-senders-table');
    const header = el('thead');
    const headerRow = el('tr');
    for (const [label, help] of [
      ['Source address', 'Valid frame source, regardless of destination'],
      ['Traffic share', 'Share of all received bytes in the window, including unattributed bytes'],
      ['Now B/s', 'Latest completed one-second interval'],
      ['Avg B/s', 'Average bytes per second over the observed window'],
      ['Peak B/s', 'Highest one-second rate in the observed window'],
      ['Bus avg', 'Average percentage of the total 57600-baud wire capacity']
    ]) {
      const th = el('th', '', label); th.scope = 'col'; th.title = help;
      headerRow.append(th);
    }
    header.append(headerRow);
    const senderRows = el('tbody');
    table.append(header, senderRows);
    scroll.append(table);
    const senderEmpty = el('p', 'usage-senders-empty');
    const attributionNote = el('p', 'usage-note', 'Ranked by bytes, including frame overhead. Unattributed = damaged, unframed or not-yet-decoded bytes. Select an address to inspect its messages.');
    senders.append(sendersHeading, scroll, el('p', 'usage-scroll-hint', 'Scroll sideways for rates →'), senderEmpty, attributionNote);
    container.classList.add('bus-usage');
    container.replaceChildren(heading, body, note, warning, senders);
    const view = {state, session, fields, chart, note, warning, senderRange, senderRows,
      senderEmpty, senderScroll:scroll, data: null, chartKey: null, sendersKey:null};
    views.set(container, view);
    return view;
  }
  function drawSenders(view, data, inactive) {
    const sources = data.sources || [];
    const duration = data.observed_seconds || 0;
    view.senderRange.textContent = `${inactive ? 'Last connected' : 'Last'} ${duration}s · ${sources.filter(s => s.address != null).length} senders`;
    view.senderEmpty.hidden = sources.length > 0;
    view.senderScroll.hidden = sources.length === 0;
    view.senderEmpty.textContent = data.mode === 'replay' ? 'Not available during replay.' : !duration ? 'Waiting for a complete one-second sample.' : 'No bytes received in this window.';
    const key = JSON.stringify([sources, inactive]);
    if (key === view.sendersKey) return;
    view.sendersKey = key;
    const focused = view.senderRows.querySelector('a:focus')?.getAttribute('href');
    const fragment = document.createDocumentFragment();
    for (const source of sources) {
      const row = el('tr', source.address == null ? 'usage-unattributed' : '');
      row.dataset.address = source.address == null ? 'unattributed' : String(source.address);
      const identity = el('td', 'usage-source');
      if (source.address == null) {
        identity.append(el('strong', '', 'Unattributed'), el('small', '', 'No trusted source address'));
      } else {
        const address = el('a', '', `${source.address} / 0x${source.address.toString(16).toUpperCase().padStart(2, '0')}`);
        address.href = `/?source=${source.address}`;
        address.title = `Inspect messages from address ${source.address}`;
        const name = el('small', '', source.name || source.device_type || 'Unknown device');
        name.title = `${source.name || ''}${source.device_type ? ' · ' + source.device_type : ''}`;
        identity.append(address, name);
      }
      const share = el('td', 'usage-share');
      const value = el('span', '', percent(source.traffic_share_percent));
      const bar = el('progress'); bar.max = 100; bar.value = source.traffic_share_percent;
      bar.setAttribute('aria-label', `Traffic share for ${source.address == null ? 'unattributed bytes' : 'address ' + source.address}`);
      share.title = `${source.bytes.toLocaleString()} of ${data.window_bytes.toLocaleString()} received bytes`;
      share.append(value, bar);
      const now = el('td', 'usage-source-current', rate(inactive ? null : source.current_bytes_per_second));
      const average = el('td', 'usage-source-average', rate(source.average_bytes_per_second));
      const peak = el('td', 'usage-source-peak', rate(source.peak_bytes_per_second));
      row.append(identity, share, now, average, peak, el('td', 'usage-source-load', `${source.average_percent.toFixed(2)}%`));
      fragment.append(row);
    }
    const top = view.senderScroll.scrollTop;
    const left = view.senderScroll.scrollLeft;
    view.senderRows.replaceChildren(fragment);
    if (focused) {
      const link = [...view.senderRows.querySelectorAll('a')].find(a => a.getAttribute('href') === focused);
      if (link) link.focus({preventScroll:true});
    }
    view.senderScroll.scrollTop = top;
    view.senderScroll.scrollLeft = left;
  }
  function draw(view, data, inactive) {
    const history = data.history || [];
    const key = JSON.stringify([history, inactive]);
    if (key === view.chartKey) return;
    view.chartKey = key;
    const chart = view.chart;
    chart.replaceChildren();
    const scale = Math.max(10, Math.ceil(Math.max(0, ...history.map(p => p.percent)) / 10) * 10);
    for (const fraction of [0, 0.5, 1]) {
      const y = 98 - fraction * 86;
      chart.append(svg('line', {x1:38, y1:y, x2:720, y2:y, class:'usage-grid'}));
      chart.append(svg('text', {x:30, y:y + 3, 'text-anchor':'end', class:'usage-axis'}, `${scale * fraction}%`));
    }
    history.forEach((point, index) => {
      const height = point.percent / scale * 86;
      const x = 40 + (60 - history.length + index) * (680 / 60);
      const bar = svg('rect', {x, y:98 - height, width:8, height, rx:1.5, class:inactive ? 'usage-bar inactive' : 'usage-bar'});
      bar.append(svg('title', {}, `${history.length - index}s ago: ${point.percent.toFixed(2)}% · ${point.bytes.toLocaleString()} B/s`));
      chart.append(bar);
    });
    if (history.length) {
      const average = history.reduce((sum, p) => sum + p.percent, 0) / history.length;
      const y = 98 - average / scale * 86;
      chart.append(svg('line', {x1:40, y1:y, x2:720, y2:y, class:'usage-average-line'}));
      chart.setAttribute('aria-label', `Observed bus utilization over ${history.length} seconds. Average ${percent(data.average_percent)}, peak ${percent(data.peak_percent)}. Dashed line is the average.`);
    } else {
      chart.append(svg('text', {x:380, y:53, 'text-anchor':'middle', class:'usage-empty'}, data.reason || 'Waiting for measurements'));
      chart.setAttribute('aria-label', data.reason || 'Waiting for measurements');
    }
  }
  function render(container, data, disconnected = false) {
    if (!container) return;
    const view = views.get(container) || initialize(container);
    if (data) view.data = data;
    data = data || view.data || {state:'unavailable', history:[], mode:'live'};
    const active = !disconnected && data.state === 'active';
    const inactive = disconnected || data.state === 'unavailable';
    container.classList.toggle('usage-inactive', inactive);
    view.state.textContent = disconnected ? 'CONNECTION LOST' : data.mode === 'replay' ? 'REPLAY · NO TIMING' : data.state === 'measuring' ? 'MEASURING' : inactive ? 'NOT CONNECTED' : data.mode === 'demo' ? 'DEMO ESTIMATE' : 'LIVE ESTIMATE';
    view.session.textContent = `Peak since monitor start: ${percent(data.session_peak_percent)}`;
    view.fields.current.value.textContent = percent(active ? data.current_percent : null);
    view.fields.current.detail.textContent = active ? `${data.current_bytes_per_second.toLocaleString()} B/s` : 'No current measurement';
    view.fields.average.value.textContent = percent(data.average_percent);
    view.fields.peak.value.textContent = percent(data.peak_percent);
    const duration = data.observed_seconds || 0;
    const range = `${inactive ? 'Last connected' : 'Last'} ${duration}s`;
    view.fields.average.detail.textContent = duration ? range : 'Collecting samples';
    view.fields.peak.detail.textContent = duration ? range : 'Collecting samples';
    view.note.textContent = data.mode === 'replay' ? 'Replay has no raw serial receive timing, so utilization is unavailable.' : '100% = 5,760 B/s at 57,600 baud (8N1). Includes all received bytes. USB estimate; reserved slots and guard time are not measured.';
    view.warning.hidden = !(data.peak_percent > 100);
    view.warning.textContent = 'A sample exceeds 100%: buffered USB delivery can group bytes into a short burst. The estimate is shown without clipping.';
    draw(view, data, inactive);
    drawSenders(view, data, inactive);
  }
  return {render};
})();
