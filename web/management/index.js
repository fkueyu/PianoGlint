// Management page behaviour: status polling, settings forms, presets,
// recordings and the song library. tools/build_management.py inlines this
// file into index.html, which the firmware serves as the device page.
'use strict';
/* shared endpoints */
let token='';const $=id=>document.getElementById(id);
let config=null,configLoading=false,reachable=null,queue=Promise.resolve(),sessionClosed=false,backendDirty=false,lastState=null;
const offline=()=>sessionClosed||reachable===false||!token;
const hex=value=>'#'+value.map(n=>n.toString(16).padStart(2,'0')).join('');
function setText(id,text){
 const value=String(text??''),node=$(id),rendered=t(value);
 node.dataset.i18nText=value;
 if(node.textContent!==rendered)node.textContent=rendered;
}
function actionFeedback(id,text,error=false){
 $(id).dataset.state=error?'error':'';
 setText(id,text);
}
function requestError(error){
 return error.name==='AbortError'?t('设备响应超时，请检查连接后重试。'):error.message;
}
// Canonical disabled reasons: one condition -> one translatable sentence.
// setDisabled() is the only place that writes .disabled for state-driven
// controls, so tooltips, accessible descriptions and host tests share one map.
const DISABLED_REASONS={
 offline:'设备离线，请等待重连。',
 busy:'设备正在处理中，请稍候。',
 playing:'请先停止当前播放。',
 noSong:'请先选择一首曲目。',
 noPiano:'连接 USB 钢琴后即可播放或跟弹。',
 noLeds:'灯带就绪后可跟弹。',
 cannotMark:'播放本曲并开启片段循环后，才能用当前进度设点。',
 cannotPoint:'请把选点移动到曲目有效位置后再设点。',
};
function disabledReason(key){return DISABLED_REASONS[key]||'';}
function setDisabled(id,condition,reasonKey){
 const node=$(id),disabled=Boolean(condition),source=disabled?disabledReason(reasonKey):'';
 node.disabled=disabled;
 if(source){
  node.dataset.disabledReason=source;
  node.setAttribute('title',t(source));
  node.setAttribute('aria-description',t(source));
 }else{
  delete node.dataset.disabledReason;
  node.removeAttribute('title');
  node.removeAttribute('aria-description');
 }
 return source;
}
function confirmAction(title,detail,label,destructive=false){
 const dialog=$('confirmAction');
 if(typeof dialog.showModal!=='function')return Promise.resolve(window.confirm(title+'\n\n'+detail));
 if(dialog.open)return Promise.resolve(false);
 setText('confirmTitle',title);
 setText('confirmDetail',detail);
 setText('confirmSubmit',label);
 $('confirmSubmit').classList[destructive?'add':'remove']('danger');
 dialog.returnValue='';
 dialog.showModal();
 $('confirmCancel').focus();
 return new Promise(resolve=>{
  dialog.addEventListener('close',()=>resolve(dialog.returnValue==='confirm'),{once:true});
 });
}
let noticeTimer=null;
function notice(text,error=false){
 clearTimeout(noticeTimer);
 setText('message',text);
 $('message').className=error?'error':'';
 renderSettingsActions();
 if(text&&!error)noticeTimer=setTimeout(()=>notice(''),3000);
}
function enqueue(job){queue=queue.then(job).catch(e=>notice(requestError(e),true));return queue;}
function api(path,value,binary=false,timeoutMs){
 const opt=value===undefined?{}:{method:'POST',headers:{'Content-Type':'application/json','X-PGL-Token':token},body:JSON.stringify(value)};
 return request(path,opt,binary,timeoutMs);
}
async function request(path,opt,binary=false,timeoutMs=15000){if(sessionClosed)throw Error(t('配置服务已关闭，请重启设备后访问'));const controller=new AbortController(),timeout=setTimeout(()=>controller.abort(),timeoutMs);opt.signal=controller.signal;try{
 let response;
 try{response=await fetch(path,opt);}catch(e){
  if(e.name==='AbortError')throw e;
  throw Error(t('连不上设备，请检查 Wi-Fi 后重试。'));
 }
 if(binary&&response.ok)return await response.blob();
 let result;try{result=await response.json();}catch(e){throw Error(t('设备响应不完整，请检查网络后刷新'));}if(!response.ok)throw Error(result.error||t('操作未完成'));return result;}finally{clearTimeout(timeout);}}
