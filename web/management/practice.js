for(const [button,heading] of [['goToLibrary','libraryTitle'],['goToRecorder','recorderTitle']]){
 $(button).onclick=()=>{
  $(heading).focus({preventScroll:true});
  $(heading).scrollIntoView({block:'start'});
 };
}
let recording=null,recordPending=false,recordRevision=0;
function renderRecording(){
 renderLibraryBackup();
 const unavailable=sessionClosed||reachable===false||!recording||!token||recordPending;
 const idle=recording?.state==='idle';
 const active=recording?.state==='recording'||recording?.state==='pending';
 $('recorder').dataset.state=sessionClosed||reachable===false?'unavailable':recording?.state||'loading';
 $('recordStart').hidden=active;
 $('recordStop').hidden=!active;
 $('recordDiscard').hidden=!active;
 $('recordDownload').hidden=!recording?.available||active;
 $('recordStart').disabled=unavailable||!idle||!(lastState?.piano_ready||lastState?.app_ready);
 $('recordStop').disabled=unavailable||idle;
 $('recordDiscard').disabled=unavailable||!active;
 $('recordDownload').disabled=unavailable||!idle||!recording?.available;
 let text=t('正在读取录音状态…');
 if(reachable===false||sessionClosed)text=t('设备离线，连接后可查看录音状态。');
 else if(recordPending)text=t('正在处理录音请求…');
 else if(recording?.state==='recording')text=t('录音中 · ')+recording.seconds+t(' 秒');
 else if(recording?.state==='pending'){
  const reason={timeout:t('已到 5 分钟'),capacity:t('录音缓存已满'),disconnected:t('钢琴已断开'),
   input_error:t('琴键输入异常'),stopped:t('录音已停止')}[recording.reason]||t('录音已停止');
  text=reason+t('，可保存或放弃已录片段。');
 }else if(recording?.reason==='discarded'){
  text=t('已放弃本次录音。')+(recording.available?t('最近一次保存的录音可下载。'):'');
 }else if(recording?.reason==='empty'){
  text=t('本次没有收到琴键、踏板或 App 音符事件。')+(recording.available?t('上一段录音仍可下载。'):'');
 }else if(recording?.available)text=t('最近一次录音可下载。');
 else if(recording)text=lastState?.piano_ready?t('可以开始录音。'):lastState?.app_ready?t('可以开始录音（含 App 试听）。'):t('钢琴或 App MIDI 就绪后可以录音。');
 else if(lastState)text=t('当前设备未提供录音功能。');
 setText('recordStop',recording?.state==='pending'?t('保存已录片段'):t('停止并保存'));
 setText('recordStatus',text);
}
async function recordJob(action,body={}){
 if(recordPending)return;
 recordPending=true;
 recordRevision++;
 renderRecording();
 enqueue(async()=>{
  try{
   if(action==='download'){
    const file=await api(endpoints.recordDownload,{},true);
    downloadBlob(file,'pianoglint-recording.mid');
   }else{
    recording=await api(endpointBases.recordAction+action,body);
    if(action==='stop'&&recording.state==='idle'&&recording.available)await readLibrary();
   }
  }catch(e){
   try{recording=(await api(endpoints.status)).recording;}catch(_){}
   throw e;
  }finally{
   recordRevision++;
   recordPending=false;
   renderRecording();
  }
 });
}
$('recordStart').onclick=()=>recordJob('start');
$('recordStop').onclick=()=>recordJob('stop');
$('recordDiscard').onclick=async()=>{
 if($('recordDiscard').disabled)return;
 const take=recording.take;
 if(await confirmAction(t('放弃本次录音？'),t('当前已录片段将被丢弃。'),t('放弃录音'),true)&&!$('recordDiscard').disabled)recordJob('discard',{take});
};
$('recordDownload').onclick=()=>recordJob('download');
function firmwareSlotLabel(slot){
 return slot==='app0'?'A':slot==='app1'?'B':slot||'';
}
function firmwareText(){
 const firmware=lastState?.firmware;
 if(!firmware)return '—';
 const slot=firmwareSlotLabel(lastState?.slot);
 return t('当前 ')+firmware+(slot?t(' · 运行槽 ')+slot:'');
}
function renderStatus(s,updateRecording=true,updatePlaybackStatus=true,networkMs=0){
 lastState=s;
 const reconnected=reachable===false;
 layoutPreviewActive=Boolean(s.layout_preview);
 if(updateRecording&&!recordPending)recording=s.recording;
 if(updatePlaybackStatus&&!libraryPending)setLibraryPlayback(s.playback,networkMs);
 reachable=true;
 $('appReady').dataset.state=s.app_ready?'ready':s.app?'connecting':'idle';
 setText('appReady',s.app_ready?t('已就绪'):s.app?t('连接中'):t('待连接'));
 setText('ipadConnectionHelp',s.app_ready?t('可在 App 中试听或跟弹。'):s.app?t('蓝牙已连接，等待 App 启用 MIDI。'):t('在 App 的蓝牙 MIDI 列表中选择这个设备。连接后可试听或跟弹。'));
 $('ledReady').dataset.state=s.led_ready?'ready':'error';
 setText('ledReady',s.led_ready?t('驱动就绪'):t('驱动未就绪'));
 setText('ledConnectionHelp',s.led_ready
  ?t('驱动已初始化。灯带是否通电和接线正确，到「灯位校准」用全键预览确认。')
  :t('驱动未初始化。重启设备后重试；仍失败时检查灯带接线和固件日志。'));
 setText('stats',s.busy?t('正在处理音符。暂停练琴后可调整连接和灯位。'):t('当前空闲，可检查设备或修改设置。'));
 setText('infoFirmware',lastState?.firmware||'—');
 const firmwareVersion=$('firmwareCurrentVersion');
 setText('firmwareCurrentVersion',firmwareText());
 firmwareVersion.title=lastState?.slot?t('A/B 双分区：当前从 ')+firmwareSlotLabel(lastState.slot)+t(' 槽运行，更新会写入备用槽。'):'';
 setText('infoMemory',Math.round(s.memory/1024)+' KB');
 setText('infoQueue',s.queue+t(' 包'));
 setText('infoNative',s.native_memory===undefined?t('未报告'):Math.round(s.native_memory/1024)+' KB');
 setText('infoLargest',s.native_largest===undefined?t('未报告'):Math.round(s.native_largest/1024)+' KB');
 setText('infoErrors',s.errors+' / '+s.dropped);
 setText('infoMtuPiano',s.mtu_piano);
 setText('infoMtuApp',s.mtu_app);
 $('flowStats').hidden=s.usb_queue_peak===undefined;
 if(!$('flowStats').hidden){
  setText('usbQueueStats',s.usb_queue_peak+t(' 条 · ')+s.usb_wait_max_ms+' ms');
  setText('bleQueueStats',s.ble_queue_peak+t(' 条 · ')+s.ble_wait_max_ms+' ms');
  setText('flowDrops',[s.usb_queue_drop,s.ble_queue_drop,s.led_queue_drop].join(' / '));
  setText('flowFailures',[s.usb_send_fail,s.ble_send_fail,s.led_send_fail].join(' / '));
  setText('releaseDrops',[s.usb_release_drop,s.ble_release_drop].join(' / '));
  setText('flowRecoveries',s.usb_recoveries);
 }
 setText('lastError',s.last_error?t('最近错误  ')+s.last_error:t('暂无错误记录'));
 $('onlineDot').classList.add('on');
 setText('onlineText',t('设备在线'));
 
 refreshPanels(reconnected);
 wifiButtons();
}

