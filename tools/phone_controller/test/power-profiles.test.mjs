// SPDX-License-Identifier: GPL-3.0-or-later
import test from 'node:test';
import assert from 'node:assert/strict';
import http from 'node:http';
import {once} from 'node:events';
import {readFile} from 'node:fs/promises';
import {AnalyzerMeter, PowerReading, PICKUP_SCALES, meterConfig} from '../powermeter.mjs';
import {Bridge, stationProfiles} from '../bridge.mjs';
import {CMD, actionPayload} from '../protocol.mjs';
import {fakeBox} from './fixtures.mjs';

const config = meterConfig({url:'http://127.0.0.1:8765',pickup:5,averageSamples:2});
const station = (total=10, source='USB bus', as_of=1000) => ({mode:'live',state:'live',total,source,as_of});
const record = (id=11, changes={}) => ({id,source:5,command:112,status:'valid',timestamp:1000.1,
  payload:[3,2,188,0,12,0,128],...changes}); // 700 W forward, 12 W reflected, SWR 1.28.
const json = object => new Response(JSON.stringify(object),{status:200});
const waitFor = async predicate => {
  for(let i=0;i<200;i++){ if(predicate())return; await new Promise(resolve=>setTimeout(resolve,5)); }
  assert.fail('Timed out waiting for fixture');
};

test('shipped single-box and multi-box setup examples validate without connecting', async () => {
  for (const name of ['station.example.json','profiles.example.json']) {
    const input=JSON.parse(await readFile(new URL(`../${name}`,import.meta.url),'utf8'));
    const {profiles,selected}=stationProfiles(input);
    assert(profiles.some(profile=>profile.id===selected));
    assert(profiles.every(profile=>profile.config.box.port===64336));
  }
});

test('power uses independent sampled peak and average, expires and clears across pickup/range changes', () => {
  const p = new PowerReading({holdMs:500,averageSamples:2});
  p.sample(1000,10,125,2000,5,10000,10000);
  p.sample(200,2,120,2000,5,10100,10100);
  assert.equal(p.snapshot(10200).peak,1000); assert.equal(p.snapshot(10200).average,600);
  assert.equal(p.snapshot(10200).reflected,2); assert.equal(p.snapshot(10200).swr,1.2);
  assert.equal(p.snapshot(10500).peak,200);
  assert.equal(p.snapshot(12100).forward,null);
  p.sample(50,0,0,150,6,12200,12200);
  assert.equal(p.snapshot(12200).average,50); assert.equal(p.snapshot(12200).swr,null);
  p.sample(0,0,100,150,6,12300,12300); assert.equal(p.snapshot(12300).swr,null);
  assert.equal(p.sample(999,0,100,150,6,12250,12400),false);
  assert.equal(p.sample(999,0,100,150,6,14000,12400),false);
  assert.deepEqual(PICKUP_SCALES,[150,1000,1500,2000,3000,5000,10000,15000]);
});

test('only measured idle zeros survive a missed pickup report, for at most five seconds', () => {
  const p = new PowerReading({holdMs:10000});
  assert.equal(p.snapshot(10000).idle,null);
  p.sample(1000,10,125,2000,5,10000,10000);
  p.sample(0,0,100,2000,5,10100,10100);
  assert.equal(p.snapshot(10200).peak,1000);
  const quiet=p.snapshot(14300);
  assert.deepEqual(quiet.idle,{forward:0,reflected:0});
  assert.equal(quiet.fresh,false);
  for (const key of ['peak','forward','average','reflected','swr']) assert.equal(quiet[key],null);
  assert.equal(p.snapshot(15100).idle,null);
  p.sample(800,0,125,2000,5,15200,15200);
  assert.equal(p.snapshot(17200).idle,null);
  p.sample(0,4,0,2000,5,17300,17300);
  assert.deepEqual(p.snapshot(19300).idle,{forward:0,reflected:null});
  p.clear();
  assert.equal(p.snapshot(19300).idle,null);
});

