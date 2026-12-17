// SPDX-License-Identifier: GPL-3.0-or-later
import test from 'node:test';
import assert from 'node:assert/strict';
import {once} from 'node:events';
import {NativeClient} from '../native.mjs';
import {Bridge} from '../bridge.mjs';
import {createApp} from '../server.mjs';
import {CMD, ITEM, emptyState} from '../protocol.mjs';
import {panel, details, reply, fakeBox, waitFor} from './fixtures.mjs';

function fixture() {
  let now=100000;
  const state={...emptyState(),connected:true,wireSession:'01020304'}, sent=[];
  const client=new NativeClient(state,(command,data)=>sent.push({command,data:Buffer.from(data)}),()=>now);
  const heartbeat=(options={})=>{
    client.receive({command:CMD.PANEL,data:panel(state.wireSession,options)});
    client.receive({command:CMD.DETAILS,data:details(state.wireSession,options)});
  };
  heartbeat(); client.queue=[];
  const acknowledge=(frame=sent.at(-1),result=0,data=[0,80])=>client.receive({command:CMD.REPLY,
    data:Buffer.concat([frame.data.subarray(0,12),Buffer.from([result]),Buffer.from(data)])});
  return {state,client,sent,heartbeat,acknowledge,advance:ms=>{now+=ms;}};
}

test('native read retries use new request ids and ignore obsolete or malformed replies', () => {
  const f=fixture(); f.client.read(ITEM.BACKLIGHT); f.client.tick(); const first=f.sent[0];
  assert.equal(first.data.length,12); assert.equal(first.data.readUInt16BE(7),17);
  assert.equal(f.acknowledge(first,0,[80]),false);
  f.advance(1500); f.client.tick(); assert.equal(f.sent.length,2);
  assert.notEqual(f.sent[1].data.readUInt16BE(5),first.data.readUInt16BE(5));
  assert.equal(f.acknowledge(first),false);
  for (const offset of [0,1,7,9,10,11]) {
    const invalid={data:Buffer.from(f.sent[1].data)}; invalid.data[offset]^=1;
    assert.equal(f.acknowledge(invalid),false);
  }
  assert.equal(f.acknowledge(),true); assert.equal(f.state.settings[3].value,80);
});

test('settings use compare-and-set, allow one edit at a time and report conflict/busy/PTT', async () => {
  for (const [result,message] of [[5,/Changed/],[4,/busy/],[3,/PTT/],[2,/Band changed/],[6,/Not supported/]]) {
    const f=fixture(); const edit=f.client.write(3,80,40);
    assert.throws(()=>f.client.write(3,80,30),/Another setting/);
    assert.deepEqual([...f.sent[0].data.subarray(12)],[0,80,0,40]);
    const rejected=assert.rejects(edit,message); f.acknowledge(f.sent[0],result); await rejected;
    assert.equal(f.state.settings[3],undefined); assert(f.client.queue.some(r=>r.item===3));
  }
  const f=fixture(); const edit=f.client.write(3,80,40);
  f.acknowledge(f.sent[0],0,[0,40]); await edit;
  assert.equal(f.state.settings[3].value,40);
});

test('unacknowledged writes are never retried and are followed by a fresh read', async () => {
  const f=fixture(); f.state.settings[3]={value:80,at:100000};
  const rejected=assert.rejects(f.client.write(3,80,40),/No confirmation/);
  f.advance(1500); f.client.tick(); await rejected;
  assert.equal(f.sent.filter(p=>p.command===CMD.WRITE).length,1);
  assert.equal(f.sent.at(-1).command,CMD.READ); assert.equal(f.state.settings[3],undefined);
  f.advance(1500); f.heartbeat(); f.client.tick();
  assert.equal(f.sent.filter(p=>p.command===CMD.WRITE).length,1);
});

test('reads cannot starve an edit, and band changes discard queued edits and old names', async () => {
  const f=fixture(); f.client.read(3); f.client.tick();
  const edit=f.client.write(3,80,40), rejected=assert.rejects(edit,/Band or connection changed/);
  f.advance(1500); f.client.tick(); assert.equal(f.sent.at(-1).command,CMD.WRITE);
  f.state.antennaInfo[0]={name:'Old antenna'}; const oldWrite=f.sent.at(-1);
  f.heartbeat({context:18});
  await rejected; assert.equal(f.state.antennaInfo[0],null);
  assert.equal(f.acknowledge(oldWrite),false); assert.equal(f.state.settings[3],undefined);
  assert.equal(f.sent.filter(p=>p.command===CMD.WRITE).length,1);
});

test('PTT starting while an edit is queued blocks the edit; expired status cancels it', async () => {
  const f=fixture(); f.client.read(3); f.client.tick();
  const rejected=assert.rejects(f.client.write(1,1,0),/PTT/);
  f.heartbeat({ptt:4}); f.acknowledge(); f.advance(40); f.client.tick(); await rejected;
  assert.equal(f.sent.filter(p=>p.command===CMD.WRITE).length,0);
  const stale=fixture(); const expired=assert.rejects(stale.client.write(3,80,40),/expired/);
  stale.advance(3000); stale.client.tick(); await expired;
  assert.equal(stale.client.pending,null);
});

