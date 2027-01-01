let libraryItems=null,libraryRead=null,libraryPending=false,libraryRevision=0,playback=null;
let librarySelection='',libraryMatches=0,libraryFreeBytes=0;
const defaultPreviewBrightness=30,previewBrightnessKey='pianoglint.previewBrightness';
try{
 const saved=Number(localStorage.getItem(previewBrightnessKey));
 if(Number.isInteger(saved)&&saved>=5&&saved<=50)$('libraryPreviewBrightness').value=String(saved);
}catch{}
$('libraryPreviewBrightness').oninput=()=>{
 const level=$('libraryPreviewBrightness').value;
 setText('libraryPreviewBrightnessValue',level+'%');
 try{localStorage.setItem(previewBrightnessKey,level);}catch{}
};
$('libraryPreviewNext').onchange=()=>renderLibrary();
const beatVisualKey='pianoglint.beatVisual';
try{
 if(localStorage.getItem(beatVisualKey)==='0')$('libraryBeatVisual').checked=false;
}catch{}
$('libraryBeatVisual').onchange=()=>{
 try{localStorage.setItem(beatVisualKey,$('libraryBeatVisual').checked?'1':'0');}catch{}
};
let libraryPresetDraft=null,libraryPresetChoices=null;
let libraryRoll=null,libraryRollReading=false,libraryReview=null;
let libraryPartsFor=null,waterfallVisible=false,waterfallFrame=0,playbackReceivedAt=0;
let clickAudio=null,clickEnabled=false,clickEachRound=false,clickCycle=null,lastClickAt=null;
const scheduledClicks=new Set();
function clearLibraryClicks(){
 for(const click of scheduledClicks)click.stop();
 scheduledClicks.clear();
 clickCycle=lastClickAt=null;
}
function stopLibraryClicks(){
 clickEnabled=clickEachRound=false;
 clearLibraryClicks();
}
function enableLibraryClicks(everyRound){
 const Audio=window.AudioContext||window.webkitAudioContext;
 if(!Audio)return;
 try{
  clickAudio ||= new Audio();
  clickEnabled=true;
  clickEachRound=everyRound;
  if(clickAudio.state!=='running')clickAudio.resume().catch(()=>{});
 }catch{}
}
function syncLibraryClicks(snapshot,networkMs){
 if(snapshot?.state!=='playing'){
  stopLibraryClicks();
  return;
 }
 const metronome=snapshot.metronome;
 if(!clickEnabled||!metronome||document.hidden){
  clearLibraryClicks();
  return;
 }
 if(clickAudio.state!=='running')return;
 if(clickCycle!==metronome.cycle){
  clearLibraryClicks();
  clickCycle=metronome.cycle;
 }
 for(const [at,accent] of metronome.beats){
  if(lastClickAt!==null&&((at-lastClickAt)|0)<=0)continue;
  lastClickAt=at;
  const ahead=((at-metronome.clock_ms)|0)-networkMs;
  if(ahead < -35)continue;
  const when=clickAudio.currentTime+Math.max(0.003,ahead/1000);
  const click=clickAudio.createOscillator(),volume=clickAudio.createGain();
  click.frequency.value=accent?1320:880;
  volume.gain.setValueAtTime(accent ? .24 : .13,when);
  volume.gain.exponentialRampToValueAtTime(.001,when+.038);
  click.connect(volume);
  volume.connect(clickAudio.destination);
  click.onended=()=>{
   click.disconnect();
   volume.disconnect();
   scheduledClicks.delete(click);
  };
  scheduledClicks.add(click);
  click.start(when);
  click.stop(when+.04);
 }
}
function setLibraryPlayback(snapshot,networkMs=0){
 playback=snapshot;
 if(!snapshot?.review_id)libraryReview=null;
 playbackReceivedAt=performance.now();
 syncLibraryClicks(snapshot,networkMs);
}
const songNames=new Intl.Collator('zh-CN',{numeric:true,sensitivity:'base'});
const kib=bytes=>Math.round(bytes/1024)+' KiB';

