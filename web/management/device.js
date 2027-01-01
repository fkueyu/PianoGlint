
let ledConfig=null,ledLoading=false,ledTimer=null,ledRunning=false,ledQueued=false;
const ledStateIds=['boot','hotspot','connecting','connected','failing','piano','app','recording','playing','save','update'];
const ledSuffix={boot:'Boot',hotspot:'Hotspot',connecting:'Connecting',connected:'Connected',failing:'Failing',piano:'Piano',app:'App',recording:'Recording',playing:'Playing',save:'Save',update:'Update'};
const ledStateLabels={boot:'启动',hotspot:'配网热点',connecting:'正在联网',connected:'网络已连接',failing:'网络连不上',piano:'钢琴就绪',app:'App 已连接',recording:'录音中',playing:'播放中',save:'保存设置',update:'固件更新'};
const ledHex=color=>'#'+color.map(n=>Number(n).toString(16).padStart(2,'0')).join('');
const ledRgb=value=>[1,3,5].map(i=>parseInt(String(value).slice(i,i+2),16)||0);
function ledPinValue(){
 const selected=$('ledPin').value;
 return selected==='custom'?Number($('ledPinCustom').value||0):Number(selected);
}
function renderOnboardLed(){
 if(!ledConfig)return;
 const pin=Number(ledConfig.pin)||0;
 if(pin===0||pin===38||pin===48){
  $('ledPin').value=String(pin);$('ledPinCustom').hidden=true;
 }else{
  $('ledPin').value='custom';$('ledPinCustom').hidden=false;$('ledPinCustom').value=String(pin);
 }
 $('ledLevel').value=String(ledConfig.level);
 for(const state of ledConfig.states||[]){
  const suffix=ledSuffix[state.id];if(!suffix)continue;
  $('ledColor'+suffix).value=ledHex(state.color);
  $('ledColor'+suffix).title=ledHex(state.color);
  $('ledMode'+suffix).value=state.mode;
 }
 syncLedModeColors();
 renderLedNow();
}
async function loadOnboardLed(){
 if(ledConfig||ledLoading)return;
 ledLoading=true;
 try{ledConfig=await api(endpoints.onboardLed);renderOnboardLed();}
 finally{ledLoading=false;}
}
function syncOnboardLed(){
 if(ledConfig||ledLoading){renderLedNow();return;}
 loadOnboardLed().catch(error=>notice(requestError(error),true));
}
function renderLedNow(){
 const now=$('ledNow');
 if(!ledConfig){now.hidden=true;return;}
 now.hidden=false;
 const dot=$('ledNowDot');
 if((Number(ledConfig.pin)||0)===0){
  dot.className='led-now-dot hollow';dot.style.background='';now.title='';setText('ledNowText',t('已关闭'));return;
 }
 const rendered=lastState?.led_state;
 const state=rendered||lastState?.led_top;
 if(!state){
  dot.className='led-now-dot hollow';dot.style.background='';setText('ledNowText',t('空闲'));
  now.title=t('没有成立的状态');return;
 }
 const row=(ledConfig.states||[]).find(item=>item.id===state);
 const lit=Boolean(rendered);
 dot.className='led-now-dot'+(lit?'':' hollow');
 dot.style.background=lit&&row?ledHex(row.color):'';
 setText('ledNowText',t(ledStateLabels[state]||state));
 now.title=lit?t('正在显示这个状态的颜色'):t('状态已成立，但显示方式为关闭');
}
function collectOnboardLed(){
 return {
  pin:ledPinValue(),
  level:Number($('ledLevel').value),
  states:ledStateIds.map(id=>{
   const [red,green,blue]=ledRgb($('ledColor'+ledSuffix[id]).value);
   return {id,color:[red,green,blue],mode:$('ledMode'+ledSuffix[id]).value};
  }),
 };
}
function scheduleOnboardLed(){
 if(!ledConfig)return;
 clearTimeout(ledTimer);
 ledTimer=setTimeout(()=>{ledTimer=null;void applyOnboardLed();},400);
}
async function applyOnboardLed(){
 if(!ledConfig)return;
 if(ledRunning){ledQueued=true;return;}
 ledRunning=true;
 try{
  do{
   ledQueued=false;
   try{
    ledConfig=await api(endpoints.onboardLed,collectOnboardLed());
    renderLedNow();
   }catch(error){
    notice(requestError(error),true);
    renderOnboardLed();
   }
  }while(ledQueued);
 }finally{ledRunning=false;}
}
async function flushOnboardLed(){
 if(ledTimer){clearTimeout(ledTimer);ledTimer=null;await applyOnboardLed();return;}
 while(ledRunning)await new Promise(resolve=>setTimeout(resolve,20));
}
function syncLedModeColors(){
 for(const id of ledStateIds){
  const suffix=ledSuffix[id],input=$('ledColor'+suffix);
  if($('ledMode'+suffix).value==='off')input.classList.add('is-off');
  else input.classList.remove('is-off');
 }
}
function onboardLedEdited(){scheduleOnboardLed();}
$('ledTest').onclick=()=>enqueue(async()=>{
 await flushOnboardLed();
 await api(endpoints.onboardLed,{test:true});
 notice(t('已开始试亮：红、绿、蓝各 1.2 秒。'));
});
$('ledPin').onchange=()=>{
 $('ledPinCustom').hidden=$('ledPin').value!=='custom';
 onboardLedEdited();
};
$('ledPinCustom').oninput=onboardLedEdited;
$('ledLevel').oninput=onboardLedEdited;
for(const id of ledStateIds){
 $('ledColor'+ledSuffix[id]).oninput=event=>{event.target.title=event.target.value;onboardLedEdited();};
 $('ledMode'+ledSuffix[id]).onchange=()=>{syncLedModeColors();onboardLedEdited();};
}
$('export').onclick=()=>enqueue(async()=>{
 const backup=await api(endpoints.backup);
 downloadBlob(new Blob([JSON.stringify(backup)],{type:'application/json'}),'pianoglint-settings.json');
 notice(t('已导出灯光和踏板场景组。'));
});
$('diagnostics').onclick=()=>enqueue(async()=>{const snapshot=await api(endpoints.dashboard),w=snapshot.wifi||{},p=snapshot.piano||{};const d=snapshot.device,event=String(d.last_error||'').split(' ')[0],device={};for(const key of ['firmware','slot','piano','piano_ready','app','app_ready','busy','queue','dropped','errors','memory','native_memory','native_largest','mtu_piano','mtu_app','led_ready','app_notes','app_sent','piano_notifies','lamp_frames','led_frames','led_errors','wrong_notes','usb_queue_peak','ble_queue_peak','usb_wait_max_ms','ble_wait_max_ms','usb_queue_drop','ble_queue_drop','led_queue_drop','usb_release_drop','ble_release_drop','usb_send_fail','ble_send_fail','led_send_fail','usb_recoveries','stop_requests','silence_groups'])if(d[key]!==undefined)device[key]=d[key];device.error_event=/^[A-Z_]{1,48}$/.test(event)?event:event?'ERROR_RECORDED':'';const safe={version:1,captured_at:new Date().toISOString(),device,wifi:{state:w.state,connected:Boolean(w.ip),ap_active:w.ap_active,retry_in:w.retry_in},piano:{phase:p.phase,enabled:p.enabled,pending:p.pending},lights:config?{count:config.count,brightness:config.brightness,freeplay:config.freeplay,light_mode:config.light_mode,start:config.start,reverse:config.reverse,calibrated_keys:Object.keys(config.note_map||{}).length}:null};const url=URL.createObjectURL(new Blob([JSON.stringify(safe,null,2)],{type:'application/json'})),a=document.createElement('a');a.href=url;a.download='pianoglint-diagnostics.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),2000);notice(t('已导出排障快照，不含 Wi-Fi 名称、地址、密码或会话令牌。'));});
let firmwareStage='idle',firmwareError='';
let onlineInfo=null,onlineChecking=false,onlineInstalling=false,onlineError='';
function firmwareUpdating(){return firmwareStage!=='idle'||onlineChecking||onlineInstalling;}
function syncFirmwareUpdate(){
 const available=Boolean(!sessionClosed&&reachable!==false);
 const busy=Boolean(lastState?.busy||recording&&recording.state!=='idle');
 const input=$('firmwareFile'),file=input.files?.[0];
 const version=file?.name.match(/^piano_glint-(\d{8}\.\d{3})\.bin$/i);
 const capacity=lastState?.firmware_max_bytes;
 let fileError='';
 if(file&&!/\.bin$/i.test(file.name))fileError=t('请选择扩展名为 .bin 的应用固件。');
 else if(file&&!file.size)fileError=t('文件为空，请重新选择固件。');
 else if(file&&capacity===0)fileError=t('设备没有可用的更新分区，请检查设备状态。');
 else if(file&&capacity>0&&file.size>capacity)fileError=t('固件过大，更新分区最多可容纳 ')+capacity.toLocaleString()+t(' 字节。');
 input.disabled=$('firmwareChooseFile').disabled=firmwareUpdating()||!available;
 setText('firmwareChooseFile',file?t('更换文件'):t('选择 .bin 文件'));
 setText('firmwareFileInfo',file?[file.name,version?t('待安装版本 ')+version[1]:'',(file.size/1048576).toFixed(2)+' MiB'].filter(Boolean).join(' · '):'');
 $('firmwareInstall').disabled=input.disabled||!file||!!fileError||!(capacity>0)||busy;
 const updating=firmwareUpdating();
 const installStep=updating||Boolean(file&&!fileError&&capacity>0);
 $('firmwareSelectStep').setAttribute('aria-current',installStep?'false':'step');
 $('firmwareInstallStep').setAttribute('aria-current',installStep?'step':'false');
 $('firmwareStatus').dataset.state=!updating&&(fileError||firmwareError)?'error':firmwareStage;
 if(!updating){
  const message=!available?t('页面会话已失效，请刷新后再试。'):
   fileError?fileError:
   file&&capacity===undefined?t('等待读取设备更新分区容量。'):
   busy?t('请先结束录音、播放或跟弹。'):
   file?t('保存需要保留的设置后，点击「安装并重启」。'):t('请选择 PianoGlint 应用固件。');
  setText('firmwareStatus',firmwareError||message);
 }
 $('firmwareTransfer').hidden=firmwareStage!=='uploading'&&firmwareStage!=='verifying';
 syncOnlineUpdate();
}
function firmwareUpdateStage(stage,message){
 firmwareStage=stage;
 setText('firmwareStatus',message);
 syncFirmwareUpdate();
 renderLibraryBackup();
 renderSettingsActions();
 syncMonitor();
 wifiButtons();
 if(lastPiano)pianoFill(lastPiano);
}
function uploadFirmwareFile(file,headers){
 return new Promise((resolve,reject)=>{
  const xhr=new XMLHttpRequest();
  const progress=$('firmwareProgress');
  const showProgress=value=>{
   progress.value=value;
   setText('firmwarePercent',value+'%');
  };
  showProgress(0);
  xhr.upload.onprogress=event=>{
   if(event.lengthComputable&&event.total>0)showProgress(Math.min(100,Math.floor(event.loaded*100/event.total)));
  };
  xhr.upload.onload=()=>{
   showProgress(100);
   firmwareUpdateStage('verifying',t('文件已发送，等待设备完成写入和校验。'));
  };
  xhr.onload=()=>{
   if(xhr.status>=200&&xhr.status<300&&xhr.response?.restarting)resolve();
   else reject(Error(xhr.response?.error||t('设备未报告更新结果，请检查当前固件版本。')));
  };
  xhr.onerror=()=>reject(Error(t('更新连接中断，请检查当前固件版本后重试。')));
  xhr.ontimeout=()=>reject(Error(t('设备响应超时，请检查当前固件版本后重试。')));
  xhr.open('POST',endpoints.firmwareUpload);
  xhr.timeout=100000;
  xhr.responseType='json';
  for(const [name,value] of Object.entries(headers))xhr.setRequestHeader(name,value);
  xhr.send(file);
 });
}

function syncOnlineUpdate(){
 const available=Boolean(!sessionClosed&&reachable!==false);
 const onlineBusy=onlineChecking||onlineInstalling;
 const localBusy=firmwareStage!=='idle';
 $('firmwareCheck').disabled=onlineBusy||localBusy||!available;
 const install=$('firmwareOnlineInstall');
 install.hidden=!onlineInfo||onlineInfo.up_to_date||onlineBusy||localBusy;
 if(onlineInfo?.latest)setText('firmwareLatest',onlineInfo.latest);
 const status=$('firmwareOnlineStatus');
 status.dataset.state=onlineError?'error':onlineInfo&&!onlineInfo.up_to_date?'available':'';
 let message;
 if(onlineError)message=onlineError;
 else if(onlineChecking)message=t('正在检查官网最新版本…');
 else if(onlineInstalling)message=t('正在下载并写入固件，灯带会显示进度；完成后设备自动重启。');
 else if(!available)message=t('设备未连接可上网的 Wi-Fi，无法检查在线更新。');
 else if(onlineInfo?.up_to_date)message=t('已是最新版本 ')+(onlineInfo.current||lastState?.firmware||'');
 else if(onlineInfo)message=t('发现新版本 ')+onlineInfo.latest+t('，点击下方按钮更新。');
 else message=t('尚未检查在线更新。');
 setText('firmwareOnlineStatus',message);
}
$('firmwareCheck').onclick=async()=>{
 if($('firmwareCheck').disabled)return;
 onlineChecking=true;onlineError='';onlineInfo=null;syncOnlineUpdate();
 try{
  if(!token)token=(await api(endpoints.session)).token;
  onlineInfo=await api(endpoints.firmwareCheck,{},false,30000);
 }catch(e){onlineError=requestError(e);}
 finally{onlineChecking=false;syncOnlineUpdate();}
};
$('firmwareOnlineInstall').onclick=async()=>{
 if($('firmwareOnlineInstall').disabled||!onlineInfo||onlineInfo.up_to_date)return;
 const unsaved=backendDirty||sceneDirty?t('重启后，未保存的设置会丢失。'):'';
 if(!await confirmAction(t('在线更新固件？'),t('将下载并安装 ')+onlineInfo.latest+t('。更新期间请保持设备供电和 Wi-Fi 连接。')+unsaved,t('更新并重启')))return;
 onlineInstalling=true;onlineError='';syncOnlineUpdate();clearTimeout(statusTimer);
 try{
  await api(endpoints.firmwareOnline,{},false,180000);
  firmwareUpdateStage('restarting',t('固件校验通过，设备正在重启。重新连上设备 Wi-Fi 后，刷新本页查看版本。'));
 }catch(e){
  onlineError=requestError(e);
 }finally{
  onlineInstalling=false;syncOnlineUpdate();scheduleStatus();
 }
};
$('firmwareChooseFile').onclick=()=>$('firmwareFile').click();
$('firmwareFile').onchange=()=>{
 firmwareError='';
 syncFirmwareUpdate();
};
$('firmwareInstall').onclick=async()=>{
 if($('firmwareInstall').disabled)return;
 const file=$('firmwareFile').files[0];
 const unsaved=backendDirty||sceneDirty?t('重启后，未保存的设置会丢失。'):'';
 if(!await confirmAction(t('安装固件并重启？'),t('将安装「')+file.name+'」。'+unsaved+t('请保持设备供电和 Wi-Fi 连接。'),t('确认安装')))return;
 if($('firmwareInstall').disabled||$('firmwareFile').files[0]!==file)return;
 firmwareError='';
 firmwareUpdateStage('preparing',t('正在准备更新…'));
 clearTimeout(statusTimer);
 try{
  if(!token)token=(await api(endpoints.session)).token;
  const {ticket}=await api(endpoints.firmwarePrepare,{size:file.size});
  const headers={'Content-Type':'application/octet-stream','X-PGL-Token':token,'X-PGL-OTA-Ticket':ticket};
  firmwareUpdateStage('uploading',t('正在发送固件，请保持此页打开和设备供电。'));
  await uploadFirmwareFile(file,headers);
  firmwareUpdateStage('restarting',t('固件校验通过，设备正在重启。重新连上设备 Wi-Fi 后，刷新本页查看版本。'));
 }catch(e){
  firmwareError=requestError(e);
  firmwareUpdateStage('idle',firmwareError);
  scheduleStatus();
 }
};
$('import').onclick=()=>$('file').click();
$('file').onchange=()=>{
 const input=$('file'),file=input.files[0];
 input.value='';
 if(!file)return;
 return enqueue(async()=>{
  if(sceneDirty)throw Error(t('请先保存或撤回当前场景组草稿。'));
  if(file.size>8192)throw Error(t('备份文件最大 8 KB。'));
  const text=await file.text();
  let backup;
  try{backup=JSON.parse(text);}
  catch{throw Error(t('请选择有效的 PianoGlint 备份文件。'));}
  sceneRevision++;
  readResult(await api(endpoints.import,backup));
  notice(t('备份已应用。核对灯光和场景组后，点击「保存设置」。'));
 });
};
$('reset').onclick=async()=>{
 if($('reset').disabled)return;
 if(!await confirmAction(t('预览默认灯光设置？'),t('将预览默认灯光和灯位，并移除当前自定义灯光预设。保存后生效，也可以撤回。'),t('恢复默认并预览')))return;
 return enqueue(async()=>{
  if(sceneDirty)throw Error(t('请先保存或撤回当前场景组草稿。'));
  readResult(await api(endpoints.reset,{}));
  notice(t('默认灯光设置已应用，可试弹后保存。'));
 });
};
$('wifiOff').onclick=async()=>{
 if(firmwareUpdating()||sessionClosed)return;
 if(!await confirmAction(t('结束本次配置？'),t('管理页和家庭 Wi-Fi 会关闭，蓝牙练琴继续。下次访问需要重启设备。'),t('结束配置'),true))return;
 return enqueue(async()=>{
  await api(endpoints.wifiOff,{});
  sessionClosed=true;
  $('onlineDot').classList.remove('on');
  setText('onlineText',t('配置已结束'));
  setText('link',t('需重启后访问'));
  $('link').title=t('需重启后访问');
  refreshPanels(true);
  wifiButtons();
  if(lastPiano)pianoFill(lastPiano);
  notice(t('配置服务已关闭，蓝牙练琴继续。重启设备可重新访问。'));
 });
};

// First-run checklist derived from the device snapshot: no extra API or
// persisted flag, so the list stays accurate after backup restore or reset.
function renderStartupGuide(){
 const guide=$('startupGuide');
 if(!guide||!config)return;
 const ready=Boolean(lastState?.piano_ready&&lastState?.led_ready);
 const saved=Boolean(lastState?.settings_source&&lastState.settings_source!=='defaults');
 const states={connect:ready,strip:saved,keys:Object.keys(config.note_map||{}).length>0,save:saved&&!backendDirty};
 let firstTodo='';
 for(const item of guide.querySelectorAll('[data-step]')){
  const key=item.dataset.step,done=Boolean(states[key]),optional=item.dataset.optional==='true';
  item.dataset.state=done?'done':optional?'optional':'todo';
  item.querySelector('.startup-mark').textContent=done?'✓':optional?'·':'○';
  const source=done?'已完成':optional?'按需':'待完成',badge=item.querySelector('.startup-badge');
  badge.dataset.i18nText=source;badge.textContent=t(source);
  if(!done&&!optional&&!firstTodo)firstTodo=key;
  if(firstTodo===key)item.setAttribute('aria-current','step');else item.removeAttribute('aria-current');
 }
 setText('startupSummary',t('已完成 ')+['connect','strip','save'].filter(key=>states[key]).length+t(' / 3 项必做'));
 guide.hidden=false;
}
