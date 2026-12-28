'use strict';
(()=>{
 const key='NMN.PlantGenerator.theme',root=document.documentElement;
 const valid=t=>t==='dark'||t==='light';
 let saved,channel;
 try{saved=localStorage.getItem(key)}catch{}
 const linked=new URLSearchParams(location.search).get('theme');
 function apply(theme,remember){
  if(!valid(theme))return;
  root.dataset.theme=theme;
  document.getElementById('themeSwitch')?.setAttribute('aria-checked',String(theme==='dark'));
  const maker=document.getElementById('makerLink');
  if(maker)maker.href='grass-mod-maker.html?theme='+theme;
  if(remember)try{localStorage.setItem(key,theme)}catch{}
 }
 apply(valid(linked)?linked:valid(saved)?saved:'dark',valid(linked));
 if(valid(linked))try{const url=new URL(location.href);url.searchParams.delete('theme');history.replaceState(null,'',url.href)}catch{}
 try{
  channel=new BroadcastChannel(key);
  channel.onmessage=e=>apply(e.data,true);
 }catch{}
 window.addEventListener('storage',e=>{if(e.key===key)apply(e.newValue,false)});
 document.addEventListener('DOMContentLoaded',()=>{
  const button=document.getElementById('themeSwitch');
  apply(root.dataset.theme,false);
  button.onclick=()=>{
   const next=root.dataset.theme==='dark'?'light':'dark';
   apply(next,true);channel?.postMessage(next);
  };
 });
})();
