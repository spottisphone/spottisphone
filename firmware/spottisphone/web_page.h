// Web pages for the Spottisphone firmware. Self-contained (no CDN): plain HTML, CSS and JS.
#pragma once

static const char DASHBOARD_HTML[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Spottisphone phone</title>
<style>
body{font-family:system-ui,sans-serif;margin:0;padding:12px;background:#f4f2ee;color:#222;max-width:900px}
h1{font-size:1.3em;margin:0 0 4px}h2{font-size:1.05em;margin:18px 0 6px}
.card{background:#fff;border-radius:8px;padding:10px 12px;margin:8px 0;box-shadow:0 1px 2px #0002}
table{border-collapse:collapse;width:100%}td{padding:3px 6px;border-bottom:1px solid #eee;vertical-align:top}
td:first-child{color:#666;width:34%}
button{font-size:0.95em;margin:3px;padding:7px 10px;border-radius:6px;border:1px solid #888;background:#fafafa;cursor:pointer}
button.stop{background:#c33;color:#fff;border-color:#a22}button.good{background:#2a7;color:#fff}button.bad{background:#c63;color:#fff}
pre{background:#111;color:#ddd;padding:8px;height:300px;overflow:auto;font-size:12px;border-radius:6px;white-space:pre-wrap}
.PASS{color:#173;font-weight:bold}.FAIL{color:#b22;font-weight:bold}.SKIP,.STOP{color:#a70;font-weight:bold}
input[type=number]{width:5em}small{color:#666}#msg{color:#a50}
</style></head><body>
<h1>Spottisphone phone</h1><small id="build"></small> <span id="msg"></span>
<div class="card"><table id="st"></table></div>

<h2>Self-checking tests (same as dialling in test mode)</h2>
<div class="card">
<button id="keysBtn" onclick="run('keys')">1 Keys</button><button onclick="run('hook')">2 Hook</button>
<button onclick="run('mic')">3 Mic</button><button onclick="run('ear')">4 Earpiece 30 s</button>
<button onclick="run('led')">5 LED</button><button onclick="run('bell')">6 Bell</button>
<button onclick="run('wifi')">7 Wi-Fi beeps</button><button onclick="run('all')">0 Run all</button>
<br><small>When the phone asks "was that OK?" (single beep after earpiece, LED, bell): press 1 or 2 on the keypad, or here:</small><br>
<button class="good" onclick="post('/answer?v=1')">Good (1)</button><button class="bad" onclick="post('/answer?v=2')">Bad (2)</button>
<button class="stop" onclick="post('/stop')">Stop</button>
</div>

<h2>Quick tools</h2>
<div class="card">
Earpiece: <button onclick="run('beeps')">3 beeps</button><button onclick="run('tone5')">Steady tone 5 s</button><button onclick="run('silence')">Silence 10 s (hiss)</button><br>
Mic: <button onclick="run('record')">Record 3 s + play back</button><button onclick="run('meter')">Mic meter 15 s</button> <a href="/last.wav">Download last recording</a> &middot; <a href="/last-raw.wav">raw 64 kHz</a><br>
LED: <button onclick="run('ledcycle')">Cycle R/G/B/white</button>
Bell: <button onclick="run('bellR')">Right</button><button onclick="run('bellL')">Left</button><button onclick="run('bellRLR')">R-L-R</button>
&nbsp; raw pulse <select id="pside"><option>R</option><option>L</option></select> <input type="number" id="pms" value="100" min="0" max="500"> ms
<button onclick="post('/pulse?side='+pside.value+'&ms='+pms.value)">Pulse</button><br>
Volume (capped): <select id="lvl" onchange="post('/level?l='+this.value)"><option>1</option><option>2</option><option>3</option><option>4</option></select>
</div>

<h2>Messages</h2>
<div class="card">
<b>Send a test message</b> <small>(lift the handset to hear it; the sender's light shows until it has played to the end)</small><br>
From <select id="from"></select> sent <select id="ago"><option value="0">now</option><option value="7200">2 hours ago</option>
<option value="y9">yesterday morning</option><option value="y19">yesterday evening</option><option value="259200">3 days ago</option>
<option value="864000">10 days ago</option></select>
<button id="recb" onclick="recToggle()">&#9679; Record</button>
or <input type="file" id="mfile" accept="audio/*" onchange="pickFile(this)">
<label><input type="checkbox" id="ding" checked> play their ringtone</label><br>
<audio id="prev" controls style="display:none;vertical-align:middle"></audio>
<button id="sendb" onclick="sendMsg()" disabled>Send to phone</button> <span id="mstat"></span>
<div id="micnote" style="display:none"><small>This browser only allows the microphone on secure pages, and this page is plain http.
Choose a recording file instead, or in Chrome open <code>chrome://flags/#unsafely-treat-insecure-origin-as-secure</code>,
add this page's address (e.g. <code>http://spottisphone-01.local</code>), enable it and relaunch Chrome.</small></div>
<table id="mlist" style="margin-top:8px"></table><small id="mfree"></small>
<br><small>Messages recorded on the phone (dial 0) go "to everyone": they show here as <b>INBOX</b> until played in this browser,
which stands in for a household with no phone (the web inbox).</small>
</div>

<h2>Spoken prompts</h2>
<div class="card"><small>Placeholders in the Mac's voice until you record your own. To replace one, choose a recording
(any audio file; it is converted like a test message) and press Replace.</small>
<table id="ptab" style="margin-top:6px"></table></div>

<h2>Last results (kept across restarts)</h2>
<div class="card"><table id="res"></table><small id="runall"></small></div>

<h2>Family: who is it from?</h2>
<div class="card"><small>Each person's ringtone and light. Ringtone letters work on any phone: <b>A</b> = this phone's best bell sound,
<b>B</b> = its second sound, <b>.</b> = a rest (one letter per beat, up to 15). Save, then press &#9654; to hear and see it.</small>
<form id="sf" onsubmit="saveSenders();return false"><table id="stab"></table><button>Save family list</button></form>
<small id="sother"></small></div>

<h2>This phone (what its bell can do)</h2>
<div class="card"><form id="pf" onsubmit="savePhone();return false"><table>
<tr><td></td><td><b>Sound</b></td><td><b>Strike pulse</b></td><td><b>Quiet crossing pulse</b></td><td><b>Wait after a strike</b></td></tr>
<tr><td>Left gong</td><td><select name="lsound"><option>rings</option><option>muted</option><option>none</option></select></td>
<td><input type="number" name="lstrike"> ms</td><td><input type="number" name="lcross"> ms</td><td><input type="number" name="lrecover"> ms</td></tr>
<tr><td>Right gong</td><td><select name="rsound"><option>rings</option><option>muted</option><option>none</option></select></td>
<td><input type="number" name="rstrike"> ms</td><td><input type="number" name="rcross"> ms</td><td><input type="number" name="rrecover"> ms</td></tr></table>
This phone belongs to <select name="me" id="meSel"></select><br>
Settle after a crossing <input type="number" name="settle"> ms &nbsp; Beat <input type="number" name="beat"> ms
&nbsp; <label><input type="checkbox" name="swap"> swap sides</label> <button>Save</button>
<button type="button" onclick="if(confirm('Put back Phone 01\'s measured values?'))post('/phone/reset').then(loadPhone)">Phone 01 values</button></form>
<small id="pinfo"></small><br><small>The bell latches: a pulse towards the side the rod is already on does nothing. Before each strike the phone
moves the rod across with the quiet crossing pulse if it has to, so every strike sounds. Measure each phone as in hardware/phone-capabilities.md.</small></div>

<h2>Event log</h2>
<pre id="log"></pre>

<h2>Firmware and Wi-Fi</h2>
<div class="card"><a href="/update">Upload new firmware (.bin)</a> &middot; <a href="/wifi">Wi-Fi settings</a> &middot;
<button onclick="if(confirm('Restart the phone?'))post('/restart')">Restart</button></div>

<script>
let since=0,lvlSet=false;
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
function msg(t){document.getElementById('msg').textContent=t;setTimeout(()=>{document.getElementById('msg').textContent=''},4000)}
function post(u){return fetch(u,{method:'POST'}).then(r=>r.text()).then(msg).catch(e=>msg('error '+e))}
function run(t){post('/run?t='+t)}
function row(k,v){return '<tr><td>'+esc(k)+'</td><td>'+v+'</td></tr>'}
function fmtUp(s){let h=Math.floor(s/3600),m=Math.floor(s%3600/60);return h+' h '+m+' min '+(s%60)+' s'}
function status(){fetch('/status').then(r=>r.json()).then(s=>{
 document.getElementById('build').textContent='Firmware built '+s.build;
 let h='';
 if(s.board){  // rev B board (15 Nov): rotary dial, button, 5 V monitor, bell boost and driver fault
  document.getElementById('keysBtn').textContent='1 Dial';
  h+=row('Hook',s.hook?'<b>lifted</b>':'resting')+row('Dial',(s.offnormal?'<b>off rest</b>':'at rest')+' &middot; pulse contact '+(s.aux?'closed':'open'));
  h+=row('Digits',esc(s.dial||'(none yet)'))+row('Button',s.button?'<b>pressed</b>':'released');
  h+=row('5 V supply',s.v5?(s.v5/1000).toFixed(2)+' V':'(busy)');
  h+=row('Bell driver',(s.bellFault?'<b class="FAIL">FAULT</b>':'ok')+' &middot; boost '+(s.boost?'<b>on</b>':'off'));
 } else {
 h+=row('Hook',s.hook?'<b>lifted</b>':'resting')+row('Aux',s.aux?'pressed':'released');
 h+=row('Keys',esc(s.keys||'(none yet)')+(s.held?' &nbsp;holding <b>'+esc(s.held)+'</b>':''));
 }
 h+=row('Mic',s.mic+' mV p-p, '+s.micdc+' mV DC');
 h+=row('Test mode',s.test?'<b>on</b>':'off')+row('Running',esc(s.job||'nothing'));
 h+=row('Network',esc(s.net)+(s.ssid?' &middot; '+esc(s.ssid):'')+(s.ip?' &middot; '+esc(s.ip):'')+(s.rssi?' &middot; '+s.rssi+' dBm':''));
 h+=row('Uptime',fmtUp(s.up)+' &middot; last reset: '+esc(s.reset));
 h+=row('Memory','heap '+s.heap+' B free, PSRAM '+s.psram+' B free, app '+s.app+' of '+s.slot+' B');
 h+=row('Clock',esc(s.time));
 h+=row('Messages',s.msgs+' stored, '+(s.newmsgs?'<b>'+s.newmsgs+' new</b> (light on)':'none new'));
 h+=row('Bell rod',esc(s.rod));
 h+=row('This phone',esc(s.me||'(nobody)')+(s.online?' &middot; online':' &middot; <b>offline</b>')+(s.webnew?' &middot; <b>'+s.webnew+' in the web inbox</b>':''));
 document.getElementById('st').innerHTML=h;
 if(!lvlSet){document.getElementById('lvl').value=s.level;lvlSet=true}
 let r='';for(const t of s.results){r+=row(t.name,'<span class="'+t.r+'">'+t.r+'</span> '+esc(t.detail)+' <small>'+esc(t.when)+'</small>')}
 document.getElementById('res').innerHTML=r;document.getElementById('runall').textContent=s.runall?'Last run-all: '+s.runall:'';
}).catch(()=>{})}
function log(){fetch('/log?since='+since).then(r=>r.json()).then(j=>{
 if(j.lines.length){const p=document.getElementById('log');const atEnd=p.scrollTop+p.clientHeight>=p.scrollHeight-20;
  p.textContent+=j.lines.join('\n')+'\n';if(p.textContent.length>60000)p.textContent=p.textContent.slice(-40000);if(atEnd)p.scrollTop=p.scrollHeight}
 since=j.next}).catch(()=>{})}
function loadPhone(){fetch('/phone').then(r=>r.json()).then(c=>{const f=document.getElementById('pf');
 for(const [p,k] of [['l','left'],['r','right']]){f[p+'sound'].value=c[k].sound;f[p+'strike'].value=c[k].strike;f[p+'cross'].value=c[k].cross;f[p+'recover'].value=c[k].recover}
 f.settle.value=c.settle;f.beat.value=c.beat;f.swap.checked=c.swap;phoneMe=c.me;fillMe();
 document.getElementById('pinfo').textContent='Ringtone A plays on the '+c.main+' gong. Rod now: '+c.rod+'.'})}
function savePhone(){const f=document.getElementById('pf');
 let q=['me','lsound','lstrike','lcross','lrecover','rsound','rstrike','rcross','rrecover','settle','beat'].map(k=>k+'='+encodeURIComponent(f[k].value)).join('&');
 post('/phone?'+q+'&swap='+(f.swap.checked?1:0)).then(loadPhone)}
let fam=null,phoneMe=2;
function fillMe(){const m=document.getElementById('meSel');if(!fam)return;m.innerHTML=fam.senders.map(s=>'<option value="'+s.i+'">'+esc(s.name)+'</option>').join('')+'<option value="-1">(nobody)</option>';m.value=phoneMe}
function loadSenders(){fetch('/senders').then(r=>r.json()).then(j=>{fam=j;let h='<tr><td><b>Name</b></td><td><b>Ringtone</b></td><td><b>Colour</b></td><td><b>Flash</b></td><td></td></tr>';
 const pats=i=>j.patterns.map((n,k)=>'<option value="'+k+'"'+(k==i?' selected':'')+'>'+esc(n)+'</option>').join('');
 for(const s of j.senders){h+='<tr><td><input name="n'+s.i+'" value="'+esc(s.name)+'" maxlength="23" size="12"></td>'+
  '<td><input name="r'+s.i+'" value="'+esc(s.ring)+'" maxlength="15" size="8" style="font-family:monospace"></td>'+
  '<td><input type="color" name="c'+s.i+'" value="'+s.color+'"></td><td><select name="p'+s.i+'">'+pats(s.pattern)+'</select></td>'+
  '<td><button type="button" onclick="post(\'/ring?s='+s.i+'\')">&#9654;</button></td></tr>'}
 document.getElementById('stab').innerHTML=h;
 const o=j.other;document.getElementById('sother').innerHTML='Anyone else: ringtone '+esc(o.ring)+', '+esc(j.patterns[o.pattern])+
  ' in warm orange <button onclick="post(\'/ring?s=-1\')">&#9654;</button>';
 const sel=document.getElementById('from'),cur=sel.value;sel.innerHTML=j.senders.map(s=>'<option>'+esc(s.name)+'</option>').join('')+'<option>'+esc(o.name)+'</option>';
 if(cur)sel.value=cur;fillMe()})}
function saveSenders(){const f=document.getElementById('sf');let q=[];
 for(let i=0;i<fam.senders.length;i++)for(const k of ['n','r','c','p'])q.push(k+i+'='+encodeURIComponent(f[k+i].value));
 fetch('/senders?'+q.join('&'),{method:'POST'}).then(r=>r.text()).then(t=>{msg(t);loadSenders()})}
// ---- Messages: record (or pick a file) -> telephone band, 16 kHz mono WAV -> POST /message ----
let mrec=null,mchunks=[],mblob=null,mtimer=null;
function mset(t){document.getElementById('mstat').textContent=t}
function setBlob(b){mblob=b;const a=document.getElementById('prev');a.src=URL.createObjectURL(b);a.style.display='';document.getElementById('sendb').disabled=false}
async function recToggle(){const b=document.getElementById('recb');
 if(mrec&&mrec.state=='recording'){mrec.stop();return}
 if(!window.isSecureContext||!navigator.mediaDevices){document.getElementById('micnote').style.display='';return}
 try{const st=await navigator.mediaDevices.getUserMedia({audio:{echoCancellation:true,noiseSuppression:true,autoGainControl:true}});
  mrec=new MediaRecorder(st);mchunks=[];mrec.ondataavailable=e=>mchunks.push(e.data);
  mrec.onstop=()=>{st.getTracks().forEach(t=>t.stop());clearTimeout(mtimer);b.innerHTML='&#9679; Record';setBlob(new Blob(mchunks,{type:mrec.mimeType}));mset('Recorded: listen, then Send.')};
  mrec.start();b.innerHTML='&#9632; Stop';mset('Recording... (2 minutes at most)');mtimer=setTimeout(()=>mrec.state=='recording'&&mrec.stop(),120000)
 }catch(e){mset('Microphone not available: '+e.message);document.getElementById('micnote').style.display=''}}
function pickFile(i){if(i.files[0]){setBlob(i.files[0]);mset('File chosen: listen, then Send.')}}
function wav16(d){const n=d.length,b=new ArrayBuffer(44+2*n),v=new DataView(b);let o=0;
 const s=t=>{for(const c of t)v.setUint8(o++,c.charCodeAt(0))},u32=x=>{v.setUint32(o,x,true);o+=4},u16=x=>{v.setUint16(o,x,true);o+=2};
 s('RIFF');u32(36+2*n);s('WAVE');s('fmt ');u32(16);u16(1);u16(1);u32(16000);u32(32000);u16(2);u16(16);s('data');u32(2*n);
 for(let i=0;i<n;i++){v.setInt16(o,Math.max(-32767,Math.min(32767,Math.round(d[i]*32767))),true);o+=2}return new Blob([b],{type:'audio/wav'})}
function agoSecs(){const v=document.getElementById('ago').value;if(v[0]!='y')return v;const d=new Date();d.setDate(d.getDate()-1);d.setHours(+v.slice(1),0,0,0);return Math.max(0,Math.round((Date.now()-d)/1000))}
async function sendMsg(){if(!mblob)return;mset('Converting...');
 try{const ac=new AudioContext();const src0=await ac.decodeAudioData(await mblob.arrayBuffer());ac.close();
  const secs=Math.min(src0.duration,120),n=Math.ceil(secs*16000),off=new OfflineAudioContext(1,n,16000);
  const src=off.createBufferSource();src.buffer=src0;
  const hp=off.createBiquadFilter();hp.type='highpass';hp.frequency.value=250;
  const lp=off.createBiquadFilter();lp.type='lowpass';lp.frequency.value=3600;
  src.connect(hp).connect(lp).connect(off.destination);src.start();const out=(await off.startRendering()).getChannelData(0);
  let pk=0;for(const x of out)pk=Math.max(pk,Math.abs(x));const g=pk>0?0.7/pk:1;for(let i=0;i<out.length;i++)out[i]*=g;
  const fd=new FormData();fd.append('audio',wav16(out),'message.wav');mset('Sending '+secs.toFixed(1)+' s...');
  const r=await fetch('/message?from='+encodeURIComponent(document.getElementById('from').value)+'&ding='+(document.getElementById('ding').checked?1:0)+'&ago='+agoSecs(),{method:'POST',body:fd});
  mset(await r.text());loadMsgs()
 }catch(e){mset('Failed: '+e.message)}}
function mpost(u){post(u).then(()=>setTimeout(loadMsgs,300))}
function loadMsgs(){fetch('/messages').then(r=>r.json()).then(j=>{let h='';
 for(const m of j.msgs){const t=m.at>1700000000?new Date(m.at*1000).toLocaleString():'time unknown';
  h+='<tr><td>'+(m.new?'<b>NEW</b> ':'')+(m.webnew?'<b style="color:#a50">INBOX</b> ':'')+esc(m.from)+(m.own?' <small>(recorded on this phone)</small>':'')+' <small>'+esc(t)+', '+m.secs+' s</small></td><td>'+
  '<audio controls preload="none" src="/msg?id='+m.id+'" style="height:28px;vertical-align:middle"'+(m.webnew?' onplay="webHeard('+m.id+')"':'')+'></audio> '+
  '<button onclick="mpost(\'/msgplay?id='+m.id+'\')">Play on phone</button>'+
  (m.new?'':'<button onclick="mpost(\'/msgnew?id='+m.id+'\')">Mark new</button>')+
  '<button onclick="if(confirm(\'Delete this message?\'))mpost(\'/msgdel?id='+m.id+'\')">Delete</button></td></tr>'}
 document.getElementById('mlist').innerHTML=h||'<tr><td>No messages yet.</td></tr>';
 document.getElementById('mfree').textContent=Math.round(j.free/1024)+' KB free (about '+Math.round(j.free/32000/60)+' min)'}).catch(()=>{})}
function webHeard(id){fetch('/msgweb?id='+id,{method:'POST'}).then(()=>setTimeout(loadMsgs,500))}
async function toWav16(blob){const ac=new AudioContext();const src0=await ac.decodeAudioData(await blob.arrayBuffer());ac.close();
 const secs=Math.min(src0.duration,120),n=Math.ceil(secs*16000),off=new OfflineAudioContext(1,n,16000);
 const src=off.createBufferSource();src.buffer=src0;const hp=off.createBiquadFilter();hp.type='highpass';hp.frequency.value=250;
 const lp=off.createBiquadFilter();lp.type='lowpass';lp.frequency.value=3600;src.connect(hp).connect(lp).connect(off.destination);src.start();
 const out=(await off.startRendering()).getChannelData(0);let pk=0;for(const x of out)pk=Math.max(pk,Math.abs(x));const g=pk>0?0.7/pk:1;
 for(let i=0;i<out.length;i++)out[i]*=g;return wav16(out)}
function loadPrompts(){fetch('/prompts').then(r=>r.json()).then(j=>{let h='';
 for(const p of j.prompts){h+='<tr><td><code>'+esc(p.key)+'</code> '+esc(p.text)+'</td><td>'+(p.have?
  '<audio controls preload="none" src="/prompt?key='+p.key+'" style="height:28px;vertical-align:middle"></audio> '+p.secs+' s '+
  '<button onclick="post(\'/promptplay?key='+p.key+'\')">Play on phone</button>':'<b>missing</b> ')+
  ' <input type="file" accept="audio/*" id="pf_'+p.key+'" style="width:12em"><button onclick="replacePrompt(\''+p.key+'\')">Replace</button></td></tr>'}
 document.getElementById('ptab').innerHTML=h})}
async function replacePrompt(k){const f=document.getElementById('pf_'+k).files[0];if(!f){msg('Choose a recording first');return}
 try{const fd=new FormData();fd.append('audio',await toWav16(f),k+'.wav');const r=await fetch('/prompt?key='+k,{method:'POST',body:fd});msg(await r.text());loadPrompts()}catch(e){msg('Failed: '+e.message)}}
loadPhone();loadSenders();loadPrompts();status();log();loadMsgs();setInterval(status,1000);setInterval(log,1000);
</script></body></html>)HTML";

static const char UPDATE_HTML[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Spottisphone 01 firmware</title>
<style>body{font-family:system-ui,sans-serif;padding:14px;max-width:600px}progress{width:100%;height:20px}</style></head><body>
<h1>Upload firmware</h1>
<p>Choose the <b>spottisphone.ino.bin</b> file (not the bootloader, partitions or merged bin). The phone restarts when it has finished.</p>
<input type="file" id="f" accept=".bin"> <button onclick="up()">Upload</button>
<p><progress id="p" value="0" max="100"></progress></p><p id="s"></p><p><a href="/">Back</a></p>
<script>
function up(){const f=document.getElementById('f').files[0];if(!f){alert('Pick a .bin file first');return}
 const fd=new FormData();fd.append('firmware',f,f.name);const x=new XMLHttpRequest();
 x.upload.onprogress=e=>{if(e.lengthComputable)document.getElementById('p').value=100*e.loaded/e.total};
 x.onload=()=>{document.getElementById('s').textContent=x.responseText;if(x.status==200)setTimeout(()=>location.href='/',15000)};
 x.onerror=()=>{document.getElementById('s').textContent='Upload failed (connection lost).'};
 x.open('POST','/update');x.send(fd);document.getElementById('s').textContent='Uploading '+f.size+' bytes...'}
</script></body></html>)HTML";
