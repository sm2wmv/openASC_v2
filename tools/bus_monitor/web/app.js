"use strict";
const $ = id => document.getElementById(id);
const form = $("filters");
// Device links from the overview open the inspector at that source address.
const linkedSource = new URLSearchParams(location.search).get("source");
if (linkedSource !== null) form.elements.namedItem("source").value = linkedSource;
let cursor = 0, version = 0, paused = false, selected = null, rows = [], latestTotal = 0;
let controller, filterTimer, scheduled;

function node(tag, text, className) {
  const element = document.createElement(tag);
  if (text !== undefined) element.textContent = text;
  if (className) element.className = className;
  return element;
}
function hex(value, width = 2) { return value === null ? "—" : "0x" + value.toString(16).toUpperCase().padStart(width, "0"); }
function address(value) { return value === null ? "—" : value === 0 ? "0 (broadcast)" : `${value} (${hex(value)})`; }
function params() { return new URLSearchParams(new FormData(form)); }
function localTime(timestamp) {
  const date = new Date(timestamp * 1000);
  return date.toLocaleTimeString("en-GB", {hour12: false}) + "." + String(date.getMilliseconds()).padStart(3, "0");
}
async function getJSON(url, signal) {
  const response = await fetch(url, {signal});
  const data = await response.json();
  if (!response.ok) throw new Error(data.error || `HTTP ${response.status}`);
  return data;
}
function error(message) { $("error").textContent = message; $("error").hidden = !message; }
function pill(record) {
  let label = record.status, type = record.status;
  if (record.status === "valid" && record.command === 251) { label = "NACK"; type = "nack"; }
  else if (record.status === "valid" && record.warnings.length) { label = "warning"; type = "warning"; }
  return node("span", label.toUpperCase(), `status-pill ${type}`);
}
function definitionList(values) {
  const list = node("dl");
  for (const [key, value] of Object.entries(values)) {
    list.append(node("dt", key), node("dd", Array.isArray(value) ? value.join(", ") : String(value)));
  }
  return list;
}
function select(record) {
  selected = record.id;
  for (const row of $("records").children) {
    const active = Number(row.dataset.id) === selected;
    row.classList.toggle("selected", active);
    row.setAttribute("aria-selected", String(active));
  }
  $("packet-id").textContent = `#${record.id}`;
  const packet = $("packet");
  packet.replaceChildren(pill(record), node("h3", `${hex(record.command)} · ${record.name}`), node("p", record.description));
  for (const message of record.errors) packet.append(node("div", message, "issue"));
  for (const message of record.warnings) packet.append(node("div", message, "issue warning"));
  const v2 = record.protocol === "WMV2";
  const width = v2 ? 4 : 2;
  packet.append(definitionList({"Received (UTC)": record.time, "Protocol": record.protocol || "Unknown",
    "Source": address(record.source),
    "Destination": address(record.destination), "Flags": hex(record.flags),
    ...(v2 && record.sequence !== null ? {"Sequence": record.sequence} : {}),
    "ACK requested": record.flags === null ? "Unknown" : (record.flags & 1 ? "Yes" : "No"),
    "Payload length": record.length === null ? "Unknown" : `${record.length} bytes`,
    [v2 ? "CRC-16 / expected" : "Checksum / expected"]: `${hex(record.checksum, width)} / ${hex(record.expected_checksum, width)}`}));
  if (Object.keys(record.fields).length) packet.append(node("h4", "Decoded payload"), definitionList(record.fields));
  if (record.status === "corrupt") packet.append(node("p", "Decoded values above are tentative because this frame is corrupt."));
  packet.append(node("h4", `Raw bytes · ${record.size} captured`), node("div", record.raw_hex, "raw"));
  if (record.protocol) packet.append(node("h4", "Wire layout"), node("p", v2
    ? "FE FC · FROM · TO · FLAGS · CMD · LEN · DATA · CRC LO · CRC HI · FD"
    : "FE FE · FROM · TO · SUM · FLAGS · CMD · LEN · DATA · FD"));
}
function addRows(records) {
  if (!records.length) return;
  rows.push(...records);
  rows = rows.slice(-500);
  const fragment = document.createDocumentFragment();
  for (const record of records.slice(-500).reverse()) {
    const row = node("tr");
    row.dataset.id = record.id;
    row.tabIndex = 0;
    row.setAttribute("aria-selected", String(record.id === selected));
    const route = `${record.source ?? "—"} → ${record.destination === 0 ? "ALL" : record.destination ?? "—"}`;
    row.append(node("td", localTime(record.timestamp), "time"), node("td", route, "route"));
    const command = node("td", undefined, "command");
    command.append(node("span", hex(record.command), "command-code"), node("span", record.name));
    const status = node("td"); status.append(pill(record));
    row.append(command, node("td", record.summary, "summary"), status);
    row.addEventListener("click", () => select(record));
    row.addEventListener("keydown", event => {
      if (event.key === "Enter" || event.key === " ") { event.preventDefault(); select(record); }
    });
    fragment.append(row);
  }
  $("records").prepend(fragment);
  while ($("records").children.length > 500) $("records").lastChild.remove();
  $("empty").hidden = true;
  $("visible").textContent = rows.length.toLocaleString();
  if (selected === null) select(records[records.length - 1]);
}
function showStatus(status) {
  latestTotal = status.total;
  $("state").textContent = status.state.toUpperCase();
  $("state").classList.toggle("problem", ["error", "reconnecting"].includes(status.state));
  $("connection-message").textContent = status.message;
  $("total").textContent = status.total.toLocaleString();
  $("corrupt").textContent = (status.counts.corrupt || 0).toLocaleString();
  $("nack").textContent = (status.counts.nack || 0).toLocaleString();
  $("retention").textContent = `${status.retained.toLocaleString()} / ${status.capacity.toLocaleString()} retained`;
  $("capture-footer").textContent = `${status.bytes.toLocaleString()} bytes · ${status.counts.noise || 0} unframed records · ${status.evicted.toLocaleString()} older records evicted · counters cover the full session`;
  $("device-count").textContent = status.devices.length;
  const devices = $("devices");
  devices.replaceChildren();
  for (const device of status.devices) {
    const button = node("button", undefined, "device");
    button.title = `${device.frames} valid frames · last seen ${device.last_seen}`;
    button.append(node("span", `${device.address} / ${hex(device.address)}`, "device-address"), node("span", device.type, "device-type"));
    button.onclick = () => { form.elements.address.value = device.address; changeFilters(); };
    devices.append(button);
  }
  if (!status.devices.length) devices.append(node("p", "Waiting for valid traffic…", "empty-small"));
}
function clearView() {
  rows = []; selected = null;
  $("records").replaceChildren();
  $("packet").replaceChildren(node("p", "Select a message to inspect it.", "empty-small"));
  $("packet-id").textContent = "—";
  $("empty").hidden = false;
  $("visible").textContent = "0";
  $("notice").hidden = true;
}
function changeFilters() {
  version++; cursor = 0;
  controller?.abort(); clearTimeout(scheduled);
  clearView(); error("");
  $("export").href = "/api/export?" + params();
  poll();
}
async function poll() {
  const generation = version;
  controller = new AbortController();
  let delay = 500;
  let statusAvailable = false;
  try {
    const query = params(); query.set("after", cursor);
    const [status, data] = await Promise.all([
      getJSON("/api/status", controller.signal).then(status => {
        statusAvailable = true;
        if (generation === version) window.BusUtilization.render($("bus-utilization"), status.utilization);
        return status;
      }),
      paused ? Promise.resolve(null) : getJSON("/api/records?" + query, controller.signal)
    ]);
    if (generation !== version) return;
    error("");
    // A restarted capture service starts numbering from 1 again.
    if (status.total < latestTotal || (data && cursor > status.total)) {
      cursor = 0; clearView(); delay = 0;
    } else if (data) {
      cursor = data.cursor;
      addRows(data.records);
      if (data.missed) {
        $("notice").textContent = `${data.missed.toLocaleString()} older records are outside the memory buffer. Use --record for continuous capture to disk.`;
        $("notice").hidden = false;
      }
      if (data.more) delay = 30;
    }
    showStatus(status);
  } catch (exc) {
    if (exc.name !== "AbortError" && generation === version) {
      error(exc.message || "Capture service unavailable");
      if (!statusAvailable) window.BusUtilization.render($("bus-utilization"), null, true);
    }
  } finally {
    if (generation === version) scheduled = setTimeout(poll, delay);
  }
}
form.addEventListener("submit", event => event.preventDefault());
form.addEventListener("input", () => { clearTimeout(filterTimer); filterTimer = setTimeout(changeFilters, 250); });
$("reset").onclick = () => { form.reset(); changeFilters(); };
$("clear").onclick = () => { version++; controller?.abort(); clearTimeout(scheduled); cursor = latestTotal; clearView(); poll(); };
$("pause").onclick = () => {
  paused = !paused; version++; controller?.abort(); clearTimeout(scheduled);
  $("pause").textContent = paused ? "Resume view" : "Pause view";
  $("view-state").textContent = paused ? "Ⅱ PAUSED · CAPTURE CONTINUES" : "● LIVE VIEW";
  $("view-state").classList.toggle("paused", paused);
  poll();
};
$("reference").onclick = () => $("reference-dialog").showModal();
$("close-reference").onclick = () => $("reference-dialog").close();
getJSON("/api/commands").then(commands => {
  for (const [code, command] of Object.entries(commands).sort((a, b) => Number(a[0]) - Number(b[0]))) {
    const option = node("option", `${hex(Number(code))} · ${command.name}`); option.value = hex(Number(code));
    $("command").append(option);
    const row = node("tr");
    row.append(node("td", hex(Number(code))), node("td", command.name), node("td", command.description));
    $("reference-rows").append(row);
  }
}).catch(exc => error(`Could not load command reference: ${exc.message}`));
$("export").href = "/api/export?" + params();
poll();