function renderPractice(){
 const s=lastState;
 const offline=reachable===false||sessionClosed;
 $('stopSound').disabled=offline||stopSoundPending||!token||!s?.piano_endpoint_ready;
 $('practiceFreeplay').disabled=offline||!config||freeplayPending||firmwareUpdating();
 if(config){
  setText('lightSummary',config.count+t(' 颗灯珠 · ')+Math.round(config.brightness*100/255)+'%');
 }
 let title=t('准备练琴'),help=t('正在读取设备状态…');
 if(sessionClosed){title=t('配置已结束');help=t('重启设备后可再次打开控制台。');}
 else if(offline){title=t('暂时连不上设备');help=t('确认手机或电脑还在设备所在的 Wi-Fi，再刷新页面。');}
 else if(s?.busy){title=t('练琴中');help=t('灯效可以实时预览。暂停试听或跟弹后，再测试灯位和保存设置。');}
 else if(s?.piano_ready&&s.app){title=t('可以开始练琴');help=t('在 App 中选择试听或跟弹，也可以直接弹钢琴。');}
 else if(s?.piano_ready){title=t('钢琴已就绪');help=t('直接弹琴即可。想试听或跟弹时，在 App 里连接 PianoGlint。');}
 else if(s){title=t('等待钢琴');help=t('USB 钢琴就绪后即可开始练琴。');}
 setText('sessionTitle',title);
 setText('sessionHelp',help);
 let hint=t('正在读取灯光设置…'),state='idle';
 if(config){
  const enabled=$('practiceFreeplay').checked;
  if(enabled!==config.freeplay){hint=t('开关改动尚未应用。');state='blocked';}
  else if(!enabled){hint=t('开启后，单独弹琴也会点亮对应琴键。');}
  else if(config.light_mode==='disabled'){hint=t('灯光模式为「关闭」。在「灯光设置」换一种模式。');state='blocked';}
  else if(!config.brightness){hint=t('总亮度为 0。在「灯光设置」调高亮度。');state='blocked';}
  else if(config.color_mode==='single'&&!config.color_a.some(Boolean)){hint=t('单色使用第一组提示色。当前为黑色，请在「灯光设置」换个颜色。');state='blocked';}
  else{hint=t('已开启。跟弹时优先显示琴键提示。');state='ready';}
 }
 if(offline){hint=t('设备离线，暂时无法调整灯光。');state='blocked';}
 $('practiceLampHint').dataset.state=state;
 setText('practiceLampHint',hint);
}