function selectedSong(){return libraryItems?.find(song=>song.id===$('librarySelect').value);}
const defaultPractice={speed_percent:100,loop:false,start_ms:0,end_ms:0};
function fillPractice(settings=defaultPractice){
 const speed=$('librarySpeed');
 const values=[...new Set([25,50,75,90,100,125,150,200,settings.speed_percent])].sort((a,b)=>a-b);
 speed.replaceChildren(...values.map(value=>new Option(value+'%'+(value===100?t(' · 原速'):''),String(value))));
 speed.value=String(settings.speed_percent);
 $('libraryLoop').checked=settings.loop;
 $('libraryLoopStart').value=String(settings.start_ms/1000);
 $('libraryLoopEnd').value=settings.end_ms?String(settings.end_ms/1000):'';
}
function readPracticeForm(){
 const startInput=$('libraryLoopStart'),endInput=$('libraryLoopEnd');
 const start=Math.round(Number(startInput.value)*1000),hasEnd=endInput.value!=='';
 const end=hasEnd?Math.round(Number(endInput.value)*1000):0;
 const speed=Number($('librarySpeed').value||100);
 const invalidStart=startInput.validity?.badInput||!Number.isSafeInteger(start)||start<0||start>1800000;
 const invalidEnd=endInput.validity?.badInput||(hasEnd&&(!Number.isSafeInteger(end)||end<=start||end>1800000));
 if(invalidStart||invalidEnd||!Number.isInteger(speed)||speed<25||speed>200)return null;
 return {speed_percent:speed,loop:$('libraryLoop').checked,start_ms:start,end_ms:end};
}
function samePractice(first,second=defaultPractice){
 return !!first&&Object.keys(defaultPractice).every(key=>first[key]===second[key]);
}
function selectedPracticePreset(){
 return libraryPresetDraft?.items?.find(preset=>preset.name===$('libraryPresetSelect').value);
}
function readLibraryPresets(id){
 const draft={id,items:null,error:false};
 libraryPresetDraft=draft;
 return api(endpoints.libraryPresets,{id}).then(({presets})=>{
  if(libraryPresetDraft===draft)draft.items=presets;
 }).catch(()=>{draft.error=true;}).finally(()=>renderLibrary());
}
function renderLibraryPresets(song,unavailable,writing){
 if(libraryPresetDraft&&libraryPresetDraft.id!==song?.id){
  libraryPresetDraft=null;
  $('libraryPresetName').value='';
  $('libraryPresetSelect').value='';
 }
 if(song&&$('libraryPracticeOptions').open&&!libraryPresetDraft&&!unavailable)readLibraryPresets(song.id);
 const draft=libraryPresetDraft,items=draft?.items;
 const select=$('libraryPresetSelect'),name=$('libraryPresetName');
 const placeholder=!song?t('请选择曲目'):draft?.error?t('无法读取练习预设'):!items?t('正在读取练习预设'):
  items.length?t('选择预设'):t('暂无练习预设');
 if(libraryPresetChoices?.items!==items||libraryPresetChoices?.placeholder!==placeholder){
  const keep=select.value;
  libraryPresetChoices={items,placeholder};
  select.replaceChildren(new Option(placeholder,''),...(items||[]).map(preset=>new Option(preset.name,preset.name)));
  select.value=items?.some(preset=>preset.name===keep)?keep:'';
 }
 const chosen=selectedPracticePreset();
 const hasPart=chosen&&(chosen.settings.track!==undefined||chosen.settings.channel!==undefined||chosen.settings.hands);
 select.disabled=writing||!items?.length;
 $('libraryPresetApply').disabled=select.disabled||!chosen||Boolean(hasPart&&
  (libraryRoll?.id!==song?.id||!libraryRoll.data));
 $('libraryPresetDelete').disabled=select.disabled||!chosen;
 $('libraryPresetRetry').hidden=!draft?.error;
 $('libraryPresetRetry').disabled=unavailable;
 name.disabled=writing||!items;
 $('libraryPresetSave').disabled=name.disabled||!name.value.trim();
}
function readLibraryFollowControls(){
 const left=$('libraryLeftHand').value,right=$('libraryRightHand').value;
 const controls={},pedal=Number($('libraryRestartPedal').value||0);
 if(left||right){
  if(!left||!right||left===right||(Number(left)<32)!==(Number(right)<32))return null;
  controls.hands=[Number(left),Number(right)];
 }
 if(pedal)controls.restart_pedal=pedal;
 return controls;
}
function readLibraryPresetForm(){
 const playback=readPracticeForm();
 const controls=readLibraryFollowControls();
 if(!playback||!controls)return null;
 const rhythm=$('libraryFollowMode').value==='rhythm',part=$('libraryPart').value;
 const settings={...playback,...controls,rhythm,backing:!!(part&&$('libraryBacking').checked),
  preview_next:$('libraryPreviewNext').checked,metronome:$('libraryMetronome').checked,
  count_in:Number($('libraryCountIn').value||1)};
 if(part){
  const [kind,index]=part.split(':');
  if(kind==='track'||kind==='channel')settings[kind]=Number(index);
 }
 return settings;
}
$('libraryPresetSelect').onchange=$('libraryPresetName').oninput=renderLibrary;
$('libraryPracticeOptions').addEventListener('toggle',renderLibrary);
$('libraryPresetRetry').onclick=()=>{
 const song=selectedSong();
 if(song&&!$('libraryPresetRetry').disabled){readLibraryPresets(song.id);renderLibrary();}
};
$('libraryPresetApply').onclick=()=>{
 const preset=selectedPracticePreset();
 if(!preset||$('libraryPresetApply').disabled)return;
 const settings=preset.settings;
 const part=settings.track!==undefined?'track:'+settings.track:
  settings.channel!==undefined?'channel:'+settings.channel:'';
 const partSelect=$('libraryPart');
 if(part&&![...partSelect.children].some(option=>option.value===part)){
  notice(t('当前曲目没有预设的声部。'),true);
  return;
 }
 if(settings.hands?.some(value=>![...$('libraryLeftHand').children].some(option=>option.value===String(value)))){
  notice(t('当前曲目没有预设的左右手声部。'),true);
  return;
 }
 fillPractice(settings);
 $('libraryFollowMode').value=settings.rhythm?'rhythm':'wait';
 partSelect.value=part;
 $('libraryBacking').checked=settings.backing;
 $('libraryPreviewNext').checked=settings.preview_next;
 $('libraryMetronome').checked=settings.metronome;
 $('libraryCountIn').value=String(settings.count_in);
 $('libraryLeftHand').value=String(settings.hands?.[0]??'');
 $('libraryRightHand').value=String(settings.hands?.[1]??'');
 $('libraryRestartPedal').value=String(settings.restart_pedal??0);
 $('libraryPresetName').value=preset.name;
 renderLibrary();
 notice(t('已应用「')+preset.name+'」。');
};
function renderLibraryChoices(){
 if(!libraryItems)return;
 const keyword=$('librarySearch').value.trim().normalize('NFKC').toLowerCase();
 const items=libraryItems.filter(song=>song.name.normalize('NFKC').toLowerCase().includes(keyword));
 const order=$('librarySort').value;
 items.sort((first,second)=>{
  if(order==='oldest')return Number(first.id)-Number(second.id);
  const recent=Number(second.id)-Number(first.id);
  if(order==='name')return songNames.compare(first.name,second.name)||recent;
  if(order==='name-desc')return songNames.compare(second.name,first.name)||recent;
  return recent;
 });
 const select=$('librarySelect');
 const placeholder=items.length?t('选择一首曲目'):libraryItems.length?t('没有匹配的曲目'):t('暂无曲目');
 select.replaceChildren(new Option(placeholder,''));
 for(const song of items)select.add(new Option(song.name+' · '+Math.max(1,Math.ceil(song.size/1024))+' KiB',song.id));
 select.value=items.some(song=>song.id===librarySelection)?librarySelection:'';
 libraryMatches=items.length;
 const count=keyword?items.length+' / '+libraryItems.length:libraryItems.length;
 setText('libraryStorage',count+t(' 首曲目 · 可用空间 ')+kib(libraryFreeBytes));
}
function playbackTime(ms){
 const seconds=Math.max(0,Math.floor(ms/1000));
 return Math.floor(seconds/60)+':'+String(seconds%60).padStart(2,'0');
}
function timingAtOrBefore(points,key,value){
 let first=0,last=points.length;
 while(first+1<last){
  const mid=Math.floor((first+last)/2);
  if(points[mid][key]<=value)first=mid;
  else last=mid;
 }
 return points[first];
}
function decodeLibraryMeasures(data,count,division,duration){
 const points=[],meters=[],scale=division*64000;
 let elapsed=0;
 for(let i=0;i<count;i++){
  const offset=12+i*14;
  const tick=data.getUint32(offset,true)+data.getUint32(offset+4,true)*0x100000000;
  const tempo=data.getUint32(offset+8,true),beats=data.getUint8(offset+12),unit=data.getUint8(offset+13);
  const prev=points.at(-1);
  if(!Number.isSafeInteger(tick)||tick%64||!tempo||tempo>0xffffff||
     !unit||unit>64||(unit&(unit-1))||(prev?tick<=prev.tick:tick!==0||!beats))throw Error(t('曲目节拍数据无效'));
  if(prev)elapsed+=(tick-prev.tick)*prev.tempo;
  if(elapsed>=(duration+1)*scale)throw Error(t('曲目节拍数据无效'));
  points.push({tick,elapsed,tempo});
  if(beats){
   const meter=meters.at(-1);
   const number=meter?meter.number+Math.ceil((tick-meter.tick)/meter.length):1;
   meters.push({tick,number,length:division*256/unit*beats,beats,unit});
  }
 }
 if(!duration)return null;
 function numberAt(ms){
  // MIDI event times are floored to milliseconds. Use the end of that same
  // millisecond so a downbeat lands in the same measure as its note event.
  const elapsed=(Math.min(duration-1,ms)+1)*scale-1;
  const point=timingAtOrBefore(points,'elapsed',elapsed);
  const tick=point.tick+Math.floor((elapsed-point.elapsed)/point.tempo);
  const meter=timingAtOrBefore(meters,'tick',tick);
  return meter.number+Math.floor((tick-meter.tick)/meter.length);
 }
 const total=numberAt(duration-1);
 function startOf(number){
  if(number>total)return duration;
  const meter=timingAtOrBefore(meters,'number',number);
  const tick=meter.tick+(number-meter.number)*meter.length;
  const point=timingAtOrBefore(points,'tick',tick);
  return Math.floor((point.elapsed+(tick-point.tick)*point.tempo)/scale);
 }
 function tickAt(ms){
  const elapsed=(Math.min(duration-1,ms)+1)*scale-1;
  const point=timingAtOrBefore(points,'elapsed',elapsed);
  return point.tick+Math.floor((elapsed-point.elapsed)/point.tempo);
 }
 function startOfTick(number){
  if(number>total)return tickAt(duration);
  const meter=timingAtOrBefore(meters,'number',number);
  return meter.tick+(number-meter.number)*meter.length;
 }
 function meterOf(number){
  return timingAtOrBefore(meters,'number',number);
 }
 return {total,numberAt,startOf,tickAt,startOfTick,meterOf,division,bpm:Math.round(60000000/points[0].tempo)};
}
function decodeLibraryRoll(buffer){
 const data=new DataView(buffer),size=data.byteLength;
 if(size<8)throw Error(t('曲目预览数据无效'));
 const version=data.getUint32(0),eventSize=version===0x50475231?6:7;
 const duration=data.getUint32(4,true),held=new Map(),notes=[],tracks=new Set(),channels=new Set();
 if(duration>1800000||![0x50475231,0x50475232,0x50475233].includes(version))throw Error(t('曲目预览数据无效'));
 let eventsAt=8,measures=null;
 if(version===0x50475233){
  if(size<12)throw Error(t('曲目节拍数据无效'));
  const division=data.getUint16(8,true),count=data.getUint16(10,true);
  eventsAt=12+count*14;
  if(!division||division>32767||!count||eventsAt>size)throw Error(t('曲目节拍数据无效'));
  measures=decodeLibraryMeasures(data,count,division,duration);
 }
 if(size-eventsAt>6000*eventSize||(size-eventsAt)%eventSize)throw Error(t('曲目预览数据无效'));
 let previousTime=0;
 for(let offset=eventsAt;offset<size;offset+=eventSize){
  const time=data.getUint32(offset,true),status=data.getUint8(offset+4),pitch=data.getUint8(offset+5);
  const track=eventSize===7?data.getUint8(offset+6):0,channel=status&15;
  if(time<previousTime||time>duration||status<0x80||status>=0xa0||pitch>127||track>=32)throw Error(t('曲目预览数据无效'));
  previousTime=time;
  const key=(track*16+channel)*128+pitch;
  if(held.has(key)){notes.push([pitch,held.get(key),time,track,channel]);held.delete(key);}
  if(status>=0x90){
   held.set(key,time);
   if(channel!==9&&pitch>=21&&pitch<=108){tracks.add(track);channels.add(channel);}
  }
 }
 for(const [key,start] of held)notes.push([key%128,start,duration,key>>11,(key>>7)&15]);
 notes.sort((a,b)=>a[1]-b[1]);
 const pitches=notes.map(note=>note[0]);
 return {duration,measures,notes,tracks,channels,low:Math.min(...pitches),high:Math.max(...pitches)};
}
function fillLibraryParts(data){
 if(libraryPartsFor===data)return;
 libraryPartsFor=data;
 const part=$('libraryPart'),hands=[$('libraryLeftHand'),$('libraryRightHand')];
 part.replaceChildren(new Option(t('全部声部'),''));
 for(const hand of hands)hand.replaceChildren(new Option(t('不分色'),''));
 const add=(items,field,label)=>{
  if(!items||items.size<2)return;
  for(const index of [...items].sort((a,b)=>a-b)){
   const text=label+' '+(index+1);
   part.add(new Option(text,field+':'+index));
   for(const hand of hands)hand.add(new Option(text,String(index+(field==='channel'?32:0))));
  }
 };
 add(data?.tracks,'track',t('音轨'));
 add(data?.channels,'channel',t('MIDI 通道'));
 part.value='';
 for(const hand of hands)hand.value='';
 $('libraryBacking').checked=false;
}
// Canvas colours come from the shared theme tokens so light/dark palette edits
// happen in one place (web/shared/theme.css). Refresh the cache on theme change.
let chartPalette=null;
function readChartColors(){
 const style=document.documentElement?.getComputedStyle?.(document.documentElement);
 const color=name=>style?.getPropertyValue(name).trim()||'';
 chartPalette={
  lane:color('--pgl-chart-lane'),sharpLane:color('--pgl-chart-sharp-lane'),
  sharpKey:color('--pgl-chart-sharp-key'),lightKey:color('--pgl-chart-light-key'),
  guide:color('--pgl-chart-guide'),note:color('--pgl-chart-note'),
  played:color('--pgl-chart-played'),dim:color('--pgl-chart-dim'),
  grid:color('--pgl-chart-grid'),shade:color('--pgl-chart-shade'),
  handLeft:color('--pgl-hand-left'),handRight:color('--pgl-hand-right'),
 };
 applyHandColors();
}
window.addEventListener('pianoglint-theme',()=>{
 readChartColors();
 const data=libraryRoll?.data;
 if(data?.notes.length)drawLibraryRoll(data);
 syncLibraryWaterfall();
});
readChartColors();
function handColorValue(key,fallback){
 const value=config?.[key];
 return Array.isArray(value)&&value.length===3?'rgb('+value.join(',')+')':fallback;
}
function applyHandColors(){
 const style=document.documentElement?.style;
 if(!style?.setProperty||!chartPalette)return;
 style.setProperty('--hand-left',handColorValue('hand_left_color',chartPalette.handLeft));
 style.setProperty('--hand-right',handColorValue('hand_right_color',chartPalette.handRight));
}
function drawLibraryWaterfall(now){
 waterfallFrame=0;
 const roll=libraryRoll,data=roll?.data,canvas=$('libraryWaterfall');
 if(canvas.hidden||!data||offline()||document.hidden||$('practice').hidden)return;
 const active=playback?.id===roll.id&&playback.state==='playing';
 const timed=active&&playback.mode!=='follow';
 let position=active?playback.position_ms:roll.position;
 const windowEnd=active?playback.window_end_ms??data.duration:data.duration;
 const windowStart=active?playback.window_start_ms??0:0;
 if(timed)position=Math.min(windowEnd,
  position+Math.max(0,now-playbackReceivedAt-(playback.countdown_ms||0))*(playback.speed_percent||100)/100);

 const context=canvas.getContext('2d');
 if(!context)return;
 const {width,height}=canvas,line=height-24,rangeMs=4000;
 const colors=chartPalette;
 const handLeft=handColorValue('hand_left_color',colors.handLeft),handRight=handColorValue('hand_right_color',colors.handRight);
 const low=Math.max(0,Math.min(data.low,116)),high=Math.min(127,Math.max(data.high,low+11));
 const lane=width/(high-low+1),scale=line/rangeMs;
 context.clearRect(0,0,width,height);
 for(let pitch=low;pitch<=high;pitch++){
  const sharp=[1,3,6,8,10].includes(pitch%12),x=(pitch-low)*lane;
  context.fillStyle=sharp?colors.sharpLane:colors.lane;
  context.fillRect(x,0,lane,line);
  context.fillStyle=sharp?colors.sharpKey:colors.lightKey;
  context.fillRect(x,line,lane-1,height-line);
 }
 context.fillStyle=colors.guide;
 context.fillRect(0,line,width,2);
 const [kind,index]=$('libraryPart').value.split(':');
 const track=active?playback.track:kind==='track'?Number(index):undefined;
 const channel=active?playback.channel:kind==='channel'?Number(index):undefined;
 const hands=(active?playback:readLibraryFollowControls())?.hands;
 const matchesPart=(t,c)=>(track===undefined||track===t)&&(channel===undefined||channel===c);
 const source=(t,c)=>hands[0]<32?t:32+c;
 const leftAt=new Set(),endVisible=Math.min(position+rangeMs,windowEnd);
 if(hands){
  for(const [pitch,start,end,t,c] of data.notes){
   if(start>endVisible)break;
   if(start>=windowStart&&end>=position&&c!==9&&matchesPart(t,c)&&source(t,c)===hands[0])
    leftAt.add(start*128+pitch);
  }
 }
 for(const [pitch,start,end,noteTrack,noteChannel] of data.notes){
  if(start>endVisible)break;
  if(start<windowStart||end<position||pitch<low||pitch>high)continue;
  const from=Math.max(0,line-(Math.min(end,windowEnd)-position)*scale),to=Math.min(line,line-(start-position)*scale);
  const selected=matchesPart(noteTrack,noteChannel);
  const atLine=start<=position&&end>=position;
  context.fillStyle=selected?(atLine?colors.played:colors.note):colors.dim;
  if(hands&&selected&&noteChannel!==9){
   if(leftAt.has(start*128+pitch))context.fillStyle=handLeft;
   else if(source(noteTrack,noteChannel)===hands[1])context.fillStyle=handRight;
  }
  context.fillRect((pitch-low)*lane+1,Math.max(0,Math.min(from,line-3)),Math.max(1,lane-2),Math.max(3,to-from));
 }
 if(timed)waterfallFrame=requestAnimationFrame(drawLibraryWaterfall);
}
function syncLibraryWaterfall(){
 if(waterfallFrame)cancelAnimationFrame(waterfallFrame);
 waterfallFrame=0;
 const canvas=$('libraryWaterfall'),toggle=$('libraryWaterfallToggle');
 canvas.hidden=offline()||!waterfallVisible||$('libraryRollPlot').hidden;
 toggle.disabled=offline();
 toggle.setAttribute('aria-pressed',String(!canvas.hidden));
 drawLibraryWaterfall(performance.now());
}
$('libraryWaterfallToggle').onclick=()=>{
 waterfallVisible=!waterfallVisible;
 syncLibraryWaterfall();
};
function libraryPitchName(pitch){
 return ['C','C♯','D','D♯','E','F','F♯','G','G♯','A','A♯','B'][pitch%12]+(Math.floor(pitch/12)-1);
}
function libraryPitchRange(notes){
 const pitches=notes.map(([pitch])=>pitch);
 const lowest=Math.min(...pitches),highest=Math.max(...pitches);
 return lowest===highest?libraryPitchName(lowest):libraryPitchName(lowest)+'–'+libraryPitchName(highest);
}
function drawLibraryRoll({duration,notes}){
 const canvas=$('libraryRollNotes'),context=canvas.getContext('2d');
 const {width,height}=canvas;
 setText('libraryRollPitches',libraryPitchRange(notes));
 if(!context)return;
 const colors=chartPalette;
 const bottom=Math.floor(lowest/12)*12,top=Math.min(127,Math.floor(highest/12)*12+11);
 const row=height/(top-bottom+1),scale=width/(duration||1);
 context.clearRect(0,0,width,height);
 for(let pitch=bottom;pitch<=top;pitch++){
  if([1,3,6,8,10].includes(pitch%12)){
   context.fillStyle=colors.shade;
   context.fillRect(0,(top-pitch)*row,width,row);
  }
 }
 context.fillStyle=colors.grid;
 for(let division=1;division<4;division++)context.fillRect(width*division/4,0,1,height);
 context.fillStyle=colors.note;
 for(const [pitch,start,end] of notes){
  context.fillRect(Math.min(width-2,start*scale),(top-pitch)*row,Math.max(2,(end-start)*scale),Math.max(1,row-.5));
 }
}
async function readLibraryRoll(song){
 const preview={id:song.id,position:0,data:null,error:false};
 libraryRoll=preview;
 libraryRollReading=true;
 try{
  const file=await api(endpoints.libraryPreview,{id:song.id,tracks:true,measures:true},true);
  const data=decodeLibraryRoll(await file.arrayBuffer());
  if(libraryRoll!==preview)return;
  preview.data=data;
  $('libraryMeasureStart').value=$('libraryMeasureEnd').value='1';
  if(data.notes.length)drawLibraryRoll(data);
 }catch{
  if(libraryRoll===preview)preview.error=true;
 }finally{
  libraryRollReading=false;
  renderLibrary();
 }
}
function rollTime(ms){return playbackTime(ms)+'.'+String(ms%1000).padStart(3,'0');}
function reviewIssueName([ms,pitch,kind,count]){
 return rollTime(ms)+' · '+(kind==='missed'?t('漏弹 '):t('错音 '))+libraryPitchName(pitch)+(count>1?' · '+count+t(' 次'):'');
}
function timingNoteName([ms,pitch,offset]){
 return rollTime(ms)+' · '+libraryPitchName(pitch)+' · '+
  (offset===0?t('正好踩拍'):(offset<0?t('早 '):t('晚 '))+Math.abs(offset)+t(' 毫秒'));
}
function readLibraryReview(id){
 const review={id,data:null,rendered:false,timingRendered:false,index:-1,timingIndex:-1,error:false};
 libraryReview=review;
 return api(endpoints.libraryReview,{review_id:id}).then(data=>{
  if(libraryReview!==review)return;
  if(!Array.isArray(data.issues)||!Number.isInteger(data.start_ms)||!Number.isInteger(data.end_ms)||
     data.start_ms<0||data.end_ms<data.start_ms)throw Error(t('错漏音记录无效'));
  const grouped=new Map();
  for(const issue of data.issues){
   const [position,pitch,kind]=issue;
   if(!Number.isInteger(position)||position<data.start_ms||position>data.end_ms||
      !Number.isInteger(pitch)||pitch<21||pitch>108||(kind!=='wrong'&&kind!=='missed'))throw Error(t('错漏音记录无效'));
   const key=position+'/'+pitch+'/'+kind;
   const group=grouped.get(key);
   if(group)group[3]++;
   else grouped.set(key,[position,pitch,kind,1]);
  }
  const timing=data.timing??[];
  if(!Array.isArray(timing)||timing.some(note=>!Array.isArray(note)||note.length!==3||
     !Number.isInteger(note[0])||note[0]<data.start_ms||note[0]>data.end_ms||
     !Number.isInteger(note[1])||note[1]<21||note[1]>108||
     !Number.isInteger(note[2])||Math.abs(note[2])>150))throw Error(t('节奏偏差记录无效'));
  review.data={...data,total:data.issues.length,issues:[...grouped.values()].sort((a,b)=>a[0]-b[0]),
   timing:timing.sort((a,b)=>a[0]-b[0])};
 }).catch(()=>{review.error=true;}).finally(()=>renderLibrary());
}
function applyLibraryLoop(start,end){
 $('libraryLoopStart').value=String(start/1000);
 $('libraryLoopEnd').value=end===libraryRoll.data.duration?'':String(end/1000);
 $('libraryLoop').checked=true;
 $('libraryPracticeOptions').open=true;
 renderLibrary();
}
function setLibraryReviewLoop(index,timing=false){
 const review=libraryReview,note=(timing?review?.data?.timing:review?.data?.issues)?.[index];
 if($(timing?'libraryTimingNote':'libraryReviewIssue').disabled||review?.id!==playback?.review_id||!note||
    libraryRoll?.id!==playback.id)return;
 const {measures}=libraryRoll.data,position=note[0],padding=2000;
 const number=measures?.numberAt(position);
 const start=measures?measures.startOf(number):Math.max(review.data.start_ms,position-padding);
 const end=measures?measures.startOf(number+1):Math.min(review.data.end_ms,position+padding);
 if(end<=start)return;
 review.index=timing?-1:index;
 review.timingIndex=timing?index:-1;
 libraryRoll.position=position;
 if(measures)$('libraryMeasureStart').value=$('libraryMeasureEnd').value=String(number);
 applyLibraryLoop(start,end);
}
function renderLibraryTiming(review,duration,unavailable){
 const notes=review?.data?.timing,select=$('libraryTimingNote'),plot=$('libraryTimingPlot');
 $('libraryTiming').hidden=!notes?.length;
 if(!notes?.length)return;
 select.disabled=unavailable||review.data.end_ms<=review.data.start_ms;
 if(!review.timingRendered){
  select.replaceChildren(new Option(t('选择音符'),''),...notes.map((note,index)=>new Option(timingNoteName(note),String(index))));
  plot.replaceChildren(...notes.map((note,index)=>{
   const [ms,,offset]=note,button=document.createElement('button');
   button.type='button';
   button.tabIndex=-1;
   button.className='library-timing-point';
   button.style.left='clamp(9px, '+100*ms/(duration||1)+'%, calc(100% - 9px))';
   button.style.top='clamp(9px, '+(50-offset/3)+'%, calc(100% - 9px))';
   button.dataset.direction=offset>0?'late':offset<0?'early':'on-time';
   button.title=timingNoteName(note);
   button.setAttribute('aria-label',button.title+t('，设为循环片段'));
   button.onclick=()=>setLibraryReviewLoop(index,true);
   return button;
  }));
  review.timingRendered=true;
 }
 select.value=review.timingIndex<0?'':String(review.timingIndex);
 for(let i=0;i<plot.children.length;i++){
  plot.children[i].disabled=select.disabled;
  plot.children[i].setAttribute('aria-pressed',String(i===review.timingIndex));
 }
 $('libraryTimingStatus').hidden=!review.data.timing_truncated;
 setText('libraryTimingStatus',t('仅显示本次最近 ')+notes.length+t(' 个弹对的音。'));
}
$('libraryTimingNote').onchange=()=>{
 const value=$('libraryTimingNote').value;
 if(value!=='')setLibraryReviewLoop(Number(value),true);
};
function renderLibraryReview(song,data,unavailable){
 const panel=$('libraryReview'),marks=$('libraryReviewMarks'),select=$('libraryReviewIssue');
 const id=song.id===playback?.id && playback.state!=='playing' ? playback.review_id : 0;
 panel.hidden=marks.hidden=!id;
 if(!id)return;
 if(libraryReview?.id!==id&&!unavailable)readLibraryReview(id);
 const review=libraryReview?.id===id?libraryReview:null;
 const record=review?.data;
 setText('libraryReviewHelp',data.measures?t('选择错漏音所在小节，再点「跟弹」复练。'):t('选择位置即可设置 A/B 循环，再点「跟弹」复练。'));
 renderLibraryTiming(review,data.duration,unavailable);
 $('libraryReviewRetry').hidden=!review?.error;
 $('libraryReviewRetry').disabled=unavailable;
 $('libraryReviewChoices').hidden=!record?.issues.length;
 select.disabled=unavailable||!record?.issues.length||record.end_ms<=record.start_ms;
 marks.hidden=!record?.issues.length;
 const status=review?.error?t('无法读取练习记录。'):record?.truncated?t('仅显示本次最近的 ')+record.total+t(' 条错漏音。'):
  record?.issues.length?'':record?t('本次没有错漏音。'):unavailable?t('设备离线，暂时无法读取记录。'):t('正在读取本次练习记录…');
 $('libraryReviewStatus').hidden=!status;
 setText('libraryReviewStatus',status);
 if(!record?.issues.length)return;

 if(!review.rendered){
  const byTime=new Map();
  select.replaceChildren(new Option(t('选择错漏音位置'),''),...record.issues.map((issue,index)=>{
   const previous=byTime.get(issue[0]);
   if(previous===undefined||issue[2]==='wrong')byTime.set(issue[0],index);
   return new Option(reviewIssueName(issue),String(index));
  }));
  marks.replaceChildren(...[...byTime.values()].map(index=>{
   const issue=record.issues[index],button=document.createElement('button');
   button.type='button';
   button.className='library-review-mark';
   button.style.left='clamp(12px, '+100*issue[0]/(data.duration||1)+'%, calc(100% - 12px))';
   button.dataset.kind=issue[2];
   button.dataset.position=String(issue[0]);
   button.title=reviewIssueName(issue);
   button.setAttribute('aria-label',button.title+t('，设为循环片段'));
   button.onclick=event=>{event?.stopPropagation();setLibraryReviewLoop(index);};
   return button;
  }));
  review.rendered=true;
 }
 select.value=review.index<0?'':String(review.index);
 for(const marker of marks.children){
  marker.disabled=select.disabled;
  marker.setAttribute('aria-pressed',String(marker.dataset.position===String(record.issues[review.index]?.[0])));
 }
}
$('libraryReviewIssue').onchange=()=>{
 const value=$('libraryReviewIssue').value;
 if(value!=='')setLibraryReviewLoop(Number(value));
};
$('libraryReviewRetry').onclick=()=>{
 if(libraryReview?.id===playback?.review_id&&!$('libraryReviewRetry').disabled){
  readLibraryReview(libraryReview.id);
  renderLibrary();
 }
};
function renderLibraryRoll(song,unavailable){
 if(libraryRoll?.id!==librarySelection)libraryRoll=null;
 $('libraryRoll').hidden=!song;
 if(!song||$('practice').hidden||document.hidden){
  if(!song)fillLibraryParts(null);
  $('libraryRollPlot').hidden=true;
  $('libraryWaterfallToggle').hidden=true;
  syncLibraryWaterfall();
   return;
 }
 if(!libraryRoll&&!libraryRollReading&&!unavailable)readLibraryRoll(song);
 const roll=libraryRoll,data=roll?.data;
 const hasNotes=Boolean(data?.notes.length)&&!roll.error;
 $('libraryRollPlot').hidden=!hasNotes;
 $('libraryWaterfallToggle').hidden=!hasNotes;
 fillLibraryParts(data||null);
 $('libraryRollPitches').hidden=!hasNotes;
 $('libraryRollSummary').hidden=!hasNotes;
 if(hasNotes){
  // Text alternative for the canvas charts: duration, note count, pitch range
  // and A/B selection, announced once rather than only painted on canvas.
  const summary='音符图：时长 '+rollTime(data.duration)+'，'+data.notes.length+' 个音符，音域 '+libraryPitchRange(data.notes);
  setText('libraryRollSummary',summary);
  $('libraryRollNotes').setAttribute('aria-description',t(summary));
  $('libraryWaterfall').setAttribute('aria-description',t(summary));
 }
 $('libraryRollRetry').hidden=!roll?.error;
 setDisabled('libraryRollRetry',unavailable,'offline');
 const status=roll?.error?t('无法显示曲目预览。'):data?(hasNotes?'':t('此曲目没有音符。')):unavailable?t('暂时无法读取曲目预览。'):t('正在读取音符…');
 $('libraryRollStatus').hidden=!status;
 setText('libraryRollStatus',status);
 syncLibraryWaterfall();
 if(!hasNotes)return;
 renderLibraryReview(song,data,unavailable);
 const {duration,measures}=data,position=roll.position;
 const clamp=ms=>Math.max(0,Math.min(duration,ms));
 const left=ms=>100*clamp(ms)/(duration||1)+'%';
 const slider=$('libraryRollPosition');
 slider.max=duration;slider.value=position;
 const positionLabel=rollTime(position)+(measures?t(' · 第 ')+measures.numberAt(position)+t(' 小节'):'');
 slider.setAttribute('aria-valuetext',positionLabel);
 slider.disabled=duration<=0;
 $('libraryRollCursor').style.left=left(position);
 setText('libraryRollPicked',t('选点 ')+positionLabel);
 setText('libraryRollDuration',rollTime(duration));
 $('libraryMeasures').hidden=!measures;
 $('libraryMeasureStart').disabled=$('libraryMeasureEnd').disabled=$('libraryMeasureApply').disabled=unavailable||!measures;
 if(measures){
  $('libraryMeasureStart').max=$('libraryMeasureEnd').max=measures.total;
  setText('libraryMeasureCount',t('共 ')+measures.total+t(' 小节'));
 }
 const startInput=$('libraryLoopStart'),endInput=$('libraryLoopEnd');
 const start=Math.round(Number(startInput.value)*1000),end=endInput.value===''?duration:Math.round(Number(endInput.value)*1000);
 const loop=$('libraryLoop').checked,range=$('libraryRollLoop');
 range.hidden=!loop||!(start>=0&&end>start&&end<=duration);
 if(!range.hidden){range.style.left=left(start);range.style.width=left(end-start);}
 setText('libraryRollRange',range.hidden?'':'A '+rollTime(start)+' · B '+rollTime(end));
 $('libraryRollSetA').setAttribute('aria-label',t('设为 A 点')+' '+positionLabel);
 $('libraryRollSetB').setAttribute('aria-label',t('设为 B 点')+' '+positionLabel);
 setDisabled('libraryRollSetA',unavailable||position>=duration||(end>0&&end<=duration&&position>=end),
  unavailable?'offline':'cannotPoint');
 setDisabled('libraryRollSetB',unavailable||position<=start,unavailable?'offline':'cannotPoint');
 $('libraryMarkStart').setAttribute('aria-label',t('用当前进度设 A 点')+' '+positionLabel);
 $('libraryMarkEnd').setAttribute('aria-label',t('用当前进度设 B 点')+' '+positionLabel);
 const playhead=$('libraryRollPlayhead');
 playhead.hidden=offline()||playback?.id!==song.id||playback.state!=='playing';
 if(!playhead.hidden)playhead.style.left=left(playback.position_ms);
}
function renderLibrary(){
 renderLibraryBackup();
 const unavailable=offline()||libraryPending,selected=selectedSong(),playing=!offline()&&playback?.state==='playing';
 const timed=playback?.mode==='rhythm',following=timed||playback?.mode==='follow';
 const writing=unavailable||playing||Boolean(lastState?.busy);
 // One condition -> one canonical reason, shared by disabled tooltips,
 // accessible descriptions and the visible guidance line below.
 const editReason=offline()?'offline':libraryPending||lastState?.busy?'busy':playing?'playing':!selected?'noSong':'';
 const playReason=editReason||(!lastState?.piano_ready?'noPiano':'');
 const followReason=playReason||(!lastState?.led_ready?'noLeds':'');
 $('librarySelect').disabled=unavailable||!libraryMatches;
 $('librarySearch').disabled=$('librarySort').disabled=unavailable||!libraryItems?.length;
 setDisabled('libraryChoose',writing,offline()?'offline':playing?'playing':'busy');
 setDisabled('libraryRefresh',unavailable||libraryRead,offline()?'offline':'busy');
 setDisabled('libraryPlay',Boolean(playReason),playReason);
 setDisabled('libraryFollow',Boolean(followReason),followReason);
 setDisabled('libraryFollowMode',Boolean(followReason),followReason);
 setDisabled('libraryPreviewNext',Boolean(followReason),followReason);
 const previewNext=$('libraryPreviewNext').checked;
 $('libraryPreviewBrightnessField').hidden=!previewNext;
 $('libraryPreviewBrightness').disabled=!previewNext||$('libraryPreviewNext').disabled;
 setText('libraryPreviewBrightnessValue',$('libraryPreviewBrightness').value+'%');
 $('libraryFollow').hidden=$('libraryPlay').hidden=playing;
 $('libraryStop').hidden=!playing;
 setText('libraryStop',following?t('结束跟弹'):t('停止播放'));
 $('libraryStop').disabled=unavailable||!playing;
 $('libraryRestart').hidden=!playing||!following;
 $('libraryRestart').disabled=unavailable||!playing||!following;
 setText('libraryRestart',playback?.loop?t('从 A 点重练'):t('从头重练'));
 const optionsDisabled=unavailable||!selected;
 $('librarySpeed').disabled=$('libraryLoop').disabled=optionsDisabled;
 $('libraryPracticeSave').disabled=writing||!selected||samePractice(readPracticeForm(),selected?.practice);
 const loop=$('libraryLoop').checked;
 $('libraryLoopRange').hidden=!loop;
 setText('libraryPracticeSummary',selected?$('librarySpeed').value+'% · '+(loop?t('A/B 循环'):t('整曲')):'');
 $('libraryLoopStart').disabled=$('libraryLoopEnd').disabled=optionsDisabled||!loop;
 const canMark=!optionsDisabled&&loop&&playback?.id===selected.id&&playback.duration_ms>0;
 setDisabled('libraryMarkStart',!canMark,'cannotMark');
 setDisabled('libraryMarkEnd',!canMark,'cannotMark');
 setDisabled('libraryDownload',Boolean(editReason),editReason);
 setDisabled('libraryEdit',Boolean(editReason),editReason);
 setDisabled('libraryDelete',Boolean(editReason),editReason);
 setDisabled('libraryRenameSave',Boolean(editReason),editReason);
 const song=libraryItems?.find(item=>item.id===playback?.id)?.name||'MIDI';
 const progress=$('libraryProgress'),duration=Number(playback?.duration_ms)||0,position=Number(playback?.position_ms)||0;
 progress.hidden=!playing||duration<=0;
 if(!progress.hidden){progress.max=duration;progress.value=Math.min(duration,position);}
 const speed=playback?.speed_percent||100;
 const suffix=(following&&!timed&&!playback?.backing||speed===100?'':' · '+speed+'%')+(playback?.loop?t(' · 片段循环'):'');
 const location=playbackTime(position)+' / '+playbackTime(duration)+suffix;
 const cueHelp=playback?.countdown_ms>0?t('准备开始'):
  playback?.preview_next?t('请弹较亮的琴键，淡亮的是下一组'):t('请弹亮起的琴键');
 const labels={playing:following?(timed?t('节奏跟弹 '):t('跟弹 '))+song+'。'+cueHelp:t('正在播放 ')+song,
  completed:(following?t('跟弹完成 · '):t('播放完成 · '))+song,
  stopped:following?t('跟弹已结束'):t('播放已停止'),error:playback?.error||(following?t('跟弹失败'):t('播放失败'))};
 const disconnected=reachable===false||sessionClosed;
 const guide=disconnected?t(disabledReason('offline')):
  !libraryItems&&$('libraryLoadRetry').hidden?t('正在读取曲库…'):
  !libraryItems?t('曲库读取失败，可重试。'):
  !libraryItems.length?t('上传 MIDI 或录制演奏后，可以播放或跟弹。'):
  !libraryMatches?t('没有匹配曲目，可修改搜索词。'):
  playReason?t(disabledReason(playReason)):
  followReason?t(disabledReason(followReason)):'';
 setText('libraryPlayback',disconnected?guide:labels[playback?.state]||guide);
 $('libraryPlaybackTime').hidden=!playing||!duration;
 if(playing&&duration)setText('libraryPlaybackTime',location);
 const results=playback?.rhythm;
 $('libraryRhythmResults').hidden=disconnected||!timed||!results;
 if(results)setText('libraryRhythmResults',
  t('准时 ')+results.on_time+t(' · 弹早 ')+results.early+t(' · 弹晚 ')+results.late+t(' · 漏弹 ')+results.missed);
 renderLibraryRoll(selected,unavailable);
 $('libraryPart').disabled=$('libraryFollow').disabled||!libraryPartsFor||
  (libraryPartsFor.tracks.size<=1&&libraryPartsFor.channels.size<=1);
 $('libraryHandFields').hidden=$('libraryLeftHand').children.length<=1;
 $('libraryLeftHand').disabled=$('libraryRightHand').disabled=$('libraryPart').disabled;
 $('libraryRestartPedal').disabled=$('libraryFollow').disabled;
 const pedal=$('libraryRestartPedal');
 setText('libraryPedalSummary',selected&&pedal.value!=='0'?pedal.selectedOptions?.[0]?.textContent||'':'');
 $('libraryBackingRow').hidden=!$('libraryPart').value;
 $('libraryBacking').disabled=$('libraryFollow').disabled||$('libraryBackingRow').hidden;
 $('libraryMetronomeOptions').hidden=$('libraryFollowMode').value!=='rhythm';
 $('libraryBeatHint').hidden=!$('libraryMetronomeOptions').hidden;
 $('libraryCountIn').disabled=$('libraryMetronome').disabled=$('libraryBeatVisual').disabled=$('libraryFollow').disabled;
 renderLibraryPresets(selected,unavailable,writing);
}

