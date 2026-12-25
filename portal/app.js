const wifiMode=true;
const inFullBrowser=new URLSearchParams(location.search).get('browser')==='1';
const SERVICE='c1a0f001-7e52-4a37-b6a9-465246524e44', CHARACTERISTIC='c1a0f002-7e52-4a37-b6a9-465246524e44';
const $=id=>document.getElementById(id), weather=['Clear skies','Cloudy','Breezy','Rain','Thunderstorm'], habitats=['Meadow','Woodland','Lakeside','Rocky hills','Wildflowers','Fallen logs'], animals=['Deer','Goat','Squirrel','Rabbit','Raven','Magpie','Dove','Bluebird'];
let wifiTimer, wifiBusy=false, wifiErrors=0;
let state={weather:0,land:0,animal:255,action:255,day:.43,story:5,portrait:false}, device,characteristic,mode='offline',lastPacket=0,paused=false,audio;
function parsePacket(v){if(v.byteLength<8||v.getUint8(0)!==1)throw Error('This board uses a different Forest Friends protocol.');const w=v.getUint8(1),land=v.getUint8(2),animal=v.getUint8(3),act=v.getUint8(4);if(w>4||land>5||(animal>7&&animal!==255)||(act>26&&act!==255))throw Error('Invalid forest scene data.');return{weather:w,land,animal,action:act,day:v.getUint8(5)/255,story:v.getUint8(6),portrait:!!(v.getUint8(7)&1)};}
function render(){const live=mode==='live',demo=mode==='demo';$('badge').textContent=live?'● Forest Friends Wi-Fi':demo?'◌ Web forest playing':'◌ Web world · sound off';$('badge').classList.toggle('live',live);$('weather').textContent=weather[state.weather];$('habitat').textContent=habitats[state.land];$('animal').textContent=animals[state.animal]||'Forest life';$('sceneLabel').textContent=demo?'Your living web forest':live?`${habitats[state.land]} · ${state.portrait?'up close':state.day<.25||state.day>.76?'after dark':'a little world, unfolding'}`:'Your living web forest';const mins=Math.floor(state.day*24*60);$('clock').textContent=(live||demo)?`${String(Math.floor(mins/60)).padStart(2,'0')}:${String(mins%60).padStart(2,'0')}`:'';$('preview').hidden=live;$('pause').hidden=mode==='offline';$('pause').textContent=paused?'Resume sound':'Pause sound';document.body.classList.toggle('playing',mode!=='offline'&&!paused);if(!inFullBrowser){$('connect').hidden=true;$('preview').hidden=true;$('pause').hidden=true;}}
function accept(v){state=parsePacket(v);lastPacket=Date.now();mode='live';$('simulation').contentWindow.postMessage({type:'forest-scene',state},location.origin);render();audio?.update();$('status').textContent='Listening over Wi-Fi. Stay on Forest Friends; no internet is needed.';}
class Soundscape{
 constructor(){this.ctx=new(window.AudioContext||window.webkitAudioContext)();this.master=this.ctx.createGain();this.master.gain.value=0;this.master.connect(this.ctx.destination);this.buffer=this.ctx.createBuffer(1,this.ctx.sampleRate*4,this.ctx.sampleRate);const b=this.buffer.getChannelData(0);for(let i=0;i<b.length;i++)b[i]=Math.random()*2-1;
 this.wind=this.noise('lowpass',320);this.rain=this.noise('highpass',1700);this.water=this.noise('bandpass',850);this.water.filter.Q.value=.7;
 const lfo=this.ctx.createOscillator(),mod=this.ctx.createGain();lfo.frequency.value=.13;mod.gain.value=95;lfo.connect(mod);mod.connect(this.wind.filter.frequency);lfo.start();this.nextCall=0;this.nextThunder=0;this.nextCricket=0;this.timer=setInterval(()=>this.tick(),500);}
 noise(type,hz){const source=this.ctx.createBufferSource(),filter=this.ctx.createBiquadFilter(),gain=this.ctx.createGain();source.buffer=this.buffer;source.loop=true;filter.type=type;filter.frequency.value=hz;gain.gain.value=0;source.connect(filter);filter.connect(gain);gain.connect(this.master);source.start();return{source,filter,gain};}
 async resume(){await this.ctx.resume();}
 update(){const t=this.ctx.currentTime,active=mode!=='offline'&&!paused;this.master.gain.setTargetAtTime(active?Number($('volume').value)/100:0,t,.7);const rain=state.weather>=3;this.wind.gain.gain.setTargetAtTime(state.weather===2?.25:state.weather===4?.20:.075,t,1.5);this.rain.gain.gain.setTargetAtTime(rain?(state.weather===4?.17:.10):0,t,1.5);this.water.gain.gain.setTargetAtTime(state.land===2?.12:.008,t,2);}
 tone(start,freq,end,duration,gain=.06,type='sine'){const o=this.ctx.createOscillator(),g=this.ctx.createGain();o.type=type;o.frequency.setValueAtTime(freq,start);o.frequency.exponentialRampToValueAtTime(Math.max(end,30),start+duration);g.gain.setValueAtTime(.0001,start);g.gain.exponentialRampToValueAtTime(gain,start+.02);g.gain.exponentialRampToValueAtTime(.0001,start+duration);o.connect(g);g.connect(this.master);o.start(start);o.stop(start+duration+.05);}
 call(){const t=this.ctx.currentTime,a=state.animal;if(a===6){for(let i=0;i<3;i++)this.tone(t+i*.35,440,350,.3,.08);}else if(a===4){for(let i=0;i<2;i++)this.tone(t+i*.5,460,240,.22,.045,'triangle');}else if(a===5||a===7||a===255){const base=a===5?1900:2800;for(let i=0;i<3;i++)this.tone(t+i*.16,base+Math.random()*600,base*.66,.13,.06);}else if(a===1&&[9,18].includes(state.action)){this.tone(t,260,180,.45,.035,'triangle');}}
 thunder(){const s=this.ctx.createBufferSource(),f=this.ctx.createBiquadFilter(),g=this.ctx.createGain(),t=this.ctx.currentTime;s.buffer=this.buffer;f.type='lowpass';f.frequency.value=160;g.gain.setValueAtTime(.0001,t);g.gain.exponentialRampToValueAtTime(.42,t+.25);g.gain.exponentialRampToValueAtTime(.0001,t+3.4);s.connect(f);f.connect(g);g.connect(this.master);s.start();s.stop(t+3.5);}
 tick(){if(mode==='offline'||paused||this.ctx.state!=='running')return;const t=this.ctx.currentTime,night=state.day<.24||state.day>.77;if(night&&state.weather<3&&t>this.nextCricket){this.nextCricket=t+1.4+Math.random()*2;for(let i=0;i<4;i++)this.tone(t+i*.12,4200,4100,.065,.018);}if(!night&&state.weather!==4&&t>this.nextCall){this.nextCall=t+(state.action===16?2.5:7+Math.random()*12);this.call();}if(state.weather===4&&t>this.nextThunder){this.nextThunder=t+16+Math.random()*22;this.thunder();}}
}
async function startAudio(){audio??=new Soundscape();await audio.resume();}
function disconnect(){mode='offline';lastPacket=0;paused=false;audio?.update();render();$('connect').disabled=false;$('connect').innerHTML='Reconnect & listen <span>↗</span>';clearInterval(wifiTimer);$('status').textContent='Board disconnected. Sound has faded out. Keep Forest Friends nearby and reconnect.';}
async function pollWifi(){
 if(wifiBusy)return;wifiBusy=true;
 const controller=new AbortController(), timeout=setTimeout(()=>controller.abort(),3500);
 try{const response=await fetch('/api/scene',{cache:'no-store',signal:controller.signal});if(!response.ok)throw Error('Scene unavailable');const bytes=await response.arrayBuffer();accept(new DataView(bytes));wifiErrors=0;}
 catch(e){if(++wifiErrors>=3){disconnect();$('status').textContent='Connection lost. Rejoin Forest Friends Wi-Fi and tap Reconnect & listen.';}throw e;}
 finally{clearTimeout(timeout);wifiBusy=false;}
}
$('connect').onclick=async()=>{const button=$('connect');button.disabled=true;
 try{await startAudio();mode='offline';audio.update();paused=false;wifiErrors=0;clearInterval(wifiTimer);await pollWifi();wifiTimer=setInterval(()=>pollWifi().catch(()=>{}),1000);button.innerHTML='Listening over Wi-Fi <span>✓</span>';}
 catch(e){mode='offline';audio?.update();render();$('status').textContent='Could not reach the board. Stay connected to Forest Friends Wi-Fi and try again.';}
 finally{button.disabled=mode==='live';}
};
$('preview').onclick=async()=>{if(mode==='live'){device?.gatt?.disconnect();}try{await startAudio();mode='demo';paused=false;state=simulationState;render();audio.update();$('status').textContent='Your web forest is playing with sound. Click an animal to interact; connect the board to follow its scene.';}catch(e){$('status').textContent=e.message;}};
$('pause').onclick=async()=>{paused=!paused;if(!paused)await startAudio();audio?.update();render();};$('volume').oninput=()=>{$('volumeValue').textContent=$('volume').value+'%';audio?.update();};
setInterval(()=>{if(mode==='live'&&lastPacket&&Date.now()-lastPacket>8000){device?.gatt?.disconnect();disconnect();$('status').textContent='The board stopped updating. Sound is paused; reconnect to continue.';}},2000);
// The iframe runs the actual bone-rig animal world, rather than decorative scenery.
let simulationState=state;
window.addEventListener('message',e=>{
 if(e.source!==$('simulation').contentWindow||e.origin!==location.origin||e.data?.type!=='forest-simulation')return;
 simulationState=e.data.state;
 if(mode!=='live'){state=simulationState;render();audio?.update();}
});
render();

if(inFullBrowser){$('openBrowser').hidden=true;$('portalAddress').hidden=true;$('connect').hidden=false;}
else {$('connect').hidden=true;$('preview').hidden=true;$('status').textContent='Open in your normal browser for sound. If this link stays in the sign-in window, copy the address below.';}
$('copyAddress').onclick=async()=>{try{await navigator.clipboard.writeText('http://192.168.4.1/?browser=1');$('copyStatus').textContent=' Address copied.';}catch(e){const field=document.createElement('textarea');field.value='http://192.168.4.1/?browser=1';document.body.appendChild(field);field.select();const copied=document.execCommand('copy');field.remove();$('copyStatus').textContent=copied?' Address copied.':' Select the address above and copy it.';}};
// Android can explicitly request Chrome from a tap; other systems use a normal new-window link.
if(/Android/i.test(navigator.userAgent)) $('openBrowser').href='intent://192.168.4.1/?browser=1#Intent;scheme=http;package=com.android.chrome;S.browser_fallback_url=http%3A%2F%2F192.168.4.1%2F%3Fbrowser%3D1;end';
