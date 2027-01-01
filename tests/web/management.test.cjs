// Run the production page's JavaScript with a small DOM/API harness.
// This checks interactions, not browser rendering or radio/GPIO behavior.
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const {join}=require('node:path'),{gunzipSync}=require('node:zlib');
const header = fs.readFileSync(join(__dirname, '../../firmware/piano_glint/src/management_ui.h'), 'utf8');
const pageHeader = header.match(/const uint8_t managementPage\[\][\s\S]*?constexpr size_t managementPageSize[^;]*;/)[0];
const bytes = [...pageHeader.matchAll(/0x([0-9a-f]{2})\b/g)].map(match => parseInt(match[1], 16));
const html = gunzipSync(Buffer.from(bytes)).toString('utf8');
const enBlock = header.match(/const uint8_t managementPageEn\[\][\s\S]*?constexpr size_t managementPageEnSize[^;]*;/)[0];
const enBytes = [...enBlock.matchAll(/0x([0-9a-f]{2})\b/g)].map(match => parseInt(match[1], 16));
const enHtml = gunzipSync(Buffer.from(enBytes)).toString('utf8');
assert(enHtml.includes('data-server-lang="en"'));
assert(enHtml.includes('Presets & pedals'));
const enStatic = enHtml.replace(/<script\b[^>]*>[\s\S]*?<\/script>|<style\b[^>]*>[\s\S]*?<\/style>/gi, '');
assert(!/[\u4e00-\u9fff]/.test(enStatic), 'English management page still has static Chinese');
class Node{
 constructor(tag='div'){this.tag=tag;this.children=[];this.style={};this.dataset={};this.attrs={};this.listeners={};this.className='';this.hidden=false;this.disabled=false;this._value='';this.checked=false;this.parentElement={scrollLeft:0};this.classList={add:c=>{if(!this.className.split(' ').includes(c))this.className+=' '+c;},remove:c=>{this.className=this.className.split(' ').filter(v=>v!==c).join(' ');}};}
 set value(v){this._value=String(v);}get value(){return this._value;}
 append(...items){this.children.push(...items);}appendChild(v){this.append(v);}replaceChildren(...items){this.children=items;}add(v){this.append(v);}
 setAttribute(k,v){this.attrs[k]=v;}getAttribute(k){return this.attrs[k];}removeAttribute(k){delete this.attrs[k];}addEventListener(k,f){this.listeners[k]=f;}
 matches(selector){const m=selector.match(/^\[([\w-]+)\]$/);if(m){const key=m[1].startsWith('data-')?m[1].slice(5).replace(/-([a-z])/g,(_,c)=>c.toUpperCase()):m[1];return this.attrs[m[1]]!==undefined||this.dataset[key]!==undefined;}
  if(selector.startsWith('.'))return this.className.split(' ').includes(selector.slice(1));return this.tag===selector;}
 descendants(){const out=[];const walk=node=>{for(const child of node.children){out.push(child);walk(child);}};walk(this);return out;}
 querySelectorAll(selector){return this.descendants().filter(node=>node.matches(selector));}
 querySelector(selector){return this.querySelectorAll(selector)[0]||null;}
 getBoundingClientRect(){return {left:20,width:250};}
 getContext(){return {clearRect(){},fillRect(){},fillText(){}};}
 checkValidity(){if(this.type!=='number')return !this.required||this.value!=='';const n=Number(this.value);return this.value!==''&&Number.isInteger(n)&&(!this.min||n>=Number(this.min))&&(!this.max||n<=Number(this.max));}
 click(){if(this.onclick)return this.onclick({button:0,preventDefault(){}});}focus(){}
}
const ids={},all=[];
for(const match of html.matchAll(/<([a-z][a-z0-9]*)\b([^>]*\bid="([^"]+)"[^>]*)>/g)){
 assert(!ids[match[3]],'duplicate ID '+match[3]);const node=new Node(match[1]);node.id=match[3];
 for(const a of match[2].matchAll(/([\w-]+)="([^"]*)"/g)){node.attrs[a[1]]=a[2];if(a[1].startsWith('data-'))node.dataset[a[1].slice(5)]=a[2];else node[a[1]]=a[2];}
 if(node.tag==='a')node.textContent=html.slice(match.index+match[0].length).split('</a>')[0];
 node.hidden=/\shidden\b/.test(match[2]);node.required=/\srequired\b/.test(match[2]);node.disabled=/\sdisabled\b/.test(match[2]);ids[node.id]=node;all.push(node);
}
const hexNodes={};for(const id of ['color_a','color_b','color_wrong','background','palette_low','palette_high'])hexNodes[id]=new Node();
const documentListeners={};
const document={hidden:false,addEventListener:(name,fn)=>{documentListeners[name]=fn;},getElementById:id=>{assert(ids[id],'Missing element '+id);return ids[id];},createElement:tag=>{const n=new Node(tag);all.push(n);return n;},createTextNode:text=>String(text),
 querySelectorAll:selector=>selector==='[data-page]'?all.filter(n=>n.dataset.page):selector==='[data-open]'?all.filter(n=>n.dataset.open):selector==='.key.selected'?all.filter(n=>n.className.includes('key ')&&n.className.includes('selected')):[],
 querySelector:selector=>{let m=selector.match(/data-hex="([^"]+)"/);if(m)return hexNodes[m[1]];m=selector.match(/data-note="([^"]+)"/);if(m)return all.find(n=>n.dataset.note==m[1]);return null;}};