function readLibrary(preferred){
 if(libraryRead||offline())return libraryRead;
 $('libraryLoadRetry').hidden=true;
 libraryRead=api(endpoints.libraryList,{}).then(({items,free_bytes:free})=>{
  const selected=preferred||librarySelection;
  const previous=libraryItems?.find(song=>song.id===librarySelection);
  const preserveDraft=previous&&!samePractice(readPracticeForm(),previous.practice);
  libraryItems=items;
  libraryFreeBytes=free;
  const next=items.find(song=>song.id===selected);
  if(next?.id!==librarySelection)$('libraryRestartPedal').value='0';
  if(next?.id!==librarySelection||!preserveDraft)fillPractice(next?.practice);
  librarySelection=next?.id||'';
  renderLibraryChoices();
 }).catch(()=>{
  setText('libraryStorage',t('暂时无法读取曲目。'));
  $('libraryLoadRetry').hidden=false;
 }).finally(()=>{libraryRead=null;renderLibrary();});
 renderLibrary();
 return libraryRead;
}

$('libraryLoadRetry').onclick=()=>readLibrary();

function libraryJob(job,feedback){
 if(libraryPending||offline())return;
 if(feedback)actionFeedback(feedback,'');
 libraryPending=true;
 renderLibrary();
 return enqueue(async()=>{
  try{await job();}
  catch(error){
   if(!feedback)throw error;
   actionFeedback(feedback,requestError(error),true);
  }
  finally{libraryPending=false;renderLibrary();}
 });
}
function downloadBlob(file,name){
 const url=URL.createObjectURL(file),link=document.createElement('a');
 link.href=url;
 link.download=name;
 link.click();
 setTimeout(()=>URL.revokeObjectURL(url),2000);
}
const libraryArchiveHeaderBytes=10;
const libraryArchiveMaxTracks=24;
const libraryArchiveMaxBytes=768*1024+libraryArchiveHeaderBytes+libraryArchiveMaxTracks*(16+96+1+8*(17+48));
const libraryArchiveTimeoutMs=70000;
function renderLibraryBackup(){
 const unavailable=offline()||libraryPending||firmwareUpdating();
 const busy=lastState?.busy||playback?.state==='playing'||recordPending||recording&&recording.state!=='idle';
 $('libraryBackupExport').disabled=unavailable;
 $('libraryBackupRestore').disabled=unavailable||Boolean(busy);
 $('libraryRestoreBusy').hidden=unavailable||!busy;
}
function libraryBackupStatus(text,error=false){
 setText('libraryBackupStatus',text);
 $('libraryBackupStatus').dataset.state=error?'error':'';
}
$('libraryBackupExport').onclick=()=>{
 if($('libraryBackupExport').disabled)return;
 return libraryJob(async()=>{
  libraryBackupStatus(t('正在导出曲库…'));
  try{
   const file=await api(endpoints.libraryBackup,{},true,libraryArchiveTimeoutMs);
   downloadBlob(file,'pianoglint-library.pgl');
   libraryBackupStatus(t('已导出曲库备份。'));
  }catch(error){
   libraryBackupStatus(error.name==='AbortError'?t('导出超时，请检查连接后重试。'):error.message,true);
  }
 });
};
$('libraryBackupRestore').onclick=()=>{
 if(!$('libraryBackupRestore').disabled)$('libraryRestoreFile').click();
};
async function readLibraryArchiveCount(file){
 const invalid=t('备份文件格式无效，请选择 PianoGlint 导出的 .pgl 文件。');
 if(file.size<libraryArchiveHeaderBytes||file.size>libraryArchiveMaxBytes)throw Error(invalid);
 const header=await file.slice(0,libraryArchiveHeaderBytes).arrayBuffer();
 const magic=String.fromCharCode(...new Uint8Array(header,0,8));
 const count=new DataView(header).getUint16(8);
 if(!['PGLMIDI1','PGLMIDI2','PGLMIDI3'].includes(magic)||count>libraryArchiveMaxTracks||(count===0)!==(file.size===libraryArchiveHeaderBytes))throw Error(invalid);
 return count;
}
$('libraryRestoreFile').onchange=async()=>{
 const input=$('libraryRestoreFile'),file=input.files?.[0];
 input.value='';
 if(!file||$('libraryBackupRestore').disabled)return;
 libraryBackupStatus('');
 let count;
 try{count=await readLibraryArchiveCount(file);}
 catch(error){libraryBackupStatus(error.message,true);return;}
 if(count===0){libraryBackupStatus('「'+file.name+t('」中没有曲目。'));return;}
 const detail='「'+file.name+t('」包含 ')+count+t(' 首曲目。曲目将加入设备曲库，已存在的相同曲目会跳过。');
 if(!await confirmAction(t('恢复曲库？'),detail,t('恢复曲库')))return;
 if($('libraryBackupRestore').disabled){libraryBackupStatus(t('设备当前无法恢复曲库，请稍后重试。'),true);return;}
 return libraryJob(async()=>{
  libraryBackupStatus(t('正在校验并恢复曲库…'));
  try{
   const headers={'Content-Type':'application/octet-stream','X-PGL-Token':token};
   const {imported}=await request(endpoints.libraryRestore,{method:'POST',headers,body:file},false,libraryArchiveTimeoutMs);
   await libraryRead;
   await readLibrary();
   libraryBackupStatus(imported?t(`已恢复 ${imported} 首曲目。`):t('相同曲目已在曲库中。'));
  }catch(error){
   libraryBackupStatus(error.name==='AbortError'?t('恢复请求超时，请先刷新曲库确认结果。'):error.message,true);
  }
 });
};
$('libraryRefresh').onclick=()=>libraryJob(()=>readLibrary());
$('librarySelect').onchange=()=>{
 const selected=$('librarySelect').value;
 if(selected!==librarySelection){
  fillPractice(selectedSong()?.practice);
  $('libraryRestartPedal').value='0';
  for(const id of ['librarySessionFeedback','libraryMeasureStatus','libraryPracticeStatus','libraryPresetFeedback'])actionFeedback(id,'');
 }
 librarySelection=selected;
 $('libraryRename').hidden=true;
 renderLibrary();
};
$('librarySearch').oninput=$('librarySort').onchange=()=>{
 $('libraryRename').hidden=true;
 renderLibraryChoices();
 renderLibrary();
};
$('libraryLoop').onchange=$('librarySpeed').onchange=renderLibrary;
$('libraryFollowMode').onchange=$('libraryPart').onchange=renderLibrary;
$('libraryLeftHand').onchange=$('libraryRightHand').onchange=renderLibrary;
$('libraryRestartPedal').onchange=renderLibrary;
$('libraryLoopStart').oninput=$('libraryLoopEnd').oninput=renderLibrary;
$('libraryMeasureStart').oninput=$('libraryMeasureEnd').oninput=()=>actionFeedback('libraryMeasureStatus','');
$('libraryRollRetry').onclick=()=>{
 if(selectedSong()&&!$('libraryRollRetry').disabled){libraryRoll=null;renderLibrary();}
};
$('libraryRollChart').onclick=event=>{
 const {left,width}=$('libraryRollChart').getBoundingClientRect();
 if(!libraryRoll?.data||width<=0)return;
 const fraction=Math.max(0,Math.min(1,(event.clientX-left)/width));
 libraryRoll.position=Math.round(fraction*libraryRoll.data.duration);
 renderLibrary();
};
$('libraryRollPosition').oninput=()=>{
 if(!libraryRoll?.data)return;
 libraryRoll.position=Number($('libraryRollPosition').value);
 renderLibrary();
};
for(const [button,field] of [['libraryRollSetA','libraryLoopStart'],['libraryRollSetB','libraryLoopEnd']]){
 $(button).onclick=()=>{
  if($(button).disabled||libraryRoll?.id!==selectedSong()?.id)return;
  $('libraryLoop').checked=true;
  $(field).value=String(libraryRoll.position/1000);
  $('libraryPracticeOptions').open=true;
  renderLibrary();
 };
}
$('libraryMeasureApply').onclick=()=>{
 if($('libraryMeasureApply').disabled||libraryRoll?.id!==selectedSong()?.id)return;
 const {measures}=libraryRoll.data;
 if(!measures)return;
 const first=Number($('libraryMeasureStart').value),last=Number($('libraryMeasureEnd').value);
 if(!Number.isInteger(first)||!Number.isInteger(last)||first<1||last<first||last>measures.total){
  actionFeedback('libraryMeasureStatus',t('请输入有效的起止小节，结束小节须等于或晚于起始小节。'),true);
  return;
 }
 const start=measures.startOf(first),end=measures.startOf(last+1);
 if(end<=start){
  actionFeedback('libraryMeasureStatus',t('这段小节短于 MIDI 播放精度，请扩大范围。'),true);
  return;
 }
 libraryRoll.position=start;
 applyLibraryLoop(start,end);
 actionFeedback('libraryMeasureStatus',first===last?t('已循环第 ')+first+t(' 小节。'):t('已循环第 ')+first+t(' 至 ')+last+t(' 小节。'));
};
$('libraryChoose').onclick=()=>$('libraryFile').click();
$('libraryFile').onchange=()=>{
 const input=$('libraryFile'),file=input.files[0];
 input.value='';
 if(!file)return;
 const feedback='libraryFileStatus';
 if(!/\.midi?$/i.test(file.name)||!file.size){actionFeedback(feedback,t('请选择 .mid 或 .midi 文件。'),true);return;}
 if(file.size>96*1024){actionFeedback(feedback,t('MIDI 文件最大 96 KiB。'),true);return;}
 libraryJob(async()=>{
  actionFeedback(feedback,t('正在上传 ')+file.name+'…');
  try{
   const headers={'Content-Type':'application/octet-stream','X-PGL-Name':encodeURIComponent(file.name),'X-PGL-Token':token};
   const result=await request(endpoints.libraryUpload,{method:'POST',headers,body:file});
   await readLibrary(result.id);
   actionFeedback(feedback,t('已将「')+file.name+t('」加入曲目库。'));
  }catch(error){
   await readLibrary();
   throw error;
  }
 },feedback);
};
function playbackJob(action,value){
 return libraryJob(async()=>{
  libraryRevision++;
  const sentAt=performance.now();
  const result=await api(endpointBases.libraryId+action,value);
  if(result.state)setLibraryPlayback(result,Math.min(45,(performance.now()-sentAt)/2));
  else await updatePlayback();
  libraryRevision++;
  scheduleStatus();
 },'librarySessionFeedback');
}
async function updatePlayback(){
 const sentAt=performance.now();
 const state=await api(endpoints.status);
 setLibraryPlayback(state.playback,(performance.now()-sentAt)/2);
}
function markLoopPoint(field){
 const id=selectedSong()?.id;
 if(!id)return;
 return libraryJob(async()=>{
  const {playback: snapshot}=await api(endpoints.status);
  if(snapshot?.id===id&&selectedSong()?.id===id)$(field).value=String(snapshot.position_ms/1000);
 });
}
$('libraryMarkStart').onclick=()=>markLoopPoint('libraryLoopStart');
$('libraryMarkEnd').onclick=()=>markLoopPoint('libraryLoopEnd');
function startLibrarySession(action){
 const song=selectedSong();
 if(!song)return;
 const options={id:song.id};
 const rhythm=action==='follow'&&$('libraryFollowMode').value==='rhythm';
 if(action==='play'||rhythm)options.speed_percent=Number($('librarySpeed').value||100);
 if(action==='follow'){
  const controls=readLibraryFollowControls();
  if(!controls){actionFeedback('librarySessionFeedback',t('请为两只手选择不同的音轨，或选择不同的 MIDI 通道。'),true);return;}
  Object.assign(options,controls);
  const [part,index]=$('libraryPart').value.split(':');
  if(part==='track'||part==='channel')options[part]=Number(index);
  if($('libraryPreviewNext').checked){
   options.preview_next=true;
   const level=Number($('libraryPreviewBrightness').value);
   if(level!==defaultPreviewBrightness)options.preview_brightness_percent=level;
  }
  if(rhythm){
   options.rhythm=true;
   options.count_in=Number($('libraryCountIn').value||1);
   if($('libraryMetronome').checked)options.metronome=true;
   options.beat_visual=$('libraryBeatVisual').checked;
  }
  if((part==='track'||part==='channel')&&$('libraryBacking').checked){
   options.backing=true;
   options.speed_percent=Number($('librarySpeed').value||100);
  }
 }
 if($('libraryLoop').checked){
  const practice=readPracticeForm();
  if(!practice){
   actionFeedback('librarySessionFeedback',t('请检查 A、B 点。B 点须晚于 A 点。'),true);
   return;
  }
  options.loop={start_ms:practice.start_ms};
  if(practice.end_ms)options.loop.end_ms=practice.end_ms;
 }
 stopLibraryClicks();
 if(rhythm&&(options.count_in||options.metronome))enableLibraryClicks(!!(options.metronome||options.count_in===2));
 return playbackJob(action,options);
}
$('libraryPlay').onclick=()=>startLibrarySession('play');
$('libraryFollow').onclick=()=>startLibrarySession('follow');
$('libraryPracticeSave').onclick=()=>{
 const song=selectedSong();
 if(!song)return;
 const practice=readPracticeForm();
 if(!practice){actionFeedback('libraryPracticeStatus',t('请检查 A、B 点。B 点须晚于 A 点。'),true);return;}
 return libraryJob(async()=>{
  await api(endpoints.libraryPractice,{id:song.id,practice});
  song.practice=practice;
  actionFeedback('libraryPracticeStatus',t('本曲的练习设置已保存。'));
 },'libraryPracticeStatus');
};
$('libraryPresetForm').onsubmit=async event=>{
 event.preventDefault();
 const song=selectedSong(),draft=libraryPresetDraft,name=$('libraryPresetName').value.trim();
 if(!song||!name||!draft?.items||$('libraryPresetSave').disabled)return;
 if(new TextEncoder().encode(name).length>48){actionFeedback('libraryPresetFeedback',t('练习预设名称最多 48 个 UTF-8 字节。'),true);return;}
 const settings=readLibraryPresetForm();
 if(!settings){actionFeedback('libraryPresetFeedback',t('请检查 A、B 点和左右手声部分配。'),true);return;}
 const replace=draft.items.some(preset=>preset.name===name);
 if(replace&&!await confirmAction(t('覆盖同名练习预设？'),t('将用当前练习设置替换「')+name+'」。',t('覆盖预设')))return;
 if(selectedSong()?.id!==song.id||libraryPresetDraft!==draft)return;
 return libraryJob(async()=>{
  const {presets}=await api(endpoints.libraryPresets,{id:song.id,name,settings,replace});
  draft.items=presets;
  renderLibraryPresets(song,false,true);
  $('libraryPresetSelect').value=name;
  actionFeedback('libraryPresetFeedback',t('已保存「')+name+'」。');
 },'libraryPresetFeedback');
};
$('libraryPresetDelete').onclick=async()=>{
 const song=selectedSong(),draft=libraryPresetDraft,preset=selectedPracticePreset();
 if(!song||!preset||$('libraryPresetDelete').disabled)return;
 if(!await confirmAction(t('删除练习预设？'),t('将从本曲移除「')+preset.name+'」。',t('删除预设'),true))return;
 if(selectedSong()?.id!==song.id||libraryPresetDraft!==draft)return;
 return libraryJob(async()=>{
  const {presets}=await api(endpoints.libraryPresets,{id:song.id,remove:preset.name});
  draft.items=presets;
  if($('libraryPresetName').value.trim()===preset.name)$('libraryPresetName').value='';
  actionFeedback('libraryPresetFeedback',t('已删除「')+preset.name+'」。');
 },'libraryPresetFeedback');
};
$('libraryStop').onclick=()=>{stopLibraryClicks();return playbackJob('stop',{});};
$('libraryRestart').onclick=()=>{
 if($('libraryRestart').disabled||!playback?.id)return;
 return playbackJob('restart',{id:playback.id});
};
$('libraryDownload').onclick=()=>{
 const song=selectedSong();
 if(song)libraryJob(async()=>downloadBlob(await api(endpoints.libraryDownload,{id:song.id},true),song.name+'.mid'));
};
$('libraryEdit').onclick=()=>{
 const song=selectedSong();
 if(!song)return;
 $('libraryName').value=song.name;
 $('libraryRename').hidden=false;
 $('libraryName').focus();
};
$('libraryRenameCancel').onclick=()=>{$('libraryRename').hidden=true;};
$('libraryRename').onsubmit=event=>{
 event.preventDefault();
 const song=selectedSong(),name=$('libraryName').value.trim();
 if(song&&name)libraryJob(async()=>{
  await api(endpoints.libraryRename,{id:song.id,name});
  $('libraryRename').hidden=true;
  await readLibrary(song.id);
  notice(t('曲目已重命名。'));
 });
};
$('libraryDelete').onclick=async()=>{
 const song=selectedSong();
 if(song&&await confirmAction(t('删除曲目？'),'「'+song.name+t('」将从设备曲库移除。'),t('删除曲目'),true))libraryJob(async()=>{
  await api(endpoints.libraryDelete,{id:song.id});
  $('libraryRename').hidden=true;
  await readLibrary();
  notice(t('曲目已删除。'));
 });
};

