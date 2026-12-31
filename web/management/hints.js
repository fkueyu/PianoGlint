// Panel descriptions sit behind an info icon. Marking a hint paragraph with
// data-info-hint moves its text into a popover beside the heading that
// precedes it; the paragraph itself is only hidden, so without JavaScript the
// description still reads inline. tools/build_management.py inlines this file
// into index.html.
'use strict';
(function(){
 if(typeof document==='undefined'||typeof document.querySelectorAll!=='function')return;
 const hints=Array.from(document.querySelectorAll('p.hint[data-info-hint]'));
 if(!hints.length)return;
 let open=null;
 function close(){
  if(!open)return;
  open.button.setAttribute('aria-expanded','false');
  open.popover.hidden=true;
  open=null;
 }
 function show(button,popover){
  close();
  popover.hidden=false;
  button.setAttribute('aria-expanded','true');
  // Fixed positioning keeps the popover clear of the scrolling panel it sits in.
  const rect=button.getBoundingClientRect(),width=popover.offsetWidth;
  popover.style.left=Math.min(Math.max(8,rect.left),Math.max(8,window.innerWidth-width-8))+'px';
  popover.style.top=(rect.bottom+6)+'px';
  open={button,popover};
 }
 document.addEventListener('click',event=>{
  if(!open||open.button.contains(event.target)||open.popover.contains(event.target))return;
  close();
 });
 document.addEventListener('keydown',event=>{
  if(event.key!=='Escape'||!open)return;
  const button=open.button;
  close();
  button.focus();
 });
 document.addEventListener('scroll',close,true);
 window.addEventListener('resize',close);
 for(const hint of hints){
  const heading=hint.previousElementSibling;
  if(!heading||!/^H[1-4]$/.test(heading.tagName))continue;
  const text=hint.textContent.trim();
  if(!text)continue;
  const wrap=document.createElement('span');
  wrap.className='info-hint-wrap';
  const button=document.createElement('button');
  button.type='button';
  button.className='info-hint';
  button.setAttribute('aria-label',text);
  button.setAttribute('aria-expanded','false');
  const glyph=document.createElement('span');
  glyph.className='info-hint-glyph';
  glyph.setAttribute('aria-hidden','true');
  glyph.textContent='i';
  button.appendChild(glyph);
  const popover=document.createElement('span');
  popover.className='hint-popover';
  popover.setAttribute('role','tooltip');
  popover.hidden=true;
  popover.textContent=text;
  wrap.appendChild(button);
  wrap.appendChild(popover);
  const host=hint.parentElement;
  host.insertBefore(wrap,hint);
  hint.hidden=true;
  host.classList.add('info-hint-host');
  button.addEventListener('click',()=>{
   if(open&&open.button===button)close();
   else show(button,popover);
  });
 }
})();
