// MIDI monitor panel. It is deliberately separate from the scene editor and
// the song library: it only reads /api/midi-monitor while the device page is
// visible and the monitor switch is on.
let monitorTimer=null,monitorPending=false,monitorKey='';

function monitorActive(){
 return !offline()&&!firmwareUpdating()&&!document.hidden&&!$('device').hidden&&$('monitorEnabled').checked;
}
function renderMidiEvents(result){
 const events=result.events.slice(-24),lost=result.lost||0,key=JSON.stringify([events,lost]);
 if(key===monitorKey)return;
 monitorKey=key;
 setText('monitorStatus',events.length?t('最近 ')+events.length+t(' 条消息')+(lost?t(' · 丢失 ')+lost+t(' 条'):''):t('等待 MIDI 消息…'));
 $('monitorTable').hidden=!events.length;
 const sources={app:'iPad',piano:t('钢琴'),file:t('曲目')};
 const types={128:t('松键'),144:t('按键'),160:t('复音触后'),176:t('控制变化'),192:t('音色切换'),208:t('通道触后'),224:t('弯音')};
 const rows=events.reverse().map(event=>{
  const row=document.createElement('tr'),type=event.status&0xf0;
  const message=type===144&&!event.data2?t('松键'):types[type]||('0x'+event.status.toString(16).padStart(2,'0'));
  const data=type===192||type===208?String(event.data1):[event.data1,event.data2].join(' / ');
  for(const value of [sources[event.source]||event.source,event.ms+' ms',message,type<240?(event.status&15)+1:'—',data]){
   const cell=document.createElement('td');
   cell.textContent=String(value);
   row.append(cell);
  }
  return row;
 });
 $('monitorEvents').replaceChildren(...rows);
}
function syncMonitor(){
 if(!monitorActive()){
  clearTimeout(monitorTimer);
  monitorTimer=null;
  if(!$('monitorEnabled').checked){
   monitorKey='';
   $('monitorTable').hidden=true;
   setText('monitorStatus',t('监看已关闭。'));
  }else if(offline()){
   monitorKey='';
   setText('monitorStatus',t('设备离线，连接后继续监看。'));
  }
  return;
 }
 if(!monitorPending&&monitorTimer===null)pollMonitor();
}
async function pollMonitor(){
 monitorTimer=null;
 if(!monitorActive()||monitorPending)return;
 monitorPending=true;
 try{
  const result=await api(endpoints.midiMonitor);
  if(monitorActive())renderMidiEvents(result);
 }catch(error){
  if(monitorActive()){monitorKey='';setText('monitorStatus',t('读取 MIDI 消息失败，正在重试。'));}
 }finally{
  monitorPending=false;
  if(monitorActive())monitorTimer=setTimeout(pollMonitor,800);
 }
}
$('monitorEnabled').onchange=syncMonitor;