test('analyzer starts at live cursor; rejects old, wrong-source, malformed and out-of-order samples', () => {
  let now=100000; const m=new AnalyzerMeter({now:()=>now});
  m.configure('box-a:20m',config,true); m.station(station()); now+=100;
  m.records({cursor:18,missed:0,records:[record(9),record(11,{source:9}),record(12,{timestamp:997}),
    record(13,{payload:[3,256,1,0,0,0,100]}),record(14),record(15,{timestamp:1000.05}),
    record(16,{status:'corrupt'}),record(17,{command:1}),record(18,{timestamp:1001})]});
  assert.equal(m.snapshot().forward,700); assert.equal(m.snapshot().reflected,12); assert.equal(m.snapshot().swr,1.28);
  assert.equal(m.snapshot().age,0); assert.equal(m.cursor,18);
  now+=1900; m.station(station(18,'USB bus',1002)); assert.equal(m.snapshot().fresh,true);
  now+=101; assert.equal(m.snapshot().fresh,false); assert.equal(m.snapshot().peak,null);
  m.records({cursor:19,missed:1,records:[record(19)]}); assert.equal(m.apiReady,false);
  assert.equal(m.snapshot().status,'Analyzer capture gap'); m.close();
});

test('replay, source changes and cursor resets clear measurements; no capture history is replayed', () => {
  let now=100000; const m=new AnalyzerMeter({now:()=>now}); m.configure('a',config,true);
  m.station(station()); now+=100; m.records({cursor:11,missed:0,records:[record()]});
  assert.equal(m.snapshot().fresh,true);
  m.station(station(40,'Another USB')); assert.equal(m.snapshot().fresh,false); assert.equal(m.cursor,40);
  m.station(station(2,'Another USB')); assert.equal(m.cursor,2);
  m.station({...station(),mode:'replay'}); assert.equal(m.apiReady,false); assert.equal(m.snapshot().fresh,false);
  m.station(station(500)); assert.equal(m.cursor,500); m.close();
});

test('analyzer request failures clear power, back off, and discard obsolete responses after a profile change', async () => {
  let now=100000, fail=false, pending=null;
  const calls=[];
  const m=new AnalyzerMeter({now:()=>now,fetcher:async(url,options)=>{
    calls.push({url:String(url),options});
    if(pending)return pending;
    if(fail)return new Response('',{status:503});
    return url.pathname==='/api/station' ? json(station()) : json({cursor:11,missed:0,records:[record()]});
  }});
  m.configure('a',config,true); await m.poll(); now+=100; await m.poll();
  assert.equal(m.snapshot().forward,700);
  const q=new URL(calls[1].url); assert.equal(q.searchParams.get('after'),'10'); assert.equal(q.searchParams.get('source'),'5');
  assert.equal(q.searchParams.get('command'),'112'); assert.equal(calls[1].options.redirect,'error');
  fail=true; now+=100; await m.poll(); assert.equal(m.snapshot().fresh,false); assert.equal(m.nextRequest,now+1000);
  await m.poll(); assert.equal(calls.length,3);
  let finish; pending=new Promise(resolve=>{finish=resolve;}); now+=1000;
  const old=m.poll(); m.configure('b',{...config,pickup:9},true);
  assert.equal(calls.at(-1).options.signal.aborted,true);
  finish(json(station())); await old; assert.equal(m.apiReady,false); assert.equal(m.snapshot().pickup,9);
  m.close();
});

test('oversized analyzer replies are rejected and power configuration is checked', async () => {
  const m=new AnalyzerMeter({fetcher:async()=>new Response(' '.repeat(262145))});
  m.configure('a',config,true); await m.poll(); assert.equal(m.snapshot().status,'Bus analyzer unavailable'); m.close();
  for(const settings of [{url:'file:///etc/passwd'},{url:'http://user:pass@pi:8765'}, {url:'http://pi/other'},
    {pickup:255},{averageSamples:0},{holdMs:10001},{scale:-1}]) assert.throws(()=>meterConfig(settings));
});

