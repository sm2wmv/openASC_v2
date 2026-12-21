// SPDX-License-Identifier: GPL-3.0-or-later
import test from 'node:test';
import assert from 'node:assert/strict';
import {once} from 'node:events';
import {readFile} from 'node:fs/promises';
import {CMD, BUTTONS, BANDS, VERSION, ITEM, Decoder, actionPayload, applyFrame, emptyState, freshState} from '../protocol.mjs';
import {Bridge, validateConfig} from '../bridge.mjs';
import {createApp} from '../server.mjs';
import {reply, waitFor, panel, details, fakeBox} from './fixtures.mjs';

test('wire IDs agree with the firmware headers', async () => {
  const headers = await Promise.all(['remote_commands.h','ext_events.h','band_plan.h','controller_protocol.h','panel_protocol.h'].map(name => readFile(new URL(`../../../uC/${name}`, import.meta.url), 'utf8')));
  const macros = Object.fromEntries([...headers.join('\n').matchAll(/^#define\s+(\w+)\s+(0x[0-9a-fA-F]+|\d+)\b/gm)].map(m => [m[1], Number(m[2])]));
  for (const [name, macro] of Object.entries({BUTTON:'BUTTON_EVENT',RX_NAME:'RX_ANT_INFO',KEYPAD:'KEYPAD_BUTTON_EVENT',STATUS:'STATUS',BAND:'SET_NEW_BAND',CONNECTED:'CONNECTED',HEADING:'ROTATOR_SET_HEADING',STOP:'ROTATOR_STOP',CW:'ROTATOR_TURN_CW',CCW:'ROTATOR_TURN_CCW',ARRAY:'SET_ARRAY_DIR',PEERS:'BAND_INFO',MODE:'SET_BAND_MODE'}))
    assert.equal(CMD[name], macros[`REMOTE_COMMAND_${macro}`]);
  for (const [name, macro] of Object.entries({rxMode:'TOGGLE_RX_ANT_MODE',txrx:'TOGGLE_TXRX_MODE',rxNone:'SEL_RX_NONE',ampPower:'AMPLIFIER_TOGGLE_ON_OFF',ampStandby:'AMPLIFIER_TOGGLE_STANDBY',ampReset:'AMPLIFIER_RESET',segmentPrevious:'SEGMENT_PREVIOUS',segmentNext:'SEGMENT_NEXT'}))
    assert.equal(BUTTONS[name], macros[`EXT_CTRL_${macro}`]);
  for (let id = 1; id < BANDS.length; id++) assert.equal(id, macros[`BAND_${BANDS[id].toUpperCase()}`]);
  assert.equal(macros.EXT_CTRL_TOGGLE_TX_ANT1, 13); assert.equal(macros.EXT_CTRL_TOGGLE_RX_ANT1, 17);
  assert.equal(CMD.REBOOT,macros.REMOTE_COMMAND_FORCE_RESET);
  for (const name of ['HELLO','READ','WRITE','REPLY','ACTION']) assert.equal(CMD[name],macros['CONTROLLER_'+name]);
  assert.equal(CMD.PANEL,macros.PANEL_STATUS); assert.equal(CMD.DETAILS,macros.CONTROLLER_STATUS);
  assert.equal(VERSION,macros.CONTROLLER_VERSION);
  for (const [name,value] of Object.entries(ITEM)) assert.match(headers[3],new RegExp('CTRL_'+name+'\\s*=\\s*'+value+'\\b'));
});

test('fragmented and coalesced native replies preserve payload delimiter bytes', () => {
  const p = panel('fdfefefd'), d = details('fdfefefd');
  const stream = Buffer.concat([Buffer.from([9,254]),reply(CMD.PANEL,p),reply(CMD.DETAILS,d)]);
  for (let split = 0; split <= stream.length; split++) {
    const parser = new Decoder();
    const frames = [...parser.push(stream.subarray(0,split)),...parser.push(stream.subarray(split))];
    assert.equal(frames.length, 2); assert.equal(frames[0].command,CMD.PANEL); assert.deepEqual(frames[1].data,d);
  }
  assert.deepEqual(actionPayload('01020304',17,CMD.HEADING,[0,1,14]),Buffer.from([1,1,2,3,4,0,17,186,0,1,14]));
});

test('malformed framing is bounded and status payloads are validated', () => {
  const parser = new Decoder();
  const frames = parser.push(Buffer.concat([Buffer.from([254,254,180,255,255,0,254,254,180,0,1,2,0]),reply(CMD.STATUS,[1,32,2,10,0])]));
  assert.equal(frames.length,1);
  assert.throws(() => parser.push(Buffer.alloc(9000)),/limit/);
  const s = {...emptyState(),connected:true,wireSession:'01020304'};
  assert.equal(applyFrame(s,{command:CMD.STATUS,data:Buffer.from([2,0])}),false);
  assert.equal(applyFrame(s,frames[0],1000),false); assert.equal(s.statusAt,0);
  assert.equal(applyFrame(s,{command:CMD.PANEL,data:panel('00000000')},1000),false);
  applyFrame(s,{command:CMD.PANEL,data:panel(s.wireSession,{band:10,age:255})},1000);
  assert.equal(freshState(s,1000),false); assert.equal(s.rotators[0].sampleAge,null);
  applyFrame(s,{command:CMD.DETAILS,data:details(s.wireSession,{context:18})},1000); assert.equal(freshState(s,1000),false);
  applyFrame(s,{command:CMD.DETAILS,data:details(s.wireSession)},2000);
  assert.equal(s.band,10); assert.equal(s.frequency,14200000); assert.equal(s.pickup,5);
  assert.equal(freshState(s,2000),true); assert.equal(freshState(s,4000),false);
  assert.equal(applyFrame(s,{command:0xb0,data:Buffer.alloc(1024)}),false);
  assert.equal(applyFrame(s,{command:CMD.RX_NAME,data:Buffer.from([12,65])}),false);
});

test('other box bands use bus addresses, replace old slots and expire independently of panel status', async t => {
  let now = 10000;
  const box = await fakeBox();
  const b = new Bridge({config: {box: box.address, boxNames: {7:'B1', 8:'B2', 9:'C', 10:'D'}}, now: () => now});
  t.after(() => { b.close(); box.close(); });
  b.connect();
  await waitFor(() => b.snapshot().fresh);
  const bands = () => b.snapshot().peers.map(p => [p.name, BANDS[p.band]]);
  assert.deepEqual(bands(), []);
  // The fake panel has address 4. Firmware lists the local box as well.
  box.sockets[0].write(reply(CMD.PEERS, [4,10,7,9,8,12, 5,0,10,3,11,1, 0,0,0,5,0,0, 0,0,0,130,0,0]));
  await waitFor(() => bands().length === 5);
  assert.deepEqual(bands(), [['B1','60m'],['B2','6m'],['C','40m'],['D','None'],['Box 12','160m']]);
  assert.deepEqual(b.snapshot().peers[2], {address:9, name:'C', band:3, antennas:5, rx:2, transmitting:true});
  box.sockets[0].write(reply(CMD.PEERS, [9,0,255,7,9,4, 5,1,3,99,3,5]));
  await waitFor(() => bands().length === 1);
  assert.deepEqual(bands(), [['C','20m']]);
  assert.equal(b.snapshot().peers[0].transmitting, false);
  for (let i = 0; i < 3; i++) {
    now += 2000;
    box.sendStatus();
    await waitFor(() => b.state.statusAt === now);
    assert.equal(bands().length, i === 2 ? 0 : 1); // Heartbeats cannot renew the band list.
  }
  box.sockets[0].write(reply(CMD.PEERS, [4,8,0,0,0,0, 5,2,0,0,0,0]));
  await waitFor(() => bands().length === 1);
  b.tick();
  now += 3000;
  b.tick();
  assert.deepEqual(bands(), []);
  box.sendStatus();
  await waitFor(() => b.snapshot().fresh);
  assert.deepEqual(bands(), []); // Waiting for a new report after panel status expired.
  assert.equal(box.sockets.length, 1);
  assert.equal(box.frames.some(f => f.command === CMD.ACTION), false);
});

test('other boxes can enter and leave TX independently without changing bands', t => {
  const b = new Bridge({demo:true});
  t.after(() => b.close());
  b.connect();
  const report = (...flags) => {
    const data = Buffer.from([1,8,9,10,0,0, 5,2,3,7,0,0, ...(flags.length ? [0,0,0,0,0,0, ...flags] : [])]);
    assert(applyFrame(b.state, {command:CMD.PEERS, data}));
    return b.snapshot().peers.filter(p => p.transmitting).map(p => p.name);
  };
  // The high bit of each RX antenna byte is the corresponding box's PTT.
  assert.deepEqual(report(128,1,2,3,0,0), []);
  assert.deepEqual(report(0,1,130,3,0,0), ['C']);
  assert.deepEqual(report(0,129,130,3,0,0), ['B2','C']);
  assert.deepEqual(report(0,129,2,3,0,0), ['B2']);
  assert.deepEqual(report(0,1,2,3,0,0), []);
  assert.deepEqual(b.snapshot().peers.map(p => [p.band, p.rx]), [[2,1],[3,2],[7,3]]);
  assert.deepEqual(report(0,1,2,131,0,0), ['D']);
  assert.deepEqual(report(), []); // An older band-only report must clear the marker.
});

test('box names follow the selected profile and the connected box is omitted from the other bands', t => {
  for (const boxNames of [null, [], {'0':'B1'}, {'255':'C'}, {'8.5':'D'}, {'7':'  '}, {'9':4}, {'10':'x'.repeat(25)}])
    assert.throws(() => validateConfig({boxNames}), /boxNames/);
  const b = new Bridge({demo:true, config:{boxNames:{1:'Run', 7:'B1'},
    profiles:[{id:'one'}, {id:'two', boxNames:{1:'Multiplier', 7:'Tower'}}]}});
  t.after(() => b.close());
  b.connect();
  assert.equal(b.snapshot().boxName, 'Run');
  assert.equal(b.snapshot().peers[0].name, 'B1');
  b.selectProfile('two');
  assert.deepEqual(b.snapshot().peers, []);
  assert.equal(b.snapshot().boxName, '');
  b.connect();
  assert.equal(b.snapshot().boxName, 'Multiplier');
  assert.equal(b.snapshot().peers[0].name, 'Tower');
  const report = data => applyFrame(b.state, {command:CMD.PEERS, data:Buffer.from(data)});
  assert.equal(report([7,1,0,0,0,0, 3,5,0,0,0,0]), true);
  assert.deepEqual(b.snapshot().peers.map(p => p.address), [7]);
  assert.equal(report([7,1,0]), false);
  assert.equal(b.snapshot().peers[0].band, 3);
  assert.equal(report(Array(24).fill(0)), true);
  assert.deepEqual(b.snapshot().peers, []);
});

test('invalid layouts cannot expose an array as a rotator', () => {
  assert.throws(() => validateConfig({rotators:[{index:4,type:'rotator',label:'X'}]}));
  assert.throws(() => validateConfig({rotators:[{index:0,type:'array',label:'X',directions:[]}]}));
  assert.throws(() => validateConfig({box:{port:0}}));
  assert.throws(() => validateConfig({bands:{'20m':{antennas:['one']}}}));
});

test('hold watchdog stops, and delayed renew/start cannot restart a released hold', t => {
  let now = 100000;
  const b = new Bridge({demo:true,now:()=>now}); t.after(()=>b.close()); b.connect();
  const send = (action, data={}) => b.command({action,session:b.state.session,...data},'phone-one');
  send('hold',{index:0,direction:'cw',gesture:'gesture-one'});
  assert.equal(b.state.rotators[0].flags,8);
  now += 1300; b.tick(); assert.equal(b.manual,null); assert.equal(b.state.rotators[0].flags,0);
  assert.throws(()=>send('renew',{index:0,gesture:'gesture-one'}),/ended|expired/);
  send('release',{gesture:'gesture-two'});
  assert.throws(()=>send('hold',{index:0,direction:'cw',gesture:'gesture-two'}),/ended/);
  send('hold',{index:0,direction:'ccw',gesture:'gesture-three'});
  assert.throws(()=>b.command({action:'renew',session:b.state.session,index:0,gesture:'gesture-three'},'phone-two'),/expired/);
  for (let i=0;i<14;i++) { now+=1000; send('renew',{index:0,gesture:'gesture-three'}); b.tick(); }
  now+=1001; b.tick(); assert.equal(b.manual,null);
});

test('stale status, transmit, incorrect session and wrong control types reject commands; STOP remains available', t => {
  let now = 100000;
  const b = new Bridge({demo:true,now:()=>now}); t.after(()=>b.close()); b.connect();
  const command = (action, data={}) => b.command({action,session:b.state.session,...data},'phone-one');
  b.state.ptt=2; assert.throws(()=>command('tx',{index:0}),/transmitting/);
  command('stop'); b.state.ptt=0;
  assert.throws(()=>command('heading',{index:2,heading:80}),/fixed-direction/);
  assert.throws(()=>command('array',{index:0,direction:1}),/Invalid/);
  assert.throws(()=>command('heading',{index:0,heading:360}),/0 to 359/);
  assert.throws(()=>command('band',{band:5.5}),/Invalid/);
  assert.throws(()=>command('button',{name:'constructor'}),/Unsupported/);
  assert.throws(()=>b.command({action:'tx',session:'old',index:0}),/current box status/);
  const old = b.state.session; command('stop');
  assert.throws(()=>b.command({action:'tx',session:old,index:0}),/current box status/);
  now+=16000; assert.throws(()=>command('band',{band:5}),/current box status/); command('stop');
  command('disconnect'); assert.equal(b.state.connected,false); command('release',{gesture:'still-release'});
});

test('loopback native box receives session-bound actions and manual STOP on disconnect', async t => {
  const box=await fakeBox(); const b=new Bridge({config:{box:box.address}});
  t.after(()=>{b.close();box.close();}); b.connect();
  await waitFor(()=>b.snapshot().fresh && b.state.antennaInfo[3]);
  assert.equal(b.snapshot().antennas[0],'Box ant 0'); assert.equal(b.state.pickup,5);
  assert.equal(box.frames[0].command,CMD.HELLO); assert.equal(box.frames[0].data.length,5);
  const session=box.session;
  b.command({action:'tx',session:b.state.session,index:3},'phone-one');
  b.command({action:'hold',session:b.state.session,index:0,direction:'cw',gesture:'gesture-tcp'},'phone-one');
  b.disconnect();
  await waitFor(()=>box.frames.filter(f=>f.command===CMD.ACTION).length===3);
  assert.deepEqual(box.frames.filter(f=>f.command===CMD.ACTION).map(f=>f.data),
    [actionPayload(session,17,CMD.BUTTON,[16]),actionPayload(session,17,CMD.CW,[0]),actionPayload(session,17,CMD.STOP,[0])]);
  b.connect(); await waitFor(()=>b.snapshot().fresh);
  assert.notEqual(box.session,session); assert.equal(b.state.display,undefined);
  box.sockets.at(-1).destroy(); await waitFor(()=>!b.state.connected); assert.equal(b.manual,null);
});

test('the 21 keypad positions send the original box assignment indices', async t => {
  const box=await fakeBox(), b=new Bridge({config:{box:box.address}});
  t.after(()=>{ b.close(); box.close(); });
  b.connect(); await waitFor(()=>b.snapshot().fresh);
  const press=index=>b.command({action:'keypad',session:b.state.session,index},'phone-one');
  const indices=[17,18,19,20, 10,11,12,13, 7,8,9,14, 4,5,6, 1,2,3,15, 0,16];
  for (const index of indices) press(index);
  assert.throws(()=>press(21),/Unsupported/);
  const actions=()=>box.frames.filter(f=>f.command===CMD.ACTION).map(f=>f.data);
  await waitFor(()=>actions().length===indices.length);
  assert.deepEqual(actions(),indices.map(index=>actionPayload(box.session,17,CMD.KEYPAD,[index])));
});

test('reboot requires the confirmed live target and sends one native reset before disconnect', async t => {
  const box=await fakeBox(), b=new Bridge({config:{box:box.address}});
  t.after(()=>{ b.close(); box.close(); });
  b.connect(); await waitFor(()=>b.snapshot().fresh);
  const request={action:'reboot',session:b.state.session,context:b.context,confirmAddress:4};
  const reboot=changes=>b.command({...request,...changes},'phone-one');
  assert.throws(()=>reboot({confirmAddress:undefined}),/Confirm/);
  assert.throws(()=>reboot({confirmAddress:7}),/Confirm/);
  assert.throws(()=>reboot({context:'old'}),/selected box changed/);
  assert.throws(()=>reboot({session:'old'}),/current box status/);
  box.sendStatus({ptt:1}); await waitFor(()=>b.state.ptt===2);
  assert.throws(()=>reboot(),/transmitting/);
  box.sendStatus({busy:true}); await waitFor(()=>b.state.busy);
  assert.throws(()=>reboot(),/shutdown/);
  box.sendStatus(); await waitFor(()=>!b.state.busy);
  box.holdWrites=true;
  const edit=b.native.write(3,80,40);
  assert.throws(()=>reboot(),/setting/);
  b.native.cancel('Test cancelled edit');
  await assert.rejects(edit,/cancelled/);
  assert.equal(box.frames.some(f=>f.command===CMD.ACTION),false);
  const closed=once(box.sockets[0],'close');
  reboot();
  assert.equal(b.state.connected,false);
  assert.match(b.state.error,/Reboot requested/);
  assert.throws(()=>reboot(),/current box status/);
  await closed;
  assert.deepEqual(box.frames.filter(f=>f.command===CMD.ACTION).map(f=>f.data),
    [actionPayload(box.session,17,0xb6)]);
  assert.equal(box.sockets.length,1);
});

test('demo reboot blocks manual rotation and stale status, then allows a manual reconnect', t => {
  let now=10000;
  const b=new Bridge({demo:true,now:()=>now}); t.after(()=>b.close()); b.connect();
  const reboot={action:'reboot',session:b.state.session,context:b.context,confirmAddress:1};
  b.command({action:'hold',session:b.state.session,index:0,direction:'cw',gesture:'held-test'},'phone-one');
  assert.throws(()=>b.command(reboot),/manual rotation/);
  b.command({action:'release',gesture:'held-test'},'phone-one');
  now+=3100;
  assert.throws(()=>b.command(reboot),/current box status/);
  b.disconnect(); b.connect();
  b.command({...reboot,session:b.state.session});
  assert.equal(b.state.connected,false);
  assert.equal(b.socket,null);
  b.connect(); assert.equal(b.snapshot().fresh,true);
  assert.throws(()=>b.command(reboot),/current box status/);
});

test('HTTP pairing, origin checks, bad input, static assets and live state', async t => {
  const b = new Bridge({demo:true}); b.connect();
  const key = 'test-access-key-only-123';
  const server = createApp({bridge:b,key}); server.listen(0,'127.0.0.1'); await once(server,'listening');
  t.after(()=>{ b.close(); server.closeAllConnections(); server.close(); });
  const base = `http://127.0.0.1:${server.address().port}`;
  const headers = {'X-OpenASC-Key':key,'X-OpenASC-Client':'phone-test','Content-Type':'application/json'};
  assert.equal((await fetch(`${base}/api/state`)).status,401);
  assert.equal((await fetch(`${base}/api/state`,{headers:{'X-OpenASC-Key':'wrong'}})).status,401);
  const initial = await (await fetch(`${base}/api/state`,{headers})).json(); assert.equal(initial.band,5);
  const cmd = body => fetch(`${base}/api/command`,{method:'POST',headers,body:JSON.stringify({session:b.state.session,...body})});
  assert.equal((await fetch(`${base}/api/command`,{method:'POST',headers:{...headers,Origin:'https://evil.invalid'},body:'{}'})).status,403);
  assert.equal((await cmd({action:'band',band:10})).status,200); assert.equal(b.state.band,10);
  assert.equal((await cmd({action:'tx',index:999})).status,400);
  assert.equal((await fetch(`${base}/api/command`,{method:'POST',headers,body:'{'})).status,400);
  assert.equal((await fetch(`${base}/api/command`,{method:'POST',headers,body:' '.repeat(2050)})).status,413);
  assert.equal((await fetch(`${base}/../server.mjs`)).status,404);
  const page = await fetch(base); assert.equal(page.status,200); assert.match(page.headers.get('content-security-policy'),/frame-ancestors 'none'/);
  const html = await page.text(); assert.match(html,/Station control/);
  for (const asset of ['/app.js','/style.css','/icon.svg','/icon-192.png','/icon-512.png','/manifest.webmanifest'])
    assert.equal((await fetch(base+asset)).status,200,asset);
  const manifest = await (await fetch(`${base}/manifest.webmanifest`)).json(); assert.equal(manifest.display,'standalone');
  assert.throws(()=>createApp({bridge:new Bridge()}),/access key/);
});