$('practiceFreeplay').onchange=()=>{
 const checkbox=$('practiceFreeplay');
 if(checkbox.disabled||!config)return;
 const freeplay=checkbox.checked;
 freeplayPending=true;
 actionFeedback('practiceLampStatus',t('正在应用…'));
 renderPractice();
 renderSettingsActions();
 return enqueue(async()=>{
  try{
   readResult(await api(endpoints.preview,{freeplay}));
   actionFeedback('practiceLampStatus','');
  }catch(error){
   actionFeedback('practiceLampStatus',requestError(error),true);
  }finally{
   freeplayPending=false;
   checkbox.checked=Boolean(config.freeplay);
   renderPractice();
   renderSettingsActions();
  }
 });
};

if(window.visualViewport&&document.body){
 const viewport=window.visualViewport;
 const updateKeyboard=()=>{
  const element=document.activeElement;
  const editing=element&&element.matches('textarea, input[type=text], input[type=search], input[type=password], input[type=number]');
  const open=Boolean(editing&&window.innerHeight-viewport.height>180);
  document.body.classList.toggle('keyboard-open',open);
  if(open)document.body.style.setProperty('--workspace-height',Math.floor(viewport.height)+'px');
  else document.body.style.removeProperty('--workspace-height');
 };
 viewport.addEventListener('resize',updateKeyboard);
 document.addEventListener('focusin',updateKeyboard);
 document.addEventListener('focusout',()=>requestAnimationFrame(updateKeyboard));
}

let statusTimer=null;
function scheduleStatus(){
 clearTimeout(statusTimer);
 if(sessionClosed||firmwareUpdating())return;
 const playing=reachable!==false&&!document.hidden&&playback?.state==='playing';
 const tickAudio=playing&&clickEnabled&&(clickEachRound||playback.metronome||playback.restart_pedal);
 statusTimer=setTimeout(status,tickAudio?250:playing&&!$('practice').hidden?800:4000);
}
async function status(){
 if(sessionClosed||firmwareUpdating())return;
 clearTimeout(statusTimer);
 if(!document.hidden){
  try{
   const revision=recordRevision,playbackRevision=libraryRevision,previewRevision=paletteRevision;
   const sentAt=performance.now();
   const snapshot=await api(endpoints.dashboard);
   if(sessionClosed||firmwareUpdating())return;
   const networkMs=(performance.now()-sentAt)/2;
   if(previewRevision!==paletteRevision)snapshot.device.palette_preview=lastState?.palette_preview;
   renderStatus(snapshot.device,revision===recordRevision,playbackRevision===libraryRevision,networkMs);
   const pianoName=snapshot.device.piano_name;
   const connection=snapshot.device.piano_ready
    ? (pianoName?.trim()||t('钢琴'))+' · USB'
    : t('钢琴未连接');
   setText('link',connection);
   $('link').title=connection;
   loadConfig();
   syncPanels();
   if(!wifiPending&&snapshot.wifi)wifiFill(snapshot.wifi);
   if(!pianoPending&&snapshot.piano){
    pianoFill(snapshot.piano);
   }
  }catch(e){
   clearLibraryClicks();
   if(!sessionClosed&&!firmwareUpdating()){
    const lostConnection=reachable!==false;
    reachable=false;
    $('onlineDot').classList.remove('on');
    setText('onlineText',t('设备离线'));
    setText('link',t('钢琴状态未知'));
    $('link').title=t('钢琴状态未知');
    for(const id of ['pianoStateBox','wifiStateBox','appReady','ledReady'])$(id).dataset.state='offline';
    for(const id of ['pianoState','wifiConnectionStatus','appReady','ledReady'])setText(id,t('状态未知'));
    setText('ledConnectionHelp',t('设备离线，暂时无法读取灯带状态。'));
    for(const id of ['pianoRetry','pianoPause','pianoForget'])$(id).disabled=true;
    wifiButtons();
    refreshPanels(lostConnection);
    
   }
  }
 }
 scheduleStatus();
}
function loadConfig(){
 if(config||configLoading||sessionClosed)return;
 configLoading=true;
 enqueue(async()=>{
  try{
   token=(await api(endpoints.session)).token;
   readResult(await api(endpoints.config));
   wifiButtons();
   if(lastPiano)pianoFill(lastPiano);
   syncPanels();
  }finally{configLoading=false;}
 });
}
restorePage();
status();
