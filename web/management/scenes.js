let sceneSnapshot=null,sceneReading=false,scenePending=false,sceneRevision=0,sceneDirty=false;
let sceneEditBase=null,sceneCreating=false,sceneMenuKey='';
let savedPresetNames=[],sceneChoicesKey='';
const sceneSlots=['sceneSlot1','sceneSlot2','sceneSlot3','sceneSlot4'];

function selectedSceneGroup(snapshot){
 return snapshot?.groups.find(group=>group.name===snapshot.selected);
}
function renderScenes(){
 const names=config?.presets.map(row=>row.name)||[];
 if(config&&!backendDirty)savedPresetNames=names;
 const editing=sceneEditBase||sceneSnapshot;
 const group=selectedSceneGroup(editing);
 const groupNames=editing?.groups.map(row=>row.name)||[];
 const menuKey=JSON.stringify([groupNames,sceneCreating]);
 if(menuKey!==sceneMenuKey){
  const select=$('sceneGroup');
  select.replaceChildren(...(sceneCreating?[new Option(t('新场景组'),'')]:[]),
   ...groupNames.map(name=>new Option(name,name)));
  sceneMenuKey=menuKey;
 }
 $('sceneGroup').value=sceneCreating?'':editing?.selected||'';
 const choicesKey=JSON.stringify([names,group?.names]);
 if(choicesKey!==sceneChoicesKey){
  const choices=[...new Set([...names,...(group?.names||[])])];
  for(const id of sceneSlots){
   const select=$(id),previous=select.value;
   select.replaceChildren(new Option(t('不设置'),''));
   for(const name of choices)select.add(new Option(names.includes(name)?name:name+t('（预设已移除）'),name));
   select.value=choices.includes(previous)?previous:'';
  }
  sceneChoicesKey=choicesKey;
 }
 const unavailable=offline()||!config||!sceneSnapshot||scenePending;
 const busy=Boolean(lastState?.busy);
 const staged=Boolean(sceneSnapshot?.dirty);
 const editLocked=unavailable||staged;
 const groupLocked=editLocked||busy||sceneDirty;
 $('sceneGroup').disabled=groupLocked;
 $('sceneAdd').disabled=groupLocked||groupNames.length>=sceneSnapshot?.max_groups;
 $('sceneGroupName').disabled=editLocked;
 $('sceneDelete').hidden=groupNames.length<2||sceneDirty;
 $('sceneDelete').disabled=groupLocked||groupNames.length<2;
 $('sceneRevert').hidden=!sceneDirty;
 $('sceneRevert').disabled=scenePending;
 const pedal=Number($('scenePedal').value);
 $('scenePedal').disabled=editLocked;
 $('scenePedalHelp').hidden=pedal!==64;
 $('sceneTriggerField').hidden=!pedal;
 $('sceneTrigger').disabled=editLocked||!pedal;
 for(const id of sceneSlots)$(id).disabled=editLocked||(!names.length&&!group?.names.length);
 $('sceneSave').disabled=editLocked||busy||!sceneDirty||!$('sceneGroupName').value.trim();
 $('sceneNext').disabled=unavailable||sceneDirty||!group?.names.some(name=>names.includes(name));
 if(offline())setText('sceneStatus',t('连接设备后可设置场景。'));
 else if(sceneSnapshot){
  const active=sceneSnapshot.active;
  const selected=selectedSceneGroup(sceneSnapshot);
  const action=selected?.trigger==='release'?t('抬起'):t('踩下');
  const message=active?t('当前场景 · ')+active:selected?.pedal?t('等待')+action+t('踏板或手动切换。'):t('踏板切换已关闭。');
  setText('sceneStatus',staged?t('场景组已导入，待保存。')+message:message);
 }
}
function writeSceneFields(group){
 $('sceneGroupName').value=group?.name||'';
 $('scenePedal').value=group?.pedal||0;
 $('sceneTrigger').value=group?.trigger||'press';
 sceneSlots.forEach((id,index)=>$(id).value=group?.names[index]||'');
 renderScenes();
}
function clearSceneDraft(){
 sceneDirty=false;
 sceneEditBase=null;
 sceneCreating=false;
 renderScenes();
 writeSceneFields(selectedSceneGroup(sceneSnapshot));
}
function fillScenes(result){
 const updated=JSON.stringify(selectedSceneGroup(result))!==JSON.stringify(selectedSceneGroup(sceneSnapshot));
 sceneSnapshot=result;
 renderScenes();
 if(!sceneDirty&&updated)writeSceneFields(selectedSceneGroup(result));
}
async function readScenes(){
 if(sceneReading||scenePending||offline()||document.hidden||$('scenes').hidden)return;
 const revision=sceneRevision;
 sceneReading=true;
 try{
  const result=await api(endpoints.scenes);
  if(!scenePending&&revision===sceneRevision)fillScenes(result);
 }catch(error){
  if(!sceneSnapshot)setText('sceneStatus',t('场景读取失败，正在等待设备响应。'));
 }finally{sceneReading=false;}
}
function sceneJob(path,value,message=''){
 if(scenePending)return;
 scenePending=true;
 sceneRevision++;
 renderScenes();
 renderSettingsActions();
 return enqueue(async()=>{
  try{
   const result=await api(path,value);
   if(path===endpoints.scenes){
    sceneSnapshot=result;
    clearSceneDraft();
    notice(message);
   }else{
    fillScenes(result);
   }
  }finally{scenePending=false;renderScenes();renderSettingsActions();}
 });
}
function changeSceneDraft(){
 if(!sceneSnapshot)return;
 if(!sceneDirty)sceneEditBase=sceneSnapshot;
 sceneDirty=true;
 renderScenes();
}
function saveSceneGroups(snapshot,selected,groups,message){
 return sceneJob(endpoints.scenes,{revision:snapshot.revision,selected,groups},message);
}
for(const id of ['scenePedal','sceneTrigger',...sceneSlots])$(id).onchange=changeSceneDraft;
$('sceneGroupName').oninput=changeSceneDraft;
$('sceneGroup').onchange=()=>{
 const name=$('sceneGroup').value,snapshot=sceneSnapshot;
 if(!snapshot||sceneDirty||name===snapshot.selected||!snapshot.groups.some(group=>group.name===name))return;
 return saveSceneGroups(snapshot,name,snapshot.groups,t('已启用「')+name+'」。');
};
$('sceneAdd').onclick=()=>{
 if(!sceneSnapshot||sceneDirty||sceneSnapshot.groups.length>=sceneSnapshot.max_groups)return;
 sceneCreating=true;
 changeSceneDraft();
 writeSceneFields(null);
 $('sceneGroupName').focus();
};
$('sceneRevert').onclick=clearSceneDraft;
$('sceneDelete').onclick=async()=>{
 const snapshot=sceneSnapshot;
 if(!snapshot||sceneDirty||snapshot.groups.length<2)return;
 const name=snapshot.selected;
 if(!await confirmAction(t('删除场景组？'),'「'+name+t('」会从场景组列表移除。'),t('删除场景组'),true))return;
 const remaining=snapshot.groups.filter(group=>group.name!==name);
 return saveSceneGroups(snapshot,remaining[0].name,remaining,t('场景组已删除。'));
};
$('sceneSave').onclick=async()=>{
 const snapshot=sceneEditBase;
 if(!snapshot)return;
 const name=$('sceneGroupName').value.trim();
 const pedal=Number($('scenePedal').value),names=sceneSlots.map(id=>$(id).value).filter(Boolean);
 if(!name){notice(t('请输入场景组名称。'),true);return;}
 if(snapshot.groups.some(group=>group.name===name&&(sceneCreating||group.name!==snapshot.selected))){
  notice(t('场景组名称已存在。'),true);return;
 }
 if(pedal&&!names.length){notice(t('请选择至少一个场景，或关闭踏板切换。'),true);return;}
 if(new Set(names).size!==names.length){notice(t('请为每个场景选择不同的预设。'),true);return;}
 if(names.some(name=>!savedPresetNames.includes(name)||!config.presets.some(row=>row.name===name))){
  notice(t('请先在「灯光预设」里保存要使用的预设。'),true);
  return;
 }
 const creating=sceneCreating;
 if(pedal===64&&(creating||selectedSceneGroup(snapshot)?.pedal!==64)&&
   !await confirmAction(t('用延音踏板切换场景？'),t('正常使用延音踏板时也会轮换灯光预设。'),t('启用并保存')))return;
 const next={name,pedal,names,trigger:$('sceneTrigger').value};
 const groups=creating?[...snapshot.groups,next]:snapshot.groups.map(group=>group.name===snapshot.selected?next:group);
 return saveSceneGroups(snapshot,name,groups,t('场景组已保存。'));
};
$('sceneNext').onclick=()=>sceneJob(endpoints.scenesNext,{});
