#pragma once
#include <Arduino.h>

// =====================================================================
//  Dashboard: live air data, chart, web pomodoro timer
// =====================================================================
static const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>AirDeck</title>
<style>
:root{--bg:#0a0c12;--card:#171b26;--card2:#232a3a;--text:#eceff5;--muted:#8a92a4;--good:#2ecc71;--warn:#f5a623;--bad:#eb4034;--accent:#00c8be}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.4 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{display:flex;align-items:center;justify-content:space-between;padding:14px 18px;max-width:1000px;margin:auto}
header h1{font-size:20px;margin:0;letter-spacing:.5px}header h1 span{color:var(--accent)}
header a{color:var(--muted);text-decoration:none;border:1px solid var(--card2);padding:6px 12px;border-radius:8px}
main{max-width:1000px;margin:auto;padding:0 14px 30px;display:grid;gap:14px;grid-template-columns:repeat(auto-fit,minmax(300px,1fr))}
.card{background:var(--card);border-radius:16px;padding:16px 18px}
.lbl{color:var(--muted);font-size:13px;text-transform:uppercase;letter-spacing:.8px}
.big{font-size:56px;font-weight:700;line-height:1.1;font-variant-numeric:tabular-nums}
.unit{font-size:16px;color:var(--muted);margin-left:6px;font-weight:400}
.pill{display:inline-block;padding:3px 12px;border-radius:20px;font-size:13px;font-weight:600;color:#0a0c12;background:var(--muted)}
.row{display:flex;justify-content:space-between;align-items:center}
.minis{display:grid;grid-template-columns:repeat(3,1fr);gap:10px;margin-top:14px}
.mini{background:var(--card2);border-radius:12px;padding:10px}.mini b{font-size:24px;display:block;font-variant-numeric:tabular-nums}
.bar{height:6px;border-radius:3px;margin-top:12px;position:relative;background:linear-gradient(90deg,var(--good) 0 37%,var(--warn) 37% 69%,var(--bad) 69%)}
.bar i{position:absolute;top:-5px;width:4px;height:16px;background:var(--text);border-radius:2px;transition:left .6s}
.pomo{display:flex;flex-direction:column;align-items:center}
.ring{position:relative;width:220px;height:220px;margin:8px 0}.ring svg{transform:rotate(-90deg)}
.ring .t{position:absolute;inset:0;display:flex;flex-direction:column;align-items:center;justify-content:center}
.ring .t b{font-size:48px;font-variant-numeric:tabular-nums}
.tabs{display:flex;gap:6px;background:var(--card2);padding:4px;border-radius:12px}
.tabs button{background:none;border:0;color:var(--muted);padding:7px 12px;border-radius:9px;cursor:pointer;font:inherit}
.tabs button.on{background:var(--accent);color:#0a0c12;font-weight:600}
.btns{display:flex;gap:10px;margin-top:6px}
.btn{background:var(--card2);color:var(--text);border:0;border-radius:12px;padding:11px 18px;font:inherit;font-weight:600;cursor:pointer}
.btn.primary{background:var(--accent);color:#0a0c12;min-width:110px}
.dots{display:flex;gap:7px;margin-top:6px}.dots i{width:9px;height:9px;border-radius:50%;background:var(--card2)}.dots i.on{background:var(--accent)}
canvas{width:100%;height:220px;display:block}
.wide{grid-column:1/-1}.muted{color:var(--muted);font-size:13px}
.pr{display:flex;gap:18px;align-items:center;margin-top:12px}.pr svg{transform:rotate(-90deg);flex:none}
.prt{position:relative;width:130px;height:130px}.prt .c{position:absolute;inset:0;display:flex;flex-direction:column;align-items:center;justify-content:center}
.prt .c b{font-size:30px}.ams{display:flex;gap:8px;margin-top:14px}.ams div{flex:1;height:38px;border-radius:9px;display:flex;align-items:center;justify-content:center;font-size:13px;font-weight:600}
.ams .now{outline:2px solid var(--text);outline-offset:2px}.ams .empty{border:1px dashed var(--card2);color:var(--muted);font-weight:400}
</style></head><body>
<header><h1>Air<span>Deck</span></h1><div><span id="clock" class="muted"></span> &nbsp;<a href="/admin">Admin</a></div></header>
<main>
 <section class="card">
  <div class="row"><span class="lbl">CO&#8322;</span><span id="co2pill" class="pill">--</span></div>
  <div class="big"><span id="co2">--</span><span class="unit">ppm</span></div>
  <div class="bar"><i id="co2mark" style="left:0"></i></div>
  <div class="minis">
   <div class="mini"><span class="lbl">Temp</span><b id="temp">--</b></div>
   <div class="mini"><span class="lbl">Humidity</span><b id="hum">--</b></div>
   <div class="mini"><span class="lbl">VOC</span><b id="voc">--</b></div>
  </div>
  <p class="muted" id="airnote"></p>
 </section>

 <section class="card pomo">
  <div class="tabs" id="phases"><button data-p="0">Focus</button><button data-p="1">Short</button><button data-p="2">Long</button></div>
  <div class="ring">
   <svg width="220" height="220"><circle cx="110" cy="110" r="96" stroke="#232a3a" stroke-width="12" fill="none"/>
   <circle id="arc" cx="110" cy="110" r="96" stroke="var(--accent)" stroke-width="12" fill="none" stroke-linecap="round" stroke-dasharray="603" stroke-dashoffset="0"/></svg>
   <div class="t"><b id="ptime">25:00</b><span class="muted" id="pstate">paused</span><div class="dots" id="dots"></div></div>
  </div>
  <div class="btns">
   <button class="btn" onclick="pomo('reset')">Reset</button>
   <button class="btn primary" id="pbtn" onclick="pomo('toggle')">Start</button>
   <button class="btn" onclick="pomo('skip')">Skip</button>
  </div>
  <p class="muted" id="pstats"></p>
 </section>

 <section class="card" id="printer" hidden>
  <div class="row"><span class="lbl">3D printer</span><span id="prpill" class="pill">--</span></div>
  <div id="prname" style="margin-top:6px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis"></div>
  <div class="pr">
   <div class="prt"><svg width="130" height="130"><circle cx="65" cy="65" r="56" stroke="#232a3a" stroke-width="12" fill="none"/>
    <circle id="prarc" cx="65" cy="65" r="56" stroke="var(--accent)" stroke-width="12" fill="none" stroke-dasharray="352" stroke-dashoffset="352"/></svg>
    <div class="c"><b id="prpct">--</b><span class="muted" id="prlayer"></span></div></div>
   <div><span class="lbl">Time left</span><div style="font-size:26px;font-weight:600" id="prleft">--</div>
    <div class="muted" id="preta"></div><div class="muted" id="prspeed"></div></div>
  </div>
  <div class="minis" style="grid-template-columns:1fr 1fr">
   <div class="mini"><span class="lbl">Nozzle</span><b id="prnoz">--</b></div>
   <div class="mini"><span class="lbl">Bed</span><b id="prbed">--</b></div>
  </div>
  <div class="ams" id="prams"></div>
  <p class="muted" id="prmsg"></p>
 </section>

 <section class="card wide">
  <div class="row"><span class="lbl">History (4 h)</span>
   <div class="tabs" id="metrics"><button data-m="co2" class="on">CO&#8322;</button><button data-m="temp">Temp</button><button data-m="hum">Hum</button><button data-m="voc">VOC</button></div></div>
  <canvas id="chart"></canvas>
 </section>
</main>
<script>
const $=id=>document.getElementById(id);
const LV=['var(--muted)','var(--good)','var(--warn)','var(--bad)'],LN=['--','Good','Fair','Poor'];
const ACC=['#00c8be','#408cff','#a06eff','#ff8c28','#ff50a0','#5adc64'];
let S=null,H=null,metric='co2',lastVer=-1,local=null,lastPhase=-1;
const mmss=ms=>{const s=Math.ceil(ms/1000);return String(Math.floor(s/60)).padStart(2,'0')+':'+String(s%60).padStart(2,'0')};
function beep(){try{const a=new AudioContext(),o=a.createOscillator(),g=a.createGain();o.connect(g);g.connect(a.destination);o.frequency.value=880;g.gain.value=.15;o.start();
 [0,.25,.5].forEach(t=>{g.gain.setValueAtTime(.15,a.currentTime+t);g.gain.setValueAtTime(0,a.currentTime+t+.15)});o.stop(a.currentTime+.7)}catch(e){}}
async function state(){
 try{S=await (await fetch('/api/state')).json()}catch(e){return}
 document.documentElement.style.setProperty('--accent',ACC[S.cfg.accent]||ACC[0]);
 const a=S.air,F=S.cfg.fahrenheit;
 $('co2').textContent=a.valid?a.co2:'--';
 $('co2pill').textContent=a.valid?LN[a.co2Level]:(a.ok?'Warming up':'No sensor');
 $('co2pill').style.background=LV[a.co2Level];
 $('co2mark').style.left=Math.min(100,Math.max(0,(a.co2-400)/1600*100))+'%';
 $('temp').textContent=a.valid?(F?a.temp*9/5+32:a.temp).toFixed(1)+'°'+(F?'F':'C'):'--';
 $('hum').textContent=a.valid?a.hum.toFixed(0)+'%':'--';
 $('voc').textContent=a.vocReady?a.voc:'cal';$('voc').style.color=LV[a.vocLevel];
 $('airnote').textContent=a.valid?('Updated '+a.age+' s ago'):'';
 if(S.sys.time)$('clock').textContent=S.sys.time.slice(11,16);
 const p=S.pomo;
 if(lastPhase>=0&&p.phase!==lastPhase&&p.ver!==lastVer&&local&&local.remaining<3000)beep();
 lastPhase=p.phase;lastVer=p.ver;
 local={...p,at:Date.now()};
 document.querySelectorAll('#phases button').forEach(b=>b.classList.toggle('on',+b.dataset.p===p.phase));
 $('dots').innerHTML=Array.from({length:p.cycles},(_,i)=>'<i class="'+(i<p.cycle?'on':'')+'"></i>').join('');
 $('pstats').textContent=p.done+' sessions · '+p.focusMin+' min focused since boot';
 renderPomo();
 renderPrinter(S.printer);
}
const JC={0:'var(--muted)',1:'var(--muted)',2:'var(--accent)',3:'var(--accent)',4:'var(--warn)',5:'var(--good)',6:'var(--bad)'};
let prDone=-1;
function renderPrinter(p){
 const box=$('printer');box.hidden=!p||!p.active;if(box.hidden)return;
 const busy=p.online&&[2,3,4].includes(p.job);
 if(prDone>=0&&prDone!==p.job&&[5,6].includes(p.job)&&[3,4].includes(prDone))beep();
 prDone=p.job;
 $('prpill').textContent=p.online?p.state:'Offline';$('prpill').style.background=p.online?JC[p.job]:'var(--muted)';
 $('prname').textContent=p.valid?(p.name||'-'):p.msg;
 $('prpct').textContent=p.valid?p.pct+'%':'--';$('prlayer').textContent=p.valid?p.layer+' / '+p.layers:'';
 $('prarc').style.strokeDashoffset=352*(1-(busy||p.job===5?p.pct:0)/100);$('prarc').style.stroke=JC[p.job]||'var(--muted)';
 $('prleft').textContent=busy?Math.floor(p.remain/60)+'h '+String(p.remain%60).padStart(2,'0')+'m':'--';
 $('preta').textContent=busy&&p.remain?'Done ~'+new Date(Date.now()+p.remain*60000).toTimeString().slice(0,5):'';
 $('prspeed').textContent=p.valid?p.speed+' speed':'';
 $('prnoz').textContent=p.valid?Math.round(p.nozzle)+'° / '+p.nozzleT:'--';
 $('prbed').textContent=p.valid?Math.round(p.bed)+'° / '+p.bedT:'--';
 $('prams').innerHTML=p.trays.map((t,i)=>{if(!t)return '<div class="empty">empty</div>';
  const c=parseInt(t.color,16),lum=((c>>16)*299+((c>>8)&255)*587+(c&255)*114)/1000;
  return '<div class="'+(i===p.trayNow?'now':'')+'" style="background:#'+t.color+';color:'+(lum>150?'#1e1e1e':'#fff')+'">'+t.type+'</div>'}).join('');
 $('prmsg').textContent=p.error?'Printer error '+p.error.toString(16).toUpperCase():(p.online?'':p.msg);
}
function renderPomo(){
 if(!local)return;
 let rem=local.remaining;if(local.running)rem=Math.max(0,rem-(Date.now()-local.at));
 $('ptime').textContent=mmss(rem);
 $('pstate').textContent=local.running?(local.phase?'break':'focus'):'paused';
 $('pbtn').textContent=local.running?'Pause':'Start';
 $('arc').style.strokeDashoffset=603*(1-rem/local.duration);
 $('arc').style.stroke=local.phase===0?'var(--accent)':local.phase===1?'var(--good)':'#408cff';
 document.title=(local.running?mmss(rem)+' · ':'')+'AirDeck';
}
async function pomo(action,p){
 const b=new URLSearchParams({action});if(p!==undefined)b.append('p',p);
 await fetch('/api/pomo',{method:'POST',body:b});state();
}
document.querySelectorAll('#phases button').forEach(b=>b.onclick=()=>pomo('phase',b.dataset.p));
document.querySelectorAll('#metrics button').forEach(b=>b.onclick=()=>{metric=b.dataset.m;
 document.querySelectorAll('#metrics button').forEach(x=>x.classList.toggle('on',x===b));draw()});
async function hist(){try{H=await (await fetch('/api/history')).json();draw()}catch(e){}}
function draw(){
 const c=$('chart'),dpr=window.devicePixelRatio||1,w=c.clientWidth,h=c.clientHeight;
 c.width=w*dpr;c.height=h*dpr;const g=c.getContext('2d');g.scale(dpr,dpr);g.clearRect(0,0,w,h);
 const css=getComputedStyle(document.documentElement),acc=css.getPropertyValue('--accent').trim();
 g.fillStyle='#8a92a4';g.font='12px system-ui';
 if(!H||H[metric].length<2){g.fillText('Collecting data (one point per minute)...',10,h/2);return}
 let d=H[metric];if(metric==='temp'&&S&&S.cfg.fahrenheit)d=d.map(v=>v*9/5+32);
 let lo=Math.min(...d),hi=Math.max(...d),pad=Math.max((hi-lo)*.1,metric==='co2'?50:1);lo-=pad;hi+=pad;
 const L=40,R=w-8,T=10,B=h-22,X=i=>R-(d.length-1-i)*(R-L)/239,Y=v=>B-(v-lo)/(hi-lo)*(B-T);
 g.strokeStyle='#232a3a';g.lineWidth=1;
 for(let k=0;k<=4;k++){const v=lo+(hi-lo)*k/4,y=Y(v);g.beginPath();g.moveTo(L,y);g.lineTo(R,y);g.stroke();g.fillText(v.toFixed(metric==='temp'?1:0),2,y+4)}
 if(metric==='co2'&&S)[[S.cfg.co2Warn,'#f5a623'],[S.cfg.co2Bad,'#eb4034']].forEach(([v,col])=>{if(v>lo&&v<hi){g.setLineDash([4,4]);g.strokeStyle=col;g.beginPath();g.moveTo(L,Y(v));g.lineTo(R,Y(v));g.stroke();g.setLineDash([])}});
 const gr=g.createLinearGradient(0,T,0,B);gr.addColorStop(0,acc+'66');gr.addColorStop(1,acc+'00');
 g.beginPath();d.forEach((v,i)=>i?g.lineTo(X(i),Y(v)):g.moveTo(X(i),Y(v)));
 g.strokeStyle=acc;g.lineWidth=2;g.stroke();g.lineTo(X(d.length-1),B);g.lineTo(X(0),B);g.fillStyle=gr;g.fill();
 g.fillStyle='#8a92a4';g.fillText('-'+Math.round(d.length*H.interval/60)+' min',L,h-4);g.fillText('now',R-22,h-4);
}
state();hist();setInterval(state,2000);setInterval(hist,60000);setInterval(renderPomo,250);addEventListener('resize',draw);
</script></body></html>)HTML";

// =====================================================================
//  Admin: all settings + maintenance + OTA
// =====================================================================
static const char ADMIN_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>AirDeck admin</title>
<style>
:root{--bg:#0a0c12;--card:#171b26;--card2:#232a3a;--text:#eceff5;--muted:#8a92a4;--accent:#00c8be;--bad:#eb4034}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{display:flex;justify-content:space-between;align-items:center;padding:14px 18px;max-width:900px;margin:auto}
header h1{margin:0;font-size:20px}header a{color:var(--muted);text-decoration:none;border:1px solid var(--card2);padding:6px 12px;border-radius:8px}
main{max-width:900px;margin:auto;padding:0 14px 40px;display:grid;gap:14px;grid-template-columns:repeat(auto-fit,minmax(380px,1fr))}
@media(max-width:420px){main{grid-template-columns:1fr}}
form,.card{background:var(--card);border-radius:16px;padding:16px 18px}
h2{font-size:15px;margin:0 0 12px;color:var(--accent);text-transform:uppercase;letter-spacing:.8px}
label{display:grid;grid-template-columns:1fr 170px;align-items:center;gap:10px;margin:8px 0;color:#c9cedb}
label small{display:block;color:var(--muted);font-size:12px}
input,select{width:100%;background:var(--card2);border:1px solid #2f3749;color:var(--text);border-radius:8px;padding:8px 10px;font:inherit}
input[type=checkbox]{width:22px;height:22px;justify-self:end;accent-color:var(--accent)}
button{background:var(--accent);color:#0a0c12;border:0;border-radius:10px;padding:10px 16px;font:inherit;font-weight:600;cursor:pointer;margin-top:10px}
button.sec{background:var(--card2);color:var(--text)}button.danger{background:var(--bad);color:#fff}
.acts{display:flex;flex-wrap:wrap;gap:8px}.acts button{margin:0}
#toast{position:fixed;left:50%;bottom:20px;transform:translateX(-50%);background:var(--card2);padding:10px 18px;border-radius:10px;opacity:0;transition:.3s;pointer-events:none}
#toast.show{opacity:1}.muted{color:var(--muted);font-size:13px}
progress{width:100%;margin-top:10px}
</style></head><body>
<header><h1>AirDeck admin</h1><a href="/">Dashboard</a></header>
<main>
<form data-s>
 <h2>WiFi &amp; access</h2>
 <label>Network name (SSID)<input name="wifiSsid" maxlength="32"></label>
 <label>WiFi password<small>leave empty to keep</small><input name="wifiPass" type="password" maxlength="64"></label>
 <label>Hostname<small>http://name.local</small><input name="hostname" maxlength="31"></label>
 <label>Admin password<small>user: admin. empty = keep</small><input name="adminPass" type="password" maxlength="32"></label>
 <p class="muted">WiFi / hostname changes restart the device.</p>
 <button>Save</button>
</form>

<form data-s>
 <h2>Time</h2>
 <label>Time zone<select id="tzsel"></select></label>
 <label>POSIX TZ string<input name="tz" maxlength="63"></label>
 <label>NTP server<input name="ntp" maxlength="47"></label>
 <label>24-hour clock<input type="checkbox" name="clock24h"></label>
 <button>Save</button>
</form>

<form data-s>
 <h2>Pomodoro</h2>
 <label>Focus (min)<input type="number" name="pomoWork" min="1" max="120"></label>
 <label>Short break (min)<input type="number" name="pomoShort" min="1" max="60"></label>
 <label>Long break (min)<input type="number" name="pomoLong" min="1" max="90"></label>
 <label>Sessions before long break<input type="number" name="pomoCycles" min="1" max="12"></label>
 <label>Auto-start next phase<input type="checkbox" name="pomoAutoStart"></label>
 <label>Sound on phase change<small>needs buzzer pin</small><input type="checkbox" name="pomoSound"></label>
 <button>Save</button>
</form>

<form data-s>
 <h2>Air quality</h2>
 <label>CO&#8322; fair from (ppm)<input type="number" name="co2Warn" min="400" max="5000"></label>
 <label>CO&#8322; poor from (ppm)<input type="number" name="co2Bad" min="400" max="10000"></label>
 <label>VOC fair from<input type="number" name="vocWarn" min="1" max="300"></label>
 <label>VOC poor from<input type="number" name="vocBad" min="1" max="300"></label>
 <label>Temperature offset (&deg;C)<small>self-heating correction</small><input type="number" step="0.1" name="tempOffset" min="-10" max="10"></label>
 <label>Show Fahrenheit<input type="checkbox" name="useFahrenheit"></label>
 <label>Altitude (m)<small>SCD41 compensation</small><input type="number" name="altitude" min="0" max="3000"></label>
 <label>SCD41 auto self-calibration<small>needs fresh air weekly</small><input type="checkbox" name="scdAsc"></label>
 <label>CO&#8322; alarm<input type="checkbox" name="co2Alarm"></label>
 <button>Save</button>
</form>

<form data-s>
 <h2>Display</h2>
 <label>Brightness (%)<small>needs backlight pin</small><input type="number" name="brightness" min="10" max="100" step="10"></label>
 <label>Screen off after (s)<small>0 = never</small><input type="number" name="screenTimeout" min="0" max="3600"></label>
 <label>Accent colour<select name="accent"><option value="0">Teal</option><option value="1">Blue</option><option value="2">Purple</option><option value="3">Orange</option><option value="4">Pink</option><option value="5">Green</option></select></label>
 <label>Start screen<select name="startScreen"><option value="0">Air</option><option value="1">Focus</option><option value="2">Chart</option><option value="3">Clock</option></select></label>
 <label>Invert colours<input type="checkbox" name="invertColors"></label>
 <label>Flip screen 180&deg;<small>asks for touch calibration</small><input type="checkbox" name="flipScreen"></label>
 <button>Save</button>
</form>

<form data-s>
 <h2>Touch</h2>
 <label>Press force threshold<small>lower = lighter touch</small><input type="number" name="touchThreshold" min="100" max="2000" step="50"></label>
 <label>Release debounce (ms)<input type="number" name="touchDebounce" min="10" max="300"></label>
 <label>Long press (ms)<input type="number" name="longPressMs" min="250" max="3000" step="50"></label>
 <label>Touch click sound<input type="checkbox" name="touchBeep"></label>
 <button>Save</button>
 <button type="button" class="sec" onclick="act('touchcal')">Calibrate on device</button>
</form>

<form data-s>
 <h2>3D printer (Bambu Lab)</h2>
 <p class="muted">Read-only status over your local network. Find the IP and access code on the printer under Settings &rarr; WLAN, and the serial under Settings &rarr; Device. Developer Mode isn't needed.</p>
 <label>Show printer<input type="checkbox" name="bambuOn"></label>
 <label>Printer IP<input name="bambuIp" maxlength="15" placeholder="192.168.1.50"></label>
 <label>Serial number<input name="bambuSerial" maxlength="23" placeholder="01P00C..."></label>
 <label>LAN access code<small>empty = keep current</small><input name="bambuCode" type="password" maxlength="15"></label>
 <p class="muted" id="prstatus"></p>
 <button>Save</button>
</form>

<div class="card">
 <h2>Maintenance</h2>
 <div class="acts">
  <button class="sec" onclick="act('voc')">Re-learn VOC baseline</button>
  <button class="sec" onclick="frc()">Calibrate CO&#8322; (outdoor)</button>
  <button class="sec" onclick="act('pomoreset')">Reset focus cycles</button>
  <button class="sec" onclick="act('restart')">Restart</button>
  <button class="danger" onclick="confirm('Reset all settings to defaults?')&&act('factory')">Factory reset</button>
 </div>
 <p class="muted" id="sys"></p>
</div>

<div class="card">
 <h2>Firmware update</h2>
 <p class="muted">Upload a .bin built by PlatformIO / Arduino (Sketch &rarr; Export compiled binary).</p>
 <input type="file" id="fw" accept=".bin">
 <button onclick="ota()">Upload</button>
 <progress id="prog" value="0" max="100" hidden></progress>
</div>
</main>
<div id="toast"></div>
<script>
const TZ=[["UTC","UTC0"],["London / Dublin","GMT0BST,M3.5.0/1,M10.5.0"],["Central Europe","CET-1CEST,M3.5.0,M10.5.0/3"],["Eastern Europe","EET-2EEST,M3.5.0/3,M10.5.0/4"],
["Dubai","<+04>-4"],["Pakistan","PKT-5"],["India","IST-5:30"],["Singapore","<+08>-8"],["Japan","JST-9"],["Sydney","AEST-10AEDT,M10.1.0,M4.1.0/3"],
["US Eastern","EST5EDT,M3.2.0,M11.1.0"],["US Central","CST6CDT,M3.2.0,M11.1.0"],["US Mountain","MST7MDT,M3.2.0,M11.1.0"],["US Pacific","PST8PDT,M3.2.0,M11.1.0"],["Custom",""]];
const $=id=>document.getElementById(id);
function toast(m){const t=$('toast');t.textContent=m;t.classList.add('show');clearTimeout(t._h);t._h=setTimeout(()=>t.classList.remove('show'),3500)}
const tzsel=$('tzsel');TZ.forEach(([n,v])=>tzsel.add(new Option(n,v)));
tzsel.onchange=()=>{if(tzsel.value)document.querySelector('[name=tz]').value=tzsel.value};
async function load(){
 const s=await (await fetch('/api/settings')).json();
 document.querySelectorAll('form [name]').forEach(el=>{const v=s[el.name];if(v===undefined)return;
  if(el.type==='checkbox')el.checked=!!v;else el.value=v});
 tzsel.value=TZ.some(t=>t[1]===s.tz)?s.tz:'';
 const st=await (await fetch('/api/state')).json();
 $('prstatus').textContent=st.printer.active?('Status: '+(st.printer.online?'connected, '+st.printer.state:st.printer.msg)):'Status: not set up';
 $('sys').textContent='v'+st.sys.ver+' · IP '+st.sys.ip+' · up '+Math.floor(st.sys.uptime/3600)+'h '+Math.floor(st.sys.uptime%3600/60)+'m · free heap '+Math.round(st.sys.heap/1024)+' kB · MQ135 base '+st.air.mqBase;
}
document.querySelectorAll('form[data-s]').forEach(f=>f.onsubmit=async e=>{
 e.preventDefault();const b=new URLSearchParams();
 f.querySelectorAll('[name]').forEach(el=>b.append(el.name,el.type==='checkbox'?(el.checked?'1':'0'):el.value));
 const r=await (await fetch('/api/settings',{method:'POST',body:b})).json();
 toast(r.reboot?'Saved, restarting...':r.changed?'Saved':'No changes');
 f.querySelectorAll('[type=password]').forEach(p=>p.value='');
});
async function act(a,extra){const b=new URLSearchParams({a,...(extra||{})});
 const r=await (await fetch('/api/action',{method:'POST',body:b})).json();toast(r.msg)}
function frc(){const v=prompt('Place the device outdoors (or by an open window) for 3+ minutes, then enter the reference CO2 ppm:','420');if(v)act('frc',{ppm:v})}
function ota(){const f=$('fw').files[0];if(!f)return toast('Choose a .bin file');
 const x=new XMLHttpRequest(),fd=new FormData();fd.append('firmware',f);
 $('prog').hidden=false;x.upload.onprogress=e=>$('prog').value=e.loaded/e.total*100;
 x.onload=()=>{try{toast(JSON.parse(x.responseText).msg)}catch(e){toast('Done')}};
 x.onerror=()=>toast('Upload failed');x.open('POST','/update');x.send(fd)}
load();
</script></body></html>)HTML";
