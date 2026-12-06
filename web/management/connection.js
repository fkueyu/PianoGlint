let wifiPending=false,wifiSaved=false,wifiSettingsInitialized=false,wifiQrUrl='';
function wifiButtons(){
 const locked=wifiPending||Boolean(lastState?.busy)||offline()||firmwareUpdating();
 for(const id of ['wifiConnect','wifiScan'])$(id).disabled=locked;
 for(const id of ['wifiRetry','wifiForget']){
  $(id).disabled=locked||!wifiSaved;
  $(id).hidden=!wifiSaved;
 }
}
function renderWifiStatus(w){
 const labels={idle:t('未连接'),queued:t('等待连接'),connecting:t('连接中'),saving:t('待保存'),connected:t('已连接'),error:t('连接失败')};
 const details={
  idle:w.saved_ssid?t('已保存「')+w.saved_ssid+t('」，可以手动重连。'):t('用于在局域网内打开管理页，练琴时可选。'),
  queued:t('准备连接「')+w.ssid+'」。',
  connecting:t('正在连接「')+w.ssid+t('」，通常在 20 秒内完成。'),
  saving:t('已连上「')+w.ssid+t('」。练琴结束后会自动保存。'),
  connected:w.ssid||t('已连接路由器。'),
  error:w.error||t('请检查网络名称和密码，然后重试。'),
 };
 setText('wifiConnectionStatus',labels[w.state]||t('读取中'));
 actionFeedback('wifiState',details[w.state]||t('正在读取网络状态…'),w.state==='error');
 setText('wifiSettingsLabel',w.saved||w.ip?t('管理 Wi-Fi'):t('设置 Wi-Fi'));
 if(!wifiSettingsInitialized){
  $('wifiSettings').open=!w.ip;
  wifiSettingsInitialized=true;
 }

 const address=w.ip||(w.ap_active&&w.ap_ip)||'';
 $('wifiAddress').hidden=!address;
 if(address){
  setText('wifiAddressLabel',w.ip?t('管理地址'):t('热点管理地址'));
  const link=$('wifiAddressLink'),url='http://'+address+'/';
  if(link.href!==url)link.href=url;
  setText('wifiAddressLink',address);
 }
 const host=w.mdns||'',hostUrl=host?'http://'+host+'/':'';
 $('wifiHostRow').hidden=!host;
 if(host){
  const hostLink=$('wifiHostLink');
  if(hostLink.href!==hostUrl)hostLink.href=hostUrl;
  setText('wifiHostLink',host);
 }
 const qrUrl=address?'http://'+address+'/':'';
 $('wifiQr').hidden=!qrUrl;
 if(qrUrl&&qrUrl!==wifiQrUrl){
  const image=$('wifiQrImage');
  try{
   image.innerHTML=qrSvg(qrUrl);
   image.setAttribute('aria-label',qrUrl);
   wifiQrUrl=qrUrl;
  }catch(e){$('wifiQr').hidden=true;}
 }
 let transition='';
 if(w.ip&&Number.isFinite(w.ap_closes_in)){
  transition=t('热点将在约 ')+w.ap_closes_in+t(' 秒后关闭。切回家庭 Wi-Fi 后，请用上方地址访问。');
 }else if(Number.isFinite(w.retry_in)){
  transition=w.retry_in>0?t('约 ')+w.retry_in+t(' 秒后自动重连。'):t('空闲时会自动重连。');
 }
 $('wifiTransition').hidden=!transition;
 setText('wifiTransition',transition);
}
function wifiFill(w){
 $('wifiStateBox').dataset.state=w.state;
 wifiSaved=w.saved;
 wifiButtons();
 if(!$('wifiSsid').value&&w.saved_ssid)$('wifiSsid').value=w.saved_ssid;
 renderWifiStatus(w);
}
function wifiJob(job,feedback='wifiState'){
 if(wifiPending||offline()||firmwareUpdating()||lastState?.busy)return;
 wifiPending=true;
 wifiButtons();
 return enqueue(async()=>{
  try{await job();}
  catch(e){actionFeedback(feedback,e.name==='AbortError'?t('请求超时。请重新连接后刷新查看结果。'):e.message,true);}
  finally{wifiPending=false;wifiButtons();}
 });
}
$('wifiShowPassword').onchange=()=>$('wifiPassword').type=$('wifiShowPassword').checked?'text':'password';
$('wifiForm').onsubmit=e=>{e.preventDefault();const value={ssid:$('wifiSsid').value,password:$('wifiPassword').value};wifiJob(async()=>{wifiFill(await api(endpoints.wifiConnect,value));$('wifiPassword').value='';});};
$('wifiScan').onclick=()=>{
 const feedback='wifiScanStatus';
 return wifiJob(async()=>{
  $(feedback).hidden=false;
  actionFeedback(feedback,t('正在查找附近网络…'));
  let result=await api(endpoints.wifiScan,{});
  for(let poll=0;result.pending&&poll<40;poll++){
   await new Promise(resolve=>setTimeout(resolve,300));
   result=await api(endpoints.wifiScan,{});
  }
  if(result.pending)throw Error(t('Wi-Fi 扫描超时'));
  const select=$('wifiNetworks');
  select.replaceChildren(new Option(t('请选择网络'),''));
  for(const row of result.networks)select.add(new Option(row.ssid+' · '+row.rssi+' dBm'+(row.secure?t(' · 需密码'):t(' · 开放网络')),row.ssid));
  $('wifiChoices').hidden=!result.networks.length;
  $(feedback).hidden=Boolean(result.networks.length);
  actionFeedback(feedback,result.networks.length?'':t('未发现 2.4 GHz 网络，可以手动填写名称。'));
 },feedback);
};
$('wifiNetworks').onchange=()=>{if($('wifiNetworks').value){$('wifiSsid').value=$('wifiNetworks').value;$('wifiPassword').value='';$('wifiPassword').focus();}};
$('wifiRetry').onclick=()=>wifiJob(async()=>wifiFill(await api(endpoints.wifiRetry,{})));
$('wifiForget').onclick=async()=>{if(await confirmAction(t('忘记已保存的 Wi-Fi？'),t('家庭网络会断开。之后可连到 PianoGlint 热点重新配网。'),t('忘记网络'),true))wifiJob(async()=>{wifiFill(await api(endpoints.wifiForget,{}));$('wifiSsid').value='';$('wifiPassword').value='';});};