const pageLinks=[...document.querySelectorAll('[data-page]')];
let currentPage='';
function showPage(name,focus=false){
 const active=pageLinks.find(link=>link.dataset.page===name)||pageLinks[0];
 if(currentPage===active.dataset.page)return;
 currentPage=active.dataset.page;
 for(const link of pageLinks){
  $(link.dataset.page).hidden=link!==active;
  if(link===active)link.setAttribute('aria-current','page');
  else link.removeAttribute('aria-current');
 }
 const title=$('pageTitle');
 setText('pageTitle',active.textContent);
 title.hidden=false;
 document.title=active.textContent+' · PianoGlint';
 if(focus)title.focus({preventScroll:true});
 $('mainContent').scrollTop=0;
 requestAnimationFrame(()=>{$('mainContent').scrollTop=0;});
 refreshPanels(true);
 syncPanels();
}
for(const link of pageLinks){
 link.onclick=event=>{
  if(event.button!==0||event.metaKey||event.ctrlKey||event.shiftKey||event.altKey)return;
  event.preventDefault();
  const name=link.dataset.page;
  if(name===currentPage)return;
  history.pushState(null,'','#'+name);
  showPage(name,true);
 };
}
function restorePage(focus=false){
 const name=location.hash.slice(1);
 const legacy={lights:$('nav-lights').getAttribute('href'),mapping:$('nav-mapping').getAttribute('href')};
 if(Object.hasOwn(legacy,name)){location.replace(legacy[name]);return;}
 showPage(name,focus);
}
window.addEventListener('hashchange',()=>restorePage(true));
let settingsPending='',freeplayPending=false;
function renderSettingsActions(){
 const visible=backendDirty&&currentPage!=='practice'&&!sessionClosed;
 const busy=Boolean(lastState?.busy||firmwareUpdating());
 const disabled=offline()||busy||!!settingsPending||freeplayPending||scenePending;
 $('settingsActions').hidden=!visible;
 $('messageBar').hidden=!visible&&!$('message').textContent;
 $('settingsRevert').disabled=$('settingsSave').disabled=disabled;
 setText('settingsStatus',settingsPending||(offline()?t('设备离线，连接后可保存。'):
  busy?t('结束练琴或更新后可保存。'):t('预览已应用，尚未保存。')));
}
function finishSettings(revert){
 const button=$(revert?'settingsRevert':'settingsSave');
 if(button.disabled||!backendDirty)return;
 settingsPending=revert?t('正在撤回修改…'):t('正在保存设置…');
 renderSettingsActions();
 return enqueue(async()=>{
  try{
   sceneRevision++;
   readResult(await api(revert?endpoints.revert:endpoints.save,{}));
   await readScenes();
   notice(revert?t('已恢复上次保存的设置。'):t('设置已保存。'));
  }finally{settingsPending='';renderSettingsActions();}
 });
}
$('settingsSave').onclick=()=>finishSettings(false);
$('settingsRevert').onclick=async()=>{
 if($('settingsRevert').disabled||!backendDirty)return;
 if(await confirmAction(t('撤回设备设置？'),t('灯光、灯位、预设和已导入场景将恢复到上次保存的设置。'),t('撤回修改')))return finishSettings(true);
};
function fill(result){
 config=result.config;
 backendDirty=result.dirty;
 applyHandColors();
 renderPresets();
 presetButtons();
 if(!freeplayPending)$('practiceFreeplay').checked=Boolean(config.freeplay);
 renderSettingsActions();
}
let listRenderAt=0;
function refreshPanels(force=false){
 // The status poll runs every 250 ms while a song plays; rebuilding the
 // library and scene lists that often churns the DOM for nothing.
 presetButtons();renderPractice();renderRecording();syncMonitor();syncFirmwareUpdate();syncOnboardLed();renderSettingsActions();
 const now=performance.now();
 if(!force&&now-listRenderAt<1000)return;
 listRenderAt=now;
 renderLibrary();renderScenes();
}
function readResult(result){
 fill(result);refreshPanels(true);
}
let layoutPreviewActive=false;

initThemeMode();
setThemeTextResolver(t);
bindThemeToggles();
