"use strict";
function libraryToggle(page,area){
 const button=document.getElementById('libraryToggle'),key='nmnPlantGenerator.library.'+page;
 let open=true;try{open=localStorage.getItem(key)!=='hidden'}catch{}
 const apply=()=>{
  area.classList.toggle('libraryHidden',!open);
  button.textContent=open?'Hide library':'Show library';button.setAttribute('aria-expanded',String(open));
 };
 button.onclick=()=>{open=!open;try{localStorage.setItem(key,open?'shown':'hidden')}catch{}apply()};
 apply();
}