test('old firmware never enables controls and shows an update message', async t => {
  let now=100000; const box=await fakeBox({legacy:true});
  const b=new Bridge({config:{box:box.address},now:()=>now}); t.after(()=>{b.close();box.close();});
  b.connect(); await waitFor(()=>box.frames.length);
  now+=3100;
  assert.equal(b.snapshot().fresh,false); assert.match(b.snapshot().nativeStatus,/Update front-panel firmware/);
  assert.throws(()=>b.command({action:'tx',session:b.state.session,index:0}),/current box status/);
  assert.equal(box.frames.length,1); assert.equal(box.frames[0].command,CMD.HELLO);
});

test('native metadata supplies controls and automatic pickup; changed context rejects old phone commands', async t => {
  const box=await fakeBox(); const b=new Bridge({config:{box:box.address}});
  t.after(()=>{b.close();box.close();}); b.connect();
  await waitFor(()=>b.snapshot().controls.some(c=>c.type==='array'));
  assert.equal(b.snapshot().power.pickup,5);
  assert.deepEqual(b.snapshot().controls.find(c=>c.type==='array').directions,['NE','SE','SW','NW']);
  const session=b.state.session; box.context=18; box.sendStatus({pickup:8});
  await waitFor(()=>b.state.bandContext===18);
  assert.notEqual(b.state.session,session); assert.equal(b.snapshot().power.pickup,8);
  assert.throws(()=>b.command({action:'band',session,band:2}),/current box status/);
  assert.equal(b.state.antennaInfo[0],null);
});

test('settings reads and snapshots do not renew inactivity; native loss expires after three seconds', t => {
  let now=100000; const b=new Bridge({demo:true,now:()=>now,idleAfter:5000}); t.after(()=>b.close()); b.connect(); b.tick();
  const last=b.lastUser; now+=2000; b.command({action:'settings',page:'radio',session:b.state.session}); b.snapshot();
  assert.equal(b.lastUser,last);
  const session=b.state.session; now+=1100; b.tick();
  assert.notEqual(b.state.session,session); // Stale epoch invalidates queued browser commands even after recovery.
  now+=2000; b.tick(); assert.equal(b.state.connected,false);
});

test('setup beginning while an edit is queued cancels it instead of sending it later', async () => {
  const f=fixture(); f.client.read(3); f.client.tick();
  const rejected=assert.rejects(f.client.write(3,80,40),/queued edit was cancelled/);
  f.heartbeat({busy:true}); f.client.tick(); await rejected;
  f.heartbeat(); f.acknowledge(); f.advance(100); f.client.tick();
  assert.equal(f.sent.filter(p=>p.command===CMD.WRITE).length,0);
});

test('metadata loading resumes after status loss without reconnecting or replaying writes', async t => {
  let now=100000;
  const box=await fakeBox(), b=new Bridge({config:{box:box.address},now:()=>now});
  t.after(()=>{b.close();box.close();}); b.connect(); await waitFor(()=>b.snapshot().fresh);
  b.tick(); const oldSession=b.state.session;
  now+=3100; b.tick(); assert.equal(b.snapshot().fresh,false);
  box.sendStatus(); await waitFor(()=>b.snapshot().fresh); b.tick();
  // Drive the request spacing with a deterministic clock; only native reads resume.
  for (let i=0;i<10 && !b.state.antennaInfo[3];i++) {
    now+=100; b.tick(); await new Promise(resolve=>setTimeout(resolve,10));
  }
  assert(b.state.antennaInfo[3]); assert.notEqual(b.state.session,oldSession);
  assert.equal(box.frames.filter(f=>f.command===CMD.HELLO).length,1);
  assert.equal(box.frames.filter(f=>[CMD.WRITE,CMD.ACTION].includes(f.command)).length,0);
});

test('HTTP settings wait for the real acknowledgement and surface concurrent-edit rejection', async t => {
  const box=await fakeBox(); const bridge=new Bridge({config:{box:box.address}});
  const key='native-test-access-key';
  const server=createApp({bridge,key}); server.listen(0,'127.0.0.1'); await once(server,'listening');
  t.after(()=>{bridge.close();box.close();server.closeAllConnections();server.close();});
  bridge.connect(); await waitFor(()=>bridge.snapshot().fresh);
  bridge.command({action:'settings',page:'display',session:bridge.state.session});
  await waitFor(()=>bridge.state.settings[3]); box.holdWrites=true;
  let complete=false;
  const response=fetch('http://127.0.0.1:'+server.address().port+'/api/command',{method:'POST',
    headers:{'X-OpenASC-Key':key,'X-OpenASC-Client':'phone-native-test','Content-Type':'application/json'},
    body:JSON.stringify({action:'setting',item:3,expected:80,value:40,session:bridge.state.session})
  }).then(r=>{complete=true;return r;});
  await waitFor(()=>box.frames.some(f=>f.command===CMD.WRITE));
  assert.equal(complete,false);
  const write=box.frames.find(f=>f.command===CMD.WRITE);
  box.sockets[0].write(reply(CMD.REPLY,Buffer.concat([write.data.subarray(0,12),Buffer.from([5,0,90])])));
  const res=await response; assert.equal(res.status,409); assert.match((await res.json()).error,/Changed/);
  assert.equal(box.frames.filter(f=>f.command===CMD.WRITE).length,1);
});
