// Panel lifecycle: the three practice sub-panels share one visibility switch
// and one page-level refresh path. Keeping this last makes the module order
// explicit: shell -> devices/scenes/library/monitor -> panel refresh.
function syncPanels(){
 for(const id of ['libraryPanel','scenePanel','monitorPanel'])$(id).hidden=false;
 if(!$('practice').hidden&&!document.hidden){
  if(libraryItems===null&&$('libraryLoadRetry').hidden)readLibrary();
  else renderLibrary();
 }
 readScenes();
 syncMonitor();
 renderStartupGuide();
}
document.addEventListener('visibilitychange',()=>{
 if(document.hidden)clearLibraryClicks();
 syncPanels();
});

// Cross-module unsaved-work guard. This file loads last, after scene and
// firmware state exist, so the handler never touches a binding in its TDZ.
window.addEventListener('beforeunload',event=>{
 const hasLocalChanges=sceneDirty||(firmwareUpdating()&&firmwareStage!=='restarting');
 if(!hasLocalChanges)return;
 event.preventDefault();
 event.returnValue='';
});

// Translate the page after all modules have produced their initial DOM.
initLanguageControls();

// Re-render dynamic labels in the new language. Static labels are updated by
// the same one-time language pass; no DOM observer is needed afterwards.
window.addEventListener('pianoglint-language', () => {
  refreshPanels(true);
  if (lastState) renderStatus(lastState);
  renderSettingsActions();
  syncPanels();
  syncThemeToggles();
  for (const node of document.querySelectorAll('[data-i18n-text]')) node.textContent = t(node.dataset.i18nText);
  const active = pageLinks.find(link => link.dataset.page === currentPage);
  if (active) document.title = active.textContent + ' · PianoGlint';
});