let stopSoundPending=false;
$('stopSound').onclick=async()=>{
 if(stopSoundPending)return;
 stopSoundPending=true;
 $('stopSound').disabled=true;
 try{
  await api(endpoints.controlStopsound,{});
  notice(t('已提交清音并清空待发音符。若 iPad 仍在播放，请同时停止试听。'));
 }catch(error){notice(error.message,true);}
 finally{stopSoundPending=false;renderPractice();}
};
let pianoPending=false,lastPiano=null;
function pianoFill(p){
 lastPiano=p;
 const state=p.error?'error':p.pending?'initializing':p.phase;
 const labels={ready:t('已就绪'),initializing:t('连接中'),idle:t('待连接'),paused:t('已暂停'),disabled:t('自动转发已关闭'),error:t('连接异常')};
 const hints={
  initializing:t('正在识别钢琴的 USB MIDI 接口。'),
  idle:t('打开钢琴电源，将钢琴的 USB COMPUTER 口接到 S3 的 USB 口。'),
  paused:t('恢复转发后，S3 可以继续和钢琴收发 MIDI。'),
  disabled:t('恢复转发后，S3 会重新启用自动转发。'),
 };
 const ready=state==='ready';
 const locked=pianoPending||Boolean(lastState?.busy)||Boolean(p.pending)||offline()||firmwareUpdating();
 $('pianoStateBox').dataset.state=state;
 setText('pianoState',labels[state]||t('读取中'));
 $('usbConnectionHelp').hidden=ready;
 setText('usbConnectionHelp',ready?'':p.error||hints[state]||t('正在检查 USB 连接。'));
 setText('pianoRetry',state==='paused'||state==='disabled'?t('恢复转发'):t('重试 USB'));
 $('pianoRetry').hidden=ready;
 $('pianoRetry').disabled=locked||ready;
 $('pianoPause').hidden=!ready;
 $('pianoPause').disabled=locked||!ready;
 $('pianoForget').disabled=locked||state==='disabled';
}
function pianoJob(action){
 if(pianoPending||offline()||firmwareUpdating())return;
 pianoPending=true;
 if(lastPiano)pianoFill(lastPiano);
 actionFeedback('pianoActionStatus',t('正在处理 USB 转发请求…'));
 return enqueue(async()=>{
  try{
   pianoFill(await api(endpointBases.pianoAction+action,{}));
   actionFeedback('pianoActionStatus','');
  }catch(error){actionFeedback('pianoActionStatus',requestError(error),true);}
  finally{
   pianoPending=false;
   if(lastPiano)pianoFill(lastPiano);
  }
 });
}
$('pianoRetry').onclick=()=>pianoJob('retry');
$('pianoPause').onclick=()=>pianoJob('pause');
$('pianoForget').onclick=async()=>{
 const title=t('关闭 USB MIDI 自动转发？');
 const detail=t('S3 将停止为钢琴转发 MIDI。可随时在这里恢复。');
 if(await confirmAction(title,detail,t('关闭自动转发')))pianoJob('forget');
};