assert(html.includes('<body data-transport="usb">'));
// Select states must not reset background-repeat, or the chevron tiles.
const styleText = html.match(/<style[^>]*>([\s\S]*?)<\/style>/)[1];
assert(styleText.includes('background-repeat:no-repeat;background-position:right 10px center;background-size:12px 12px'));
assert(!/select(:disabled|:focus)[^{]*\{[^}]*\bbackground:/.test(styleText), 'select state rule resets background shorthand');
assert(styleText.includes('background-color:var(--inset)') && styleText.includes('background-color:var(--pgl-input-bg-focus)'));
// Canvas page palettes must come from shared CSS tokens rather than a second
// hardcoded table in library.js.
const chartTokens=['--pgl-chart-lane','--pgl-chart-sharp-lane','--pgl-chart-sharp-key',
 '--pgl-chart-light-key','--pgl-chart-guide','--pgl-chart-note','--pgl-chart-played',
 '--pgl-chart-dim','--pgl-chart-grid','--pgl-chart-shade','--pgl-hand-left','--pgl-hand-right'];
for(const name of chartTokens)assert(styleText.includes(name+':'),'missing chart token '+name);
assert(styleText.includes(':root[data-theme="dark"]'));
// Dark walkthrough baseline: every visual token has a night value, and the
// danger crimson stays distinct from the primary CTA in both themes.
const themeCss=fs.readFileSync(join(__dirname,'../../web/shared/theme.css'),'utf8').replace(/\/\*[\s\S]*?\*\//g,'');
const tokenBlock=selector=>{const start=themeCss.indexOf(selector);assert(start>=0,'missing '+selector);
 const open=themeCss.indexOf('{',start),close=themeCss.indexOf('}',open);
 return Object.fromEntries([...themeCss.slice(open+1,close).matchAll(/--pgl-([a-z0-9-]+)\s*:\s*([^;]+);/g)].map(m=>[m[1],m[2].trim()]));};
const lightTokens=tokenBlock(':root'),darkTokens={...lightTokens,...tokenBlock(':root[data-theme="dark"]')};
for(const [name,value] of Object.entries(lightTokens)){
 if(/^(text-|leading-|space-|radius-|control-height|action-height|heading-top|hint-gap|action-gap|section-gap|brand-|sidebar-width|page-|font-)/.test(name))continue;
 assert(darkTokens[name],'dark --pgl-'+name);
}
assert.notEqual(darkTokens['danger'],darkTokens['primary'],'dark danger must not reuse the CTA colour');
assert.notEqual(darkTokens['chart-lane'],lightTokens['chart-lane']);
assert.equal(lightTokens['text-base'],'16px');assert.equal(lightTokens['leading-base'],'1.7');
const librarySource=fs.readFileSync(join(__dirname,'../../web/management/library.js'),'utf8');
assert(librarySource.includes('getPropertyValue(name)') && librarySource.includes('color(\'--pgl-chart-lane\')'));
assert(!/#[0-9a-fA-F]{6}/.test(librarySource),'library.js must not hardcode chart colours');
// Both front ends use the same styled leave-confirmation dialog pattern.
const appSource=fs.readFileSync(join(__dirname,'../../web/control-panel/src/App.vue'),'utf8');
assert(!appSource.includes('window.confirm'),'control panel must not use native confirm()');
assert(appSource.includes('<NModal') && appSource.includes(':negative-text'));
// Destructive actions stay outline + cross mark; only the confirmation dialog
// uses a solid danger fill, in a deep crimson distinct from the CTA vermilion.
assert(styleText.includes('.btn.danger::before') && styleText.includes('linear-gradient(45deg'));
assert(styleText.includes('.confirm-dialog .btn.danger:not(:disabled){background:var(--danger)'));
assert(styleText.includes('--pgl-danger: #9e1b32') || /--pgl-danger:\s*#9e1b32/.test(styleText));
assert(!html.includes('id="lights"') && !html.includes('id="mapping"'),'inline editors must be gone');
assert.equal(ids['nav-lights'].attrs.href,'/lighting');
assert.equal(ids['nav-mapping'].attrs.href,'/calibration');
document.body={dataset:{transport:'usb'}};
const cssVars={};for(const match of styleText.matchAll(/(--pgl-[a-z-]+)\s*:\s*([^;}]+)/g))cssVars[match[1]]=match[2].trim();
document.documentElement={dataset:{theme:'light'},style:{setProperty(k,v){cssVars[k]=v;}},
 getComputedStyle(){return {getPropertyValue:name=>cssVars[name]||''};}};
const defaults={count:176,brightness:32,start:2,reverse:false,color_a:[0,0,255],color_b:[255,96,0],color_wrong:[255,0,0],background:[255,255,255],density:144,note_min:21,note_max:108,offsets:[[55,1],[92,2]],note_map:{},velocity:false,fade_ms:0,adjacent:0,adjacent_level:25,freeplay:false,light_mode:'custom',mode_ms:1000,pulse_radius:10,color_mode:'single',palette_low:[0,128,255],palette_high:[255,32,128],scale_key:0,background_level:25,background_enabled:false,presets:[{name:'夜间',appearance:{}},{name:'三段',appearance:{}}],standby_mode:'disabled',standby_seconds:300,zone_limits:[59,83],zone_colors:[[0,128,255],[0,255,128],[255,96,32]]};
defaults.pixel_order='GRB';
defaults.hand_left_color=[37,174,242];defaults.hand_right_color=[245,166,35];defaults.pulse_flicker=0;
defaults.gradient_stops=[];
defaults.rainbow_flow={enabled:false,speed:100};
defaults.rainbow_palette='spectrum';defaults.rainbow_scale=100;defaults.rainbow_offset=0;defaults.velocity_curve=0;
defaults.standby_brightness=100;
defaults.adjacent_palette={inherit:true,color:[0,128,255]};
defaults.note_density_palette={low:[0,128,255],high:[255,72,32]};
const copy=v=>JSON.parse(JSON.stringify(v));let current=copy(defaults),saved=copy(defaults),timers=new Map(),nextTimer=0,calls=[],deferPreview=null,saveFailure=false,previewFailure=false,dashboardFailure=false;
const state={firmware:'rev34 test',piano:false,piano_ready:false,app:false,app_ready:false,busy:false,queue:0,memory:131072,led_ready:true,errors:0,dropped:0,mtu_piano:23,mtu_app:23,last_error:''};
state.recording={state:'idle',available:false,events:0,seconds:0,reason:'',take:0};
let takeSequence=0;
let deferRecordingDashboard=null;
state.playback={state:'idle',id:'',position_ms:0,duration_ms:0,error:''};
const wifi={state:'idle',ssid:'',saved_ssid:'',saved:false,error:null,ip:'',ap_active:true,ap_ip:'192.168.4.1',ap_closes_in:null};
let wifiScanPolls=0;
const piano={phase:'idle',enabled:true,error:null,pending:null};
const library=[{id:'1',name:'练习曲',size:128}];
const libraryArchive=new Blob([Buffer.from('50474c4d494449310001','hex'),'fixture MIDI'],{type:'application/octet-stream'});
libraryArchive.name='旧设备.pgl';
let restoreLibraryError=null;
let resolveFirmwareUpload, firmwarePreparationFailure=false, firmwareUploadFailure=false;
let delayNextRoll=null;
function measuredRoll(duration,timing,notes=Buffer.alloc(0)){
 const header=Buffer.alloc(12+14*timing.length);
 header.write('PGR3');
 header.writeUInt32LE(duration,4);
 header.writeUInt16LE(480,8);
 header.writeUInt16LE(timing.length,10);
 for(const [index,[tick,tempo,beats,unit]] of timing.entries()){
  const offset=12+index*14;
  header.writeBigUInt64LE(BigInt(tick)*64n,offset);
  header.writeUInt32LE(tempo,offset+8);
  header[offset+12]=beats;header[offset+13]=unit;
 }
 return Buffer.concat([header,notes]);
}
const noteBytes=Buffer.alloc(7*5);
for(const [index,[time,status,note,track]] of [[0,0x90,60,1],[200,0x90,60,2],[458,0x80,60,1],[752,0x80,60,2],[820,0x91,67,2]].entries()){
 const offset=7*index;
 noteBytes.writeUInt32LE(time,offset);noteBytes[offset+4]=status;noteBytes[offset+5]=note;noteBytes[offset+6]=track;
}
const rollBytes=measuredRoll(1262,[[0,500000,1,4],[480,400000,0,4]],noteBytes);
let scenes={selected:'默认场景',groups:[{name:'默认场景',pedal:0,names:[]}],revision:1,max_groups:6,active:''};
const sceneDocument=()=>({version:2,selected:scenes.selected,groups:scenes.groups});
let savedScenes=copy(sceneDocument());
const scenePreviewDirty=()=>JSON.stringify(sceneDocument())!==JSON.stringify(savedScenes);
const configResponse=()=>({config:current,dirty:scenePreviewDirty()||JSON.stringify(current)!==JSON.stringify(saved)});
let ledRecord={pin:48,level:20,states:[
 {id:'boot',color:[255,255,255],mode:'off'},
 {id:'hotspot',color:[0,64,255],mode:'breathe'},
 {id:'connecting',color:[255,160,0],mode:'blink'},
 {id:'connected',color:[0,0,0],mode:'off'},
 {id:'failing',color:[255,0,0],mode:'blink'},
 {id:'piano',color:[0,0,0],mode:'off'},
 {id:'app',color:[160,96,255],mode:'steady'},
 {id:'recording',color:[255,128,0],mode:'breathe'},
 {id:'playing',color:[0,192,255],mode:'breathe'},
 {id:'save',color:[255,255,255],mode:'blink'},
 {id:'update',color:[0,96,255],mode:'breathe'}]};
const fetch=async(path,options={})=>{let value=typeof options.body==='string'?JSON.parse(options.body):options.body??null;calls.push({path,value,options});let result={};
 if(options.method==='POST')assert.equal(options.headers['X-PGL-Token'],'test-session');
 if(path==='/api/session')result={token:'test-session'};
 else if(path==='/api/config')result=configResponse();
 else if(path==='/api/backup')result={version:2,config:current,scenes:sceneDocument()};
 else if(path==='/api/import'){
  if(value.version!==2)return {ok:false,json:async()=>({error:'不支持的备份版本'})};
  current=copy(value.config);
  scenes={...scenes,selected:value.scenes.selected,groups:copy(value.scenes.groups),revision:scenes.revision+1,active:''};
  result=configResponse();
 }
 else if(path==='/api/status')result=state;
 else if(path==='/api/device/led'){
  if(!options.method)result=ledRecord;
  else if(value.test)result={test:true};
  else {ledRecord=value;result=value;}
 }
 else if(path==='/api/device/led')result=value.test?{test:true}:{pin:value.pin,level:value.level};
 else if(path==='/api/firmware/prepare'){
  if(firmwarePreparationFailure)return {ok:false,json:async()=>({error:'请先停止练琴、录音和曲目播放'})};
  result={ticket:'test-update',expires_ms:45000};
 }
 else if(path==='/api/firmware/upload'){
  assert.equal(options.headers['X-PGL-OTA-Ticket'],'test-update');
  await new Promise(resolve=>{resolveFirmwareUpload=resolve;});
  if(firmwareUploadFailure)return {ok:false,json:async()=>({error:'设备未通过固件校验'})};
  result={restarting:true};
 }
 else if(path==='/api/dashboard'){
  if(dashboardFailure)throw Error('network lost');
  result={device:state,wifi,piano};
  if(deferRecordingDashboard){result=copy(result);const wait=deferRecordingDashboard;deferRecordingDashboard=null;await wait();}
 }
 else if(path==='/api/wifi/status')result=wifi;
 else if(path==='/api/piano/status')result=piano;
 else if(path==='/api/preview'){if(previewFailure)return {ok:false,json:async()=>({error:'请先停止练琴'})};Object.assign(current,value);result=copy(configResponse());if(deferPreview){const resume=deferPreview;deferPreview=null;await resume();}}
 else if(path==='/api/presets/store'){current.presets=current.presets.filter(row=>row.name!==value.name).concat(value);result={config:current,dirty:true};}
 else if(path==='/api/presets/delete'){current.presets=current.presets.filter(row=>row.name!==value.name);result={config:current,dirty:true};}
 else if(path==='/api/reset'){current=copy(defaults);result=configResponse();}
 else if(path==='/api/save'){if(saveFailure)return {ok:false,json:async()=>({error:'保存失败'})};saved=copy(current);savedScenes=copy(sceneDocument());result=configResponse();}
 else if(path==='/api/revert'){
  current=copy(saved);
  scenes={...scenes,selected:savedScenes.selected,groups:copy(savedScenes.groups),revision:scenes.revision+1,active:''};
  result=configResponse();
 }
 else if(path==='/api/test'&&typeof value.layout==='boolean'){
  state.layout_preview=value.layout;result={layout_preview:state.layout_preview};
 }
 else if(path==='/api/test'&&typeof value.palette==='boolean'){
  state.palette_preview=value.palette;result={palette_preview:state.palette_preview};
 }
 else if(path==='/api/test'||path==='/api/control/clear')result={cleared:true};
 else if(path==='/api/control/stop-sound')result={requested:true};
 else if(path==='/api/wifi/scan')result=++wifiScanPolls===1?{pending:true}:{networks:[{ssid:'<img src=x onerror=evil()>',rssi:-45,secure:true}]};
 else if(path==='/api/record/start'){state.recording={...state.recording,state:'recording',events:0,seconds:0,reason:'',take:++takeSequence};result=state.recording;}
 else if(path==='/api/record/stop'){state.recording={...state.recording,state:'idle',available:true,events:4,seconds:1,reason:'stopped'};library.push({id:'2',name:'录音 2',size:26});result=state.recording;}
 else if(path==='/api/record/discard'){
  if(state.recording.state!=='idle'&&value.take!==state.recording.take)return {ok:false,json:async()=>({error:'录音已切换'})};
  state.recording={...state.recording,state:'idle',events:0,seconds:0,reason:'discarded'};result=state.recording;
 }
 else if(path==='/api/record/download')return {ok:true,blob:async()=>new Blob(['MThd'],{type:'audio/midi'})};
 else if(path==='/api/library/list')result={items:library,free_bytes:734003};
 else if(path==='/api/library/backup')return {ok:true,blob:async()=>libraryArchive};
 else if(path==='/api/library/restore'){
  if(restoreLibraryError)throw restoreLibraryError;
  library.push({id:'4',name:'恢复的曲目',size:128});
  result={imported:1};
 }
 else if(path==='/api/library/upload'){library.push({id:'3',name:decodeURIComponent(options.headers['X-PGL-Name']).replace(/\.mid$/i,''),size:value.size});}
 else if(path==='/api/library/play'||path==='/api/library/follow'){result=state.playback={state:'playing',
  mode:value.rhythm?'rhythm':path.endsWith('/follow')?'follow':'play',id:value.id,position_ms:0,duration_ms:1262,
  window_start_ms:value.loop?.start_ms??0,window_end_ms:value.loop?.end_ms??1262,track:value.track,channel:value.channel,
  backing:!!value.backing,hands:value.hands,restart_pedal:value.restart_pedal,
  rhythm:value.rhythm?{on_time:2,early:1,late:0,missed:3}:undefined,
  metronome:value.metronome?{cycle:1,clock_ms:2000,beats:[[2350,true],[2850,false]]}:undefined,
  speed_percent:value.speed_percent||100,loop:!!value.loop,preview_next:!!value.preview_next,error:''};}
 else if(path==='/api/library/restart'){
  assert.equal(value.id,state.playback.id);
  state.playback.position_ms=state.playback.window_start_ms;
  result=state.playback;
 }
 else if(path==='/api/library/stop'){
  state.playback.state='stopped';
  if(state.playback.mode==='rhythm')state.playback.review_id=7;
  result=state.playback;
 }
 else if(path==='/api/library/review'){
  assert.equal(value.review_id,7);
  result={start_ms:500,end_ms:900,truncated:false,issues:[[625,60,'wrong'],[625,64,'missed'],[625,64,'missed'],[820,67,'missed']],
   timing_truncated:true,timing:[[710,60,-52],[820,67,34]]};
 }
 else if(path==='/api/library/practice'){library.find(row=>row.id===value.id).practice=copy(value.practice);}
 else if(path==='/api/library/presets'){
  const song=library.find(row=>row.id===value.id);
  song.presets??=[];
  if(value.name){
   const index=song.presets.findIndex(preset=>preset.name===value.name);
   const preset={name:value.name,settings:copy(value.settings)};
   if(index<0)song.presets.push(preset);
   else {assert.equal(value.replace,true);song.presets[index]=preset;}
  }
  if(value.remove)song.presets=song.presets.filter(preset=>preset.name!==value.remove);
  result={presets:song.presets};
 }
 else if(path==='/api/library/rename'){library.find(row=>row.id===value.id).name=value.name;}
 else if(path==='/api/library/delete'){library.splice(library.findIndex(row=>row.id===value.id),1);}
 else if(path==='/api/library/preview'){
  if(delayNextRoll){const delay=delayNextRoll;delayNextRoll=null;await delay;}
  return {ok:true,blob:async()=>new Blob([rollBytes])};
 }
 else if(path==='/api/library/download')return {ok:true,blob:async()=>new Blob(['MThd'],{type:'audio/midi'})};
 else if(path==='/api/scenes'){
  if(options.method==='POST'){
   if(value.revision!==scenes.revision)return {ok:false,json:async()=>({error:'场景组已在其他页面更新'})};
   scenes={...scenes,...value,revision:scenes.revision+1,active:''};
   savedScenes=copy(sceneDocument());
  }
  result={...scenes,dirty:scenePreviewDirty()};
 }
 else if(path==='/api/scenes/next'){scenes.active=scenes.groups.find(group=>group.name===scenes.selected).names[0];result={...scenes,dirty:scenePreviewDirty()};}
 else if(path==='/api/midi-monitor')result={events:[{source:'piano',ms:480,status:0x90,data1:60,data2:81}],lost:0};
 else if(path.startsWith('/api/piano/'))result={...piano,pending:path.split('/').pop()};
 else throw Error('Unexpected API '+path);
 return {ok:true,json:async()=>copy(result)};
};
const downloads=[],confirmMessages=[];
let confirmDecision=true;
const windowListeners={},frames=new Map(),navigations=[];
let clock=0,nextFrame=0;
const playedClicks=[];
class TestAudio {
 constructor(){this.state='running';}
 get currentTime(){return clock/1000;}
 createOscillator(){
  return {frequency:{},connect(){},disconnect(){},
   start(at){this.at=at;playedClicks.push(this);},stop(at){if(at===undefined)this.cancelled=true;}};
 }
 createGain(){return {connect(){},disconnect(){},gain:{setValueAtTime(){},exponentialRampToValueAtTime(){}}};}
}
let currentUpload;
class TestUpload {
 constructor(){this.upload={};this.headers={};}
 open(method,path){this.method=method;this.path=path;}
 setRequestHeader(name,value){this.headers[name]=value;}
 send(file){
  currentUpload=this;
  fetch(this.path,{method:this.method,headers:this.headers,body:file}).then(async response=>{
   this.status=response.ok?200:400;
   this.response=await response.json();
   this.onload();
  });
 }
}
const location={hash:'',replace(url){navigations.push(['replace',url]);}};
const context=vm.createContext({document,XMLHttpRequest:TestUpload,TextEncoder,performance:{now:()=>clock},
 requestAnimationFrame:f=>{frames.set(++nextFrame,f);return nextFrame;},cancelAnimationFrame:id=>frames.delete(id),IntersectionObserver:class{observe(){}},window:{AudioContext:TestAudio,addEventListener(name,fn){windowListeners[name]=fn;},confirm(message){confirmMessages.push(message);return confirmDecision;}},history:{pushState(_state,_unused,hash){location.hash=hash;}},location,fetch,AbortController,console,Blob,URL:{createObjectURL:blob=>{downloads.push(blob);return 'blob:test';},revokeObjectURL(){}},Option:function(text,value){const n=new Node('option');n.textContent=text;n.value=value;return n;},setTimeout:(f,ms)=>{timers.set(++nextTimer,{f,ms});return nextTimer;},clearTimeout:id=>timers.delete(id)});
const pageScript=[...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(match=>match[1]).find(script=>script.includes('let config=null'));
assert(pageScript,'page script missing');
vm.runInContext(pageScript,context);
const settle=async()=>{await vm.runInContext('queue',context);await new Promise(setImmediate);};
const input=(id,value)=>{ids[id].value=value;ids[id].listeners.input();};
const debounce=()=>{for(const [id,timer] of [...timers])if(timer.ms===300){timers.delete(id);timer.f();}};
function promptsOnLeave(){
 let prevented=false;
 windowListeners.beforeunload({preventDefault(){prevented=true;}});
 return prevented;
}
(async()=>{
 await settle();
 await vm.runInContext('status()',context);
 {
  assert.equal(ids['nav-scenes'].attrs['aria-current'],'page');
  ids['nav-device'].click();
  assert.equal(location.hash,'#device');
  assert.equal(ids['nav-device'].attrs['aria-current'],'page');
  assert.equal(ids.scenes.hidden,true);
  location.hash='#scenes';
  windowListeners.hashchange();
  assert.equal(ids['nav-device'].attrs['aria-current'],undefined);
  assert.equal(ids.scenes.hidden,false);
  location.hash='#mapping';
  windowListeners.hashchange();
  assert.deepEqual(navigations.at(-1),['replace','/calibration']);
  location.hash='#scenes';
 }

 assert.equal(ids.link.textContent,'钢琴未连接');
 state.piano_ready=true;
 state.piano_name='Roland Digital Piano';
 await vm.runInContext('status()',context);
 assert.equal(ids.link.textContent,'Roland Digital Piano · USB');
 const idlePlayback=state.playback;
 state.playback={id:'1',state:'playing',mode:'rhythm',position_ms:1200,duration_ms:6000,
  metronome:{cycle:1,clock_ms:2000,beats:[[2350,true]]}};
 vm.runInContext('enableLibraryClicks(false)',context);
 deferRecordingDashboard=async()=>{clock+=200;};
 await vm.runInContext('status()',context);
 assert.equal(playedClicks.at(-1).at,0.45,'a 200 ms round trip compensates the beat by 100 ms');
 dashboardFailure=true;
 await vm.runInContext('status()',context);
 assert.equal(ids.link.textContent,'钢琴状态未知');
 assert.match(ids.libraryPlayback.textContent,/离线/);
 assert.equal(ids.libraryPlaybackTime.hidden,true);
 assert.equal(playedClicks.at(-1).cancelled,true);
 assert.equal(timers.get(vm.runInContext('statusTimer',context)).ms,4000);
 state.playback=idlePlayback;
 dashboardFailure=false;
 state.piano_ready=false;
 await vm.runInContext('status()',context);
 assert.equal(ids.link.textContent,'钢琴未连接');
 {
  for(const [preset,low,high,brightness] of [
   [0,[39,93,255],[255,157,54],48],
   [1,[99,182,255],[213,140,255],18],
   [2,[255,190,99],[90,198,173],36]
  ]){
   ids.presets.children[preset].click();debounce();await settle();
   assert.equal(current.color_mode,'gradient');
   assert.deepEqual(current.palette_low,low);assert.deepEqual(current.palette_high,high);
   assert.equal(current.brightness,brightness);
   assert.equal(ids.presets.children[preset].attrs['aria-pressed'],'true');
  }
  ids.testPreset.click();await settle();
  assert.deepEqual(calls.at(-1).value,{palette:true});
  assert.equal(ids.testPreset.textContent,'关闭配色预览');
  await vm.runInContext('status()',context);
  assert.equal(ids.testPreset.textContent,'关闭配色预览');
  ids.testPreset.click();await settle();
  assert.deepEqual(calls.at(-1).value,{palette:false});
  assert.equal(ids.testPreset.textContent,'试亮配色');
 }
 assert.equal(ids.storePreset.disabled,true);
 ids.presetName.value='晚间';ids.presetName.oninput();
 assert.equal(ids.storePreset.disabled,false);
 ids.presetName.value='夜间';ids.presetName.oninput();
 assert.equal(ids.storePreset.textContent,'覆盖同名预设');
 ids.presetName.value='';ids.presetName.oninput();
 assert.equal(ids.practice.hidden,true);
 vm.runInContext("notice('测试完成')",context);
 const noticeId=vm.runInContext('noticeTimer',context);
 const expiration=timers.get(noticeId);
 assert.equal(expiration?.ms,3000,'clean feedback should expire');
 timers.delete(noticeId);expiration.f();
 dashboardFailure=false;await vm.runInContext('status()',context);
 {
  piano.phase='ready';await vm.runInContext('status()',context);
  Object.assign(state,{busy:true,piano_endpoint_ready:true,usb_queue_peak:57,usb_wait_max_ms:12,
    ble_queue_peak:4,ble_wait_max_ms:2,usb_queue_drop:1,ble_queue_drop:2,led_queue_drop:3,
    usb_send_fail:0,ble_send_fail:0,led_send_fail:1,usb_release_drop:0,ble_release_drop:1,usb_recoveries:1});
  await vm.runInContext('status()',context);
  assert.match(html, /<div class="actions">\s*<button[^>]*id="diagnostics"[^>]*>[^<]*<\/button>\s*<button[^>]*id="stopSound"/);
  state.busy=false;await vm.runInContext('status()',context);
 }
 state.piano_ready=true;state.app=true;state.app_ready=false;
 vm.runInContext('renderStatus('+JSON.stringify(state)+')',context);
 {
  assert.equal(ids.appReady.textContent,'连接中');
  state.app_ready=true;
  vm.runInContext('renderStatus('+JSON.stringify(state)+')',context);
  assert.equal(ids.appReady.textContent,'已就绪');
 }
 ids['nav-connections'].click();assert.equal(ids.connections.hidden,false);assert.equal(ids.practice.hidden,true);
 {
  assert.equal(ids.pianoScan,undefined);
  assert.equal(ids.wifiSettings.open,true);
  piano.phase='ready';await vm.runInContext('status()',context);
  assert.equal(ids.pianoState.textContent,'已就绪');
  assert.equal(ids.usbConnectionHelp.hidden,true);
  assert.equal(ids.pianoPause.disabled,false);assert.equal(ids.pianoRetry.disabled,true);
  assert.equal(ids.pianoPause.hidden,false);assert.equal(ids.pianoRetry.hidden,true);
  ids.pianoPause.click();await settle();assert(calls.some(c=>c.path==='/api/piano/pause'));
  Object.assign(state,{busy:true,piano_endpoint_ready:true,usb_queue_peak:57,usb_wait_max_ms:12,
    ble_queue_peak:4,ble_wait_max_ms:2,usb_queue_drop:1,ble_queue_drop:2,led_queue_drop:3,
    usb_send_fail:0,ble_send_fail:0,led_send_fail:1,usb_release_drop:0,ble_release_drop:1,usb_recoveries:1});
  await vm.runInContext('status()',context);
  assert.match(html, /<div class="actions">\s*<button[^>]*id="diagnostics"[^>]*>[^<]*<\/button>\s*<button[^>]*id="stopSound"/);
  assert.equal(ids.stopSound.disabled,false);
  assert.equal(ids.usbQueueStats.textContent,'57 条 · 12 ms');assert.equal(ids.flowDrops.textContent,'1 / 2 / 3');
  await ids.stopSound.click();
  assert.equal(calls.at(-1).path,'/api/control/stop-sound');
  state.busy=false;await vm.runInContext('status()',context);
 }
 ids.wifiScan.click();
 {await new Promise(setImmediate);debounce();}
 await settle();assert.equal(ids.wifiNetworks.children[1].value,'<img src=x onerror=evil()>');assert.equal(ids.wifiNetworks.children[1].textContent.includes('<img'),true);
 assert(wifiScanPolls>=2);
 {
  assert.equal(ids.libraryPanel.hidden,false);
  ids['nav-practice'].click();
  const file=new Blob(['MThd']);
  file.name='测试曲.mid';
  ids.libraryFile.files=[file];
  ids.libraryFile.onchange();
  await settle();
  const upload=calls.find(call=>call.path==='/api/library/upload');
  assert.equal(upload.value,file);
  assert.equal(upload.options.headers['Content-Type'],'application/octet-stream');
  assert.equal(upload.options.headers['X-PGL-Name'],encodeURIComponent(file.name));
  assert(ids.librarySelect.children.some(option=>option.textContent.includes('测试曲')));
  assert.deepEqual(ids.librarySelect.children.slice(1).map(option=>option.value),['3','1']);
  ids.librarySort.value='oldest';ids.librarySort.onchange();
  assert.deepEqual(ids.librarySelect.children.slice(1).map(option=>option.value),['1','3']);
  ids.librarySearch.value='找不到';ids.librarySearch.oninput();
  assert.equal(ids.librarySelect.disabled,true);
  assert.match(ids.libraryStorage.textContent,/\/ 2 首曲目/);
  assert.match(ids.libraryPlayback.textContent,/修改搜索词/);
  ids.librarySearch.value='';ids.librarySearch.oninput();
 }
 {
  const sceneReads=calls.filter(c=>c.path==='/api/scenes').length;
  ids['nav-scenes'].click();await settle();
  assert(calls.filter(c=>c.path==='/api/scenes').length>sceneReads);
  assert.equal(ids.sceneTrigger.value,'press');
  assert.equal(ids.sceneTriggerField.hidden,true);
  ids.scenePedal.value='64';ids.scenePedal.onchange();
  assert.equal(ids.sceneTriggerField.hidden,false);
  ids.sceneSlot1.value='夜间';ids.sceneSlot1.onchange();
  assert.equal(promptsOnLeave(),true,'unsubmitted pedal scene edits still require confirmation');
  await ids.sceneSave.click();await settle();
  assert.equal(promptsOnLeave(),false,'saved pedal scenes do not require confirmation');
  assert(confirmMessages.at(-1).includes('延音踏板'),'enable sustain mapping only after confirmation');
  assert.deepEqual(scenes.groups,[{name:'默认场景',pedal:64,names:['夜间'],trigger:'press'}]);
  ids.sceneNext.click();await settle();
  assert(ids.sceneStatus.textContent.includes('夜间'));
  ids.sceneAdd.click();
  ids.sceneGroupName.value='录音';ids.sceneGroupName.oninput();
  ids.scenePedal.value='66';ids.scenePedal.onchange();
  ids.sceneTrigger.value='release';ids.sceneTrigger.onchange();
  ids.sceneSlot1.value='三段';ids.sceneSlot1.onchange();
  await ids.sceneSave.click();await settle();
  assert.equal(scenes.selected,'录音');
  assert.deepEqual(scenes.groups[0],{name:'默认场景',pedal:64,names:['夜间'],trigger:'press'});
  assert.deepEqual(scenes.groups[1],{name:'录音',pedal:66,names:['三段'],trigger:'release'});
  assert(ids.sceneStatus.textContent.includes('抬起'));
  ids.sceneGroup.value='默认场景';await ids.sceneGroup.onchange();await settle();
  assert.equal(scenes.selected,'默认场景');
  assert.equal(ids.sceneSlot1.value,'夜间');
  assert.equal(ids.sceneTrigger.value,'press');
  ids.sceneGroupName.value='旧名草稿';ids.sceneGroupName.oninput();
  scenes.revision++;
  await vm.runInContext('readScenes()',context);
  await ids.sceneSave.click();await settle();
  assert(ids.message.textContent.includes('其他页面'));
  assert.equal(ids.sceneGroupName.value,'旧名草稿');
  ids.sceneRevert.click();
  assert.equal(ids.sceneGroupName.value,'默认场景');
  await ids.sceneDelete.click();await settle();
  assert.equal(scenes.selected,'录音');
  assert.deepEqual(scenes.groups,[{name:'录音',pedal:66,names:['三段'],trigger:'release'}]);
  assert.equal(ids.sceneTrigger.value,'release');
  assert.equal(calls.filter(({path})=>path==='/api/midi-monitor').length,0);
  ids['nav-device'].click();await settle();
  assert.equal(calls.filter(({path})=>path==='/api/midi-monitor').length,0);
  ids.monitorEnabled.checked=true;ids.monitorEnabled.onchange();await settle();
  assert.equal(calls.filter(({path})=>path==='/api/midi-monitor').length,1);
  assert.equal(ids.monitorEvents.children[0].children[0].textContent,'钢琴');
  assert([...timers.values()].some(timer=>timer.ms===800));
  document.hidden=true;documentListeners.visibilitychange();
  assert(![...timers.values()].some(timer=>timer.ms===800),'no polling while hidden');
  document.hidden=false;documentListeners.visibilitychange();await settle();
  assert.equal(calls.filter(({path})=>path==='/api/midi-monitor').length,2);
  ids['nav-practice'].click();await settle();
  assert(![...timers.values()].some(timer=>timer.ms===800),'no polling on other panels');
 }
 {
 {
  assert(ids.recordDiscard,'the recorder must offer a discard action');
  assert.equal(ids.recordDiscard.hidden,true);
  ids.recordStart.click();await settle();
  assert.equal(ids.recordDiscard.hidden,false);
  assert.equal(ids.recordDiscard.disabled,false);
  const beforeCancel=calls.length,prompts=confirmMessages.length;
  confirmDecision=false;
  await ids.recordDiscard.click();await settle();
  confirmDecision=true;
  assert.equal(confirmMessages.length,prompts+1);
  assert.equal(calls.length,beforeCancel,'cancel must keep recording without contacting the device');
  assert.equal(ids.recordDiscard.hidden,false);


  ids.recordStart.click();await settle();
  state.recording={...state.recording,state:'pending',reason:'disconnected',seconds:2,events:3};
  state.piano_ready=false;
  state.app_ready=false;
  await vm.runInContext('status()',context);
  assert.equal(ids.recordDiscard.hidden,false);
  assert.equal(ids.recordDiscard.disabled,false);
  await ids.recordDiscard.click();await settle();
  assert.equal(calls.at(-1).path,'/api/record/discard');
  assert.equal(ids.recordStart.disabled,true);
  assert.deepEqual(library.map(song=>song.id),['1','3']);
  ids.recordDownload.click();await settle();
  assert.equal(calls.at(-1).path,'/api/record/download');
  state.piano_ready=true;
  await vm.runInContext('status()',context);
  assert.equal(ids.recordStart.disabled,false);
  state.piano_ready=false;
  state.app_ready=true;
  await vm.runInContext('status()',context);
  assert.equal(ids.recordStart.disabled,false);
 }
 }
 {
 {
  ids['nav-device'].click();await settle();
  const priorDownloads=downloads.length;
  ids.libraryBackupExport?.click();await settle();
  assert.equal(downloads.length,priorDownloads+1,'whole library export starts a file download');
  const exported=calls.findLast(call=>call.path==='/api/library/backup');
  assert.equal(exported.options.method,'POST');
  assert.deepEqual(exported.value,{});
  assert.equal(downloads.at(-1),libraryArchive);
  assert.equal(all.findLast(node=>node.tag==='a').download,'pianoglint-library.pgl');

  const selectArchive=async file=>{
   ids.libraryRestoreFile.files=[file];
   await ids.libraryRestoreFile.onchange();
   await settle();
  };
  const restoreCalls=()=>calls.filter(call=>call.path==='/api/library/restore');
  const invalid=new Blob(['invalid piano backup']);invalid.name='invalid.pgl';
  await selectArchive(invalid);
  assert.match(ids.libraryBackupStatus.textContent,/无效|格式/);
  const empty=new Blob(['PGLMIDI1',new Uint8Array(2)]);empty.name='empty.pgl';
  await selectArchive(empty);
  assert.match(ids.libraryBackupStatus.textContent,/没有曲目/);
  confirmDecision=false;
  await selectArchive(libraryArchive);
  assert.match(confirmMessages.at(-1),/旧设备\.pgl.*1 首曲目/);
  assert.equal(restoreCalls().length,0,'invalid, empty and canceled backups stay on the browser');

  confirmDecision=true;
  restoreLibraryError=Object.assign(Error('timeout'),{name:'AbortError'});
  await selectArchive(libraryArchive);
  assert.match(ids.libraryBackupStatus.textContent,/超时/);
  restoreLibraryError=null;
  const beforeRestore=calls.length;
  await selectArchive(libraryArchive);
  const uploaded=restoreCalls().at(-1);
  assert.equal(uploaded.options.method,'POST');
  assert.equal(uploaded.options.headers['Content-Type'],'application/octet-stream');
  assert.equal(uploaded.value,libraryArchive);
  assert(calls.slice(beforeRestore).some(call=>call.path==='/api/library/list'),'restoring refreshes the live library');
  assert.match(ids.libraryBackupStatus.textContent,/恢复 1 首/);
  assert(ids.librarySelect.children.some(option=>option.value==='4'));
 }
 }
 {
  ids['nav-connections'].click();
  assert.equal(ids.practiceFreeplay.checked,current.freeplay);
  const previous=current.freeplay;
  ids.practiceFreeplay.checked=!previous;
  previewFailure=true;
  await ids.practiceFreeplay.onchange();
  assert.equal(ids.practiceFreeplay.checked,previous);
  assert.equal(ids.practiceLampStatus.dataset.state,'error');
  previewFailure=false;
  ids.practiceFreeplay.checked=!previous;
  await ids.practiceFreeplay.onchange();
  assert.equal(current.freeplay,!previous);
  assert.equal(ids.settingsActions.hidden,false);
  saveFailure=true;
  await ids.settingsSave.click();
  assert.equal(ids.settingsActions.hidden,false);
  assert.match(ids.message.textContent,/保存失败/);
  saveFailure=false;
  await ids.settingsSave.click();
  assert.equal(saved.freeplay,!previous);
  assert.equal(ids.settingsActions.hidden,true);

  vm.runInContext("renderWifiStatus({state:'connected',ssid:'HomeNet',saved_ssid:'HomeNet',saved:true,error:null,ip:'192.168.20.229',ap_active:false,ap_ip:'192.168.4.1',mdns:'pianoglint.local'})",context);
  assert.equal(ids.wifiHostRow.hidden,false);
  assert.equal(ids.wifiHostLink.textContent,'pianoglint.local');
  assert.equal(ids.wifiQr.hidden,false);
  assert.match(ids.wifiQrImage.innerHTML,/^<svg /);
  assert.equal(ids.wifiQrImage.attrs['aria-label'],'http://192.168.20.229/');
  vm.runInContext("renderWifiStatus({state:'connected',ssid:'HomeNet',saved:true,error:null,ip:'192.168.20.229',ap_active:false,mdns:''})",context);
  assert.equal(ids.wifiHostRow.hidden,true);

  ids['nav-device'].click();
  await ids.reset.click();
  assert.equal(current.freeplay,defaults.freeplay);
  assert.equal(ids.settingsActions.hidden,false);
  confirmDecision=false;
  await ids.settingsRevert.click();
  assert.equal(ids.settingsActions.hidden,false);
  confirmDecision=true;
  await ids.settingsRevert.click();
  assert.deepEqual(current,saved);
  assert.equal(ids.settingsActions.hidden,true);

  const backupConfig={...saved,brightness:91};
  const backupScenes={version:2,selected:'导入场景',groups:[{name:'导入场景',pedal:0,names:[]}]};
  ids.file.files=[new Blob([JSON.stringify({version:2,config:backupConfig,scenes:backupScenes})])];
  await ids.file.onchange();
  assert.equal(ids.settingsActions.hidden,false);
  assert.equal(current.brightness,91);
  assert.equal(scenes.selected,'导入场景');
  await ids.settingsSave.click();
  assert.equal(saved.brightness,91);
  assert.deepEqual(savedScenes,backupScenes);
  assert.equal(ids.settingsActions.hidden,true);
 }
 {
  state.firmware='20261123.001';
  state.firmware_max_bytes=2000000;
  await vm.runInContext('status()',context);await settle();
  assert.equal(ids.firmwareCurrentVersion.textContent,'当前 20261123.001');
  state.slot='app1';
  await vm.runInContext('status()',context);await settle();
  assert.equal(ids.firmwareCurrentVersion.textContent,'当前 20261123.001 · 运行槽 B');
  state.slot='app0';
  await vm.runInContext('status()',context);await settle();
  assert.equal(ids.firmwareCurrentVersion.textContent,'当前 20261123.001 · 运行槽 A');
  delete state.slot;
  await vm.runInContext('status()',context);await settle();
  assert.equal(ids.firmwareCurrentVersion.textContent,'当前 20261123.001');
  assert.equal(ids.firmwareSelectStep.attrs['aria-current'],'step');
  assert.equal(ids.firmwareChooseFile.disabled,false);
  assert.equal(ids.firmwareInstall.disabled,true);
  let pickerOpened=false;
  ids.firmwareFile.onclick=()=>{pickerOpened=true;};
  ids.firmwareChooseFile.click();
  assert.equal(pickerOpened,true);
  const wrong=new Blob(['invalid']);wrong.name='settings.json';
  ids.firmwareFile.files=[wrong];ids.firmwareFile.onchange();
  assert.equal(ids.firmwareInstall.disabled,true);
  assert.equal(ids.firmwareStatus.dataset.state,'error');
  const image=new Blob(['firmware']);image.name='piano_glint-20261123.002.bin';
  ids.firmwareFile.files=[image];ids.firmwareFile.onchange();
  assert.equal(ids.firmwareChooseFile.textContent,'更换文件');
  assert.match(ids.firmwareFileInfo.textContent,/piano_glint-20261123\.002\.bin/);
  assert.match(ids.firmwareFileInfo.textContent,/待安装版本 20261123\.002/);
  assert.equal(ids.firmwareInstallStep.attrs['aria-current'],'step');
  state.firmware_max_bytes=0;
  await vm.runInContext('status()',context);
  assert.equal(ids.firmwareInstall.disabled,true);
  assert.match(ids.firmwareStatus.textContent,/没有可用的更新分区/);
  state.firmware_max_bytes=2000000;
  await vm.runInContext('status()',context);
  const previousCalls=calls.length;
  confirmDecision=false;
  await ids.firmwareInstall.click();
  assert.match(confirmMessages.at(-1),/piano_glint-20261123\.002\.bin/);
  assert.equal(calls.length,previousCalls,'Cancel leaves the device untouched');
  assert.equal(ids.firmwareChooseFile.disabled,false);
  confirmDecision=true;
  firmwarePreparationFailure=true;
  await ids.firmwareInstall.click();
  assert.match(ids.firmwareStatus.textContent,/请先停止练琴/);
  assert.equal(ids.firmwareChooseFile.disabled,false);
  firmwarePreparationFailure=false;
  firmwareUploadFailure=true;
  const failedInstall=ids.firmwareInstall.click();await settle();
  resolveFirmwareUpload();
  await failedInstall;
  assert.equal(ids.firmwareStatus.dataset.state,'error');
  assert.match(ids.firmwareStatus.textContent,/未通过固件校验/);
  assert.equal(ids.firmwareChooseFile.disabled,false);
  assert.equal(promptsOnLeave(),false);
  firmwareUploadFailure=false;
  const installation=ids.firmwareInstall.click();await settle();
  assert.equal(ids.firmwareInstallStep.attrs['aria-current'],'step');
  assert.equal(ids.firmwareChooseFile.disabled,true);
  assert.equal(ids.firmwareInstall.disabled,true);
  assert.equal(calls.findLast(call=>call.path==='/api/firmware/prepare').value.size,image.size);
  assert.equal(calls.findLast(call=>call.path==='/api/firmware/upload').value,image);
  assert.equal(ids.firmwareTransfer.hidden,false);
  currentUpload.upload.onprogress({lengthComputable:true,loaded:75,total:100});
  assert.equal(ids.firmwarePercent.textContent,'75%');
  currentUpload.upload.onload();
  assert.match(ids.firmwareStatus.textContent,/等待设备完成写入和校验/);
  assert.equal(promptsOnLeave(),true);
  resolveFirmwareUpload();
  await installation;
  assert.equal(ids.firmwareTransfer.hidden,true);
  assert.match(ids.firmwareStatus.textContent,/设备正在重启/);
 }
 // Onboard status LED: the palette loads from the device, edits apply at once
 // (debounced), the live chip mirrors the active state and Test flashes it.
 vm.runInContext("syncOnboardLed()",context);
 await settle();
 assert.equal(ids.ledPin.value,'48');
 assert.equal(ids.ledLevel.value,'20');
 assert.equal(ids.ledColorFailing.value,'#ff0000');
 assert.equal(ids.ledModeFailing.value,'blink');
 ids.ledModeFailing.value='steady';
 ids.ledModeFailing.onchange();
 await vm.runInContext("applyOnboardLed()",context);
 assert.equal(calls.at(-1).path,'/api/device/led');
 assert.equal(calls.at(-1).value.pin,48);
 assert.deepEqual(calls.at(-1).value.states.map(row=>row.mode),['off','breathe','blink','off','steady','off','steady','breathe','breathe','blink','breathe']);
 ids.ledPin.value='custom';
 ids.ledPin.onchange();
 assert.equal(ids.ledPinCustom.hidden,false);
 ids.ledPinCustom.value='39';
 await vm.runInContext("applyOnboardLed()",context);
 assert.equal(calls.at(-1).value.pin,39);
 vm.runInContext("lastState={led_state:'failing',led_top:'failing'};renderLedNow()",context);
 assert.equal(ids.ledNow.hidden,false);
 assert.equal(ids.ledNowText.textContent,'网络连不上');
 assert(!ids.ledNowDot.className.includes('hollow'));
 assert.match(ids.ledNow.title,/正在显示/);
 vm.runInContext("lastState={led_state:'',led_top:'piano'};renderLedNow()",context);
 assert.equal(ids.ledNowText.textContent,'钢琴就绪');
 assert(ids.ledNowDot.className.includes('hollow'),'dark LED names the state that is holding it dark');
 assert.match(ids.ledNow.title,/显示方式为关闭/);
 vm.runInContext("lastState={led_state:'',led_top:''};renderLedNow()",context);
 assert.equal(ids.ledNowText.textContent,'空闲');
 assert(ids.ledNowDot.className.includes('hollow'));
 await ids.ledTest.onclick();
 assert.deepEqual(calls.at(-1).value,{test:true});
 assert.match(ids.message.textContent,/已开始试亮/);
 // First-run checklist derives every step from the device snapshot. The
 // harness builds nodes by ID, so attach the production checklist rows.
 const steps=[...html.matchAll(/<li data-step="(\w+)"([^>]*)>/g)].map(([,step,attrs])=>{
  const li=new Node('li');li.dataset.step=step;
  if(/\bdata-optional="true"/.test(attrs))li.dataset.optional='true';
  const mark=new Node('span');mark.className='startup-mark';
  const badge=new Node('span');badge.className='startup-badge';
  li.append(mark,badge);ids.startupSteps.appendChild(li);return li;
 });
 ids.startupGuide.appendChild(ids.startupSteps);
 assert.equal(steps.length,4);
 vm.runInContext("config.note_map={};lastState={...lastState,piano_ready:false,led_ready:false,settings_source:'defaults'};backendDirty=false;renderStartupGuide()",context);
 assert.equal(steps[0].dataset.state,'todo');
 assert.equal(steps[0].getAttribute('aria-current'),'step');
 assert.equal(steps[2].dataset.state,'optional');
 assert.match(ids.startupSummary.textContent,/0\s*\/\s*3/);
 vm.runInContext("config.note_map={60:10};lastState={...lastState,piano_ready:true,led_ready:true,settings_source:'saved'};backendDirty=false;renderStartupGuide()",context);
 assert.equal(steps[0].dataset.state,'done');
 assert.equal(steps[2].dataset.state,'done');
 assert.equal(steps[3].dataset.state,'done');
 assert.equal(ids.startupGuide.hidden,false);
 assert(!/待完成/.test(steps.map(row=>row.querySelector('.startup-badge').textContent).join('')));
 // Performance mode keeps follow setup, charts and loop tools behind one
 // collapsed disclosure; the English page translates its title too.
 assert(html.includes('id="practiceDetails"'));
 assert(!/<details[^>]*id="practiceDetails"[^>]*\bopen\b/.test(html));
 assert(enHtml.includes('Practice settings and note preview'));
 // Disabled reasons are one condition -> message catalogue, shared by tooltips,
 // accessible descriptions and the visible guidance line.
 const reasonKeys=vm.runInContext('Object.keys(DISABLED_REASONS).sort().join(",")',context);
 assert.equal(reasonKeys,'busy,cannotMark,cannotPoint,noLeds,noPiano,noSong,offline,playing');
 vm.runInContext("setDisabled('libraryChoose',true,'busy')",context);
 assert.equal(ids.libraryChoose.disabled,true);
 assert.equal(ids.libraryChoose.dataset.disabledReason,'设备正在处理中，请稍候。');
 assert.equal(ids.libraryChoose.getAttribute('title'),'设备正在处理中，请稍候。');
 assert.equal(ids.libraryChoose.getAttribute('aria-description'),'设备正在处理中，请稍候。');
 vm.runInContext("setDisabled('libraryChoose',false,'busy')",context);
 assert.equal(ids.libraryChoose.disabled,false);
 assert.equal(ids.libraryChoose.dataset.disabledReason,undefined);
 assert.equal(ids.libraryChoose.getAttribute('aria-description'),undefined);
 // Canvas charts get a text summary and time-labelled point controls.
 vm.runInContext("document.getElementById('practice').hidden=false;libraryItems=[{id:'1',name:'练习曲',practice:{}}];librarySelection='1';document.getElementById('librarySelect').value='1';libraryRoll={id:'1',data:{duration:1262,notes:[[60,0,500],[67,820,400]],measures:null}};renderLibraryRoll(selectedSong(),false)",context);
 assert.equal(ids.libraryRollSummary.hidden,false);
 assert.match(ids.libraryRollSummary.textContent,/音符图：时长 0:01\.262，2 个音符，音域 C4–G4/);
 assert.match(ids.libraryRollNotes.getAttribute('aria-description'),/2 个音符/);
 assert.match(ids.libraryRollSetA.getAttribute('aria-label'),/设为 A 点/);
 assert.equal(vm.runInContext("translateString('音符图：时长 0:01.262，2 个音符，音域 C4–G4')",context),'Note chart: duration 0:01.262, 2 notes, range C4–G4');
 vm.runInContext("setLanguage('zh')",context);
 // The primary disabled control carries the canonical reason from the map.
 vm.runInContext("lastState={...lastState,piano_ready:false};renderLibrary()",context);
 assert.equal(ids.libraryPlay.dataset.disabledReason,'连接 USB 钢琴后即可播放或跟弹。');
 console.log('Web interaction checks passed');
})().catch(error=>{console.error(error);process.exitCode=1;});