test('loopback analyzer transport sends only passive GET requests and respects sample time', async t => {
  const requests=[]; let now=100000;
  const server=http.createServer((req,res)=>{
    requests.push({method:req.method,url:req.url});
    res.setHeader('Content-Type','application/json'); res.end(JSON.stringify(req.url==='/api/station' ? station() : {cursor:11,missed:0,records:[record()]}));
  });
  server.listen(0,'127.0.0.1'); await once(server,'listening');
  const m=new AnalyzerMeter({now:()=>now}); t.after(()=>{m.close();server.closeAllConnections();server.close();});
  m.configure('a',{...config,url:`http://127.0.0.1:${server.address().port}`},true);
  await m.poll(); now+=100; await m.poll();
  assert.equal(m.snapshot().forward,700); assert.equal(requests.length,2);
  assert(requests.every(r=>r.method==='GET')); assert.match(requests[1].url,/command=112/);
});

test('profiles validate ids, retain single-box configuration, and apply per-band meter mappings', t => {
  assert.equal(stationProfiles({name:'Existing box'}).profiles[0].config.name,'Existing box');
  assert.throws(()=>stationProfiles({profiles:[{id:'a'},{id:'a'}]}),/unique/);
  assert.throws(()=>stationProfiles({profiles:[{id:'a'}],defaultProfile:'b'}),/defaultProfile/);
  const b=new Bridge({demo:true,config:{profiles:[{id:'a',bands:{'20m':{powerMeter:{pickup:8,scale:1000}}}},{id:'b',name:'Box B'}]}});
  t.after(()=>b.close()); const old=b.context;
  b.command({action:'connect',context:old}); b.tick(); assert.equal(b.snapshot().power.pickup,8); assert.equal(b.snapshot().power.scale,1000);
  b.command({action:'band',band:2,context:old,session:b.state.session}); b.tick(); assert.equal(b.snapshot().power.pickup,5);
  b.command({action:'profile',profileId:'b',context:old});
  assert.equal(b.snapshot().profileId,'b'); assert.equal(b.state.connected,false); assert.equal(b.snapshot().power.fresh,false);
  for(const action of ['connect','disconnect','stop','tx','profile']) assert.throws(()=>b.command({action,context:old,index:0}),/selected box changed/);
  b.command({action:'release',context:old,gesture:'old-gesture'},'old-phone');
  b.command({action:'connect',context:b.context}); b.tick(); assert.equal(b.snapshot().power.pickup,5);
});

test('switching profiles stops manual rotation on the old TCP box and leaves the new box disconnected', async t => {
  const a=await fakeBox(),z=await fakeBox();
  const b=new Bridge({config:{profiles:[{id:'a',box:a.address},{id:'z',box:z.address}]}});
  t.after(()=>{b.close();a.close();z.close();});
  b.command({action:'connect',context:b.context}); await waitFor(()=>b.snapshot().fresh);
  const old=b.context;
  b.command({action:'hold',context:old,session:b.state.session,index:0,direction:'cw',gesture:'profile-hold'},'phone-one');
  b.command({action:'profile',profileId:'z',context:old});
  await waitFor(()=>a.frames.filter(f=>f.command===CMD.ACTION).length===2);
  assert.deepEqual(a.frames.filter(f=>f.command===CMD.ACTION).map(f=>f.data),
    [actionPayload(a.session,17,CMD.CW,[0]),actionPayload(a.session,17,CMD.STOP,[0])]);
  assert.equal(z.sockets.length,0); assert.equal(b.state.connected,false);
  assert.throws(()=>b.command({action:'connect',context:old}),/selected box changed/);
  b.command({action:'connect',context:b.context}); await waitFor(()=>b.snapshot().fresh); assert.equal(z.sockets.length,1);
});
