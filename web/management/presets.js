const presetRgb=value=>[1,3,5].map(i=>parseInt(value.slice(i,i+2),16));
const presets=[
 {name:t('清晰双色'),low:'#275dff',high:'#ff9d36',brightness:48},
 {name:t('夜间柔光'),low:'#63b6ff',high:'#d58cff',brightness:18},
 {name:t('温暖琴房'),low:'#ffbe63',high:'#5ac6ad',brightness:36}
];
const presetChoices=presets.map(preset=>{
 const button=document.createElement('button');
 button.type='button';
 button.className='preset';
 const swatches=document.createElement('span');
 swatches.className='swatches';
 for(const color of [preset.low,preset.high]){
  const sample=document.createElement('i');sample.style.background=color;swatches.appendChild(sample);
 }
 button.append(swatches,document.createTextNode(preset.name));
 button.onclick=()=>{
  if(!config)return;
  enqueue(async()=>{readResult(await api(endpoints.preview,{brightness:preset.brightness,color_mode:'gradient',palette_low:presetRgb(preset.low),palette_high:presetRgb(preset.high),gradient_stops:[]}));notice(t('已应用「')+preset.name+t('」，可试亮配色。'));});
 };
 $('presets').appendChild(button);
 return button;
});
let paletteRevision=0,palettePending=false;
$('testPreset').onclick=()=>{
 if(palettePending)return;
 palettePending=true;
 presetButtons();
 return enqueue(async()=>{
  try{
   const enabled=!lastState?.palette_preview;
   if(enabled&&!config.brightness)throw Error(t('总亮度为 0，请先调高亮度。'));
   const result=await api(endpoints.test,{palette:enabled});
   paletteRevision++;
   if(lastState)lastState.palette_preview=result.palette_preview;
  }finally{palettePending=false;presetButtons();}
 });
};
const appearanceKeys=['brightness','color_a','color_b','color_wrong','hand_left_color','hand_right_color','background','background_level','background_enabled','velocity','fade_ms','adjacent','adjacent_level','light_mode','mode_ms','pulse_radius','pulse_flicker','color_mode','palette_low','palette_high','velocity_curve','gradient_stops','scale_key','zone_limits','zone_colors','adjacent_palette','rainbow_flow','rainbow_palette','rainbow_scale','rainbow_offset','note_density_palette'];
function appearanceOf(value){const appearance={};for(const key of appearanceKeys)if(Object.hasOwn(value,key))appearance[key]=structuredClone(value[key]);return appearance;}
function presetButtons(){
 const selected=Boolean($('presetSelect').value), unavailable=!config||sessionClosed||reachable===false;
 for(const [index,button] of presetChoices.entries()){
  const preset=presets[index];
  button.disabled=unavailable;
  const matches=config&&config.color_mode==='gradient'&&!config.gradient_stops?.length&&config.brightness===preset.brightness&&
   hex(config.palette_low)===preset.low&&hex(config.palette_high)===preset.high;
  button.setAttribute('aria-pressed',String(Boolean(matches)));
 }
 const testUnavailable=unavailable||!lastState?.led_ready||Boolean(lastState.busy);
 const paletteActive=Boolean(lastState?.palette_preview);
 $('testPreset').disabled=palettePending||unavailable||(!paletteActive&&(testUnavailable||layoutPreviewActive));
 $('testPreset').setAttribute('aria-pressed',String(paletteActive));
 setText('testPreset',paletteActive?t('关闭配色预览'):t('试亮配色'));
 const name=$('presetName').value.trim();
 const rows=config?.presets||[],replacing=rows.some(row=>row.name===name);
 const full=rows.length>=4&&!replacing;
 $('presetSelect').disabled=unavailable||!rows.length;
 $('storePreset').disabled=unavailable||!name||full;
 setText('storePreset',replacing?t('覆盖同名预设'):t('加入预设'));
 setText('presetNameHint',full?t('已存满 4 组。可输入已有名称覆盖，或先移除一组。'):'');
 $('applyPreset').disabled=$('deletePreset').disabled=unavailable||!selected;
}
function renderPresets(){
 const select=$('presetSelect'),rows=config.presets,previous=select.value;
 select.replaceChildren(new Option(rows.length?t('选择预设'):t('还没有自定义预设'),''));
 for(const row of rows)select.add(new Option(row.name,row.name));
 select.value=rows.some(row=>row.name===previous)?previous:'';
}
$('presetSelect').onchange=presetButtons;
$('presetName').oninput=presetButtons;
$('applyPreset').onclick=()=>{
 const row=config?.presets.find(item=>item.name===$('presetSelect').value);
 if(row)enqueue(async()=>{readResult(await api(endpoints.preview,row.appearance));notice(t('已应用「')+row.name+t('」，可试亮配色。'));});
};
$('storePreset').onclick=async()=>{
 try{
  const name=$('presetName').value.trim();
  if(!name)throw Error(t('请输入预设名称'));
  if(config.presets.some(row=>row.name===name)&&!await confirmAction(t('覆盖同名预设？'),t('将用当前的灯光设置替换「')+name+'」。',t('覆盖预设')))return;
  const appearance=appearanceOf(config);
  enqueue(async()=>{
   readResult(await api(endpoints.presetsStore,{name,appearance}));
   $('presetSelect').value=name;
   if($('presetName').value.trim()===name)$('presetName').value='';
   presetButtons();
   notice(t('预设已加入。点底部「保存设置」后会保留。'));
  });
 }catch(e){notice(e.message,true);}
};
$('deletePreset').onclick=async()=>{
 const name=$('presetSelect').value;
 if(!name)return;
 if(!await confirmAction(t('移除灯光预设？'),t('将从列表移除「')+name+t('」。保存前可以撤回。'),t('移除预设'),true))return;
 return enqueue(async()=>{
  readResult(await api(endpoints.presetsDelete,{name}));
  notice(t('已移除预设，确认后点击底部保存。'));
 });
};
