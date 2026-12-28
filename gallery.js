'use strict';
const $=id=>document.getElementById(id);
const names={
  "clock": "Clock",
  "network": "Network",
  "weather": "Weather",
  "home": "Home Assistant",
  "media": "Now playing",
  "energy": "Energy",
  "server": "Server",
  "usage": "Local tokens",
  "limits": "Plan limits",
  "calendar": "Calendar",
  "daylight": "Daylight",
  "focus": "Focus timer",
  "pico": "Pico health",
  "world": "World clock",
  "hourly": "Hourly weather",
  "countdown": "Event countdown",
  "stopwatch": "Stopwatch",
  "aquarium": "Aquarium",
  "drive": "Vector Drive",
  "orbit": "Orbit UTC",
  "rain": "Rain Matrix",
  "colony": "Colony",
  "year": "Year Grid",
  "reactor": "Reactor",
  "express": "Night Express",
  "thermal": "Thermal Range",
  "office": "Office Hours",
  "tesseract": "Tesseract",
  "air": "Air Desk",
  "maze": "Maze Runner",
  "binary": "Binary Clock",
  "scope": "Signal Lab",
  "pulse": "Pico Pulse",
  "jump": "Star Jump",
  "traffic": "MQTT Traffic",
  "sand": "Hourglass",
  "note": "Desk Note",
  "list": "Checklist",
  "tally": "Tally",
  "score": "Scoreboard",
  "rounds": "Intervals",
  "beat": "Metronome",
  "kitchen": "Kitchen Timers",
  "convert": "Unit Converter",
  "meeting": "Meeting Planner",
  "dry": "Dry Window",
  "shift": "Workday",
  "week": "Week Planner",
  "epoch": "Unix Time",
  "link": "Wi-Fi Stability",
  "skyline": "Neon Skyline",
  "dunes": "Saturn Dunes",
  "sparks": "Fireworks",
  "helix": "Double Helix",
  "spiral": "Spiral Galaxy",
  "code": "Code Rain",
  "flock": "Flyway",
  "ribbon": "Silk Waves",
  "tunnel": "Prism Tunnel",
  "orrery": "Orrery",
  "snow": "Snow Cabin",
  "spiro": "Spirograph",
  "lava": "Lava Lamp",
  "sail": "Night Sail"
};
const groups={
  'Clocks':['clock','world','aquarium','express','drive','binary','orbit','jump','sand','epoch'],
  'Weather':['weather','hourly','daylight','rain','thermal','air','dry'],
  'Tools':['calendar','focus','countdown','stopwatch','year','reactor','office','note','list','tally','score','rounds','beat','kitchen','convert','meeting','shift','week'],
  'Feeds':['home','media','energy','server','usage','limits'],
  'System':['network','link','pico','pulse','traffic'],
  'Pixel art':['skyline','dunes','sparks','helix','spiral','code','flock','ribbon','tunnel','orrery','snow','spiro','lava','sail','colony','maze','scope','tesseract']
};
const panels={overview:'Desktop overview',mobile:'Mobile overview',screens:'Screen rotation',desk:'Desk tools',themes:'Clock themes',visualisers:'Playback visualisers',radio:'Wi-Fi signal',setup:'Wi-Fi setup',sources:'Data sources',alertsPanel:'Alerts',feeds:'Manual feeds',device:'System and updates'};
const highlights=['clock','media','weather','aquarium','world','express','drive','network','helix','usage','limits','home'];
const apps=[...new Set([...highlights,...Object.values(groups).flat()])];
const category=id=>Object.keys(groups).find(k=>groups[k].includes(id));
const keywords={media:'music spotify now playing',home:'smart home mqtt',network:'wifi',link:'wifi',limits:'claude codex fable ai',usage:'claude codex fable ai',weather:'forecast',reactor:'breathing',kitchen:'timer',flock:'birds',colony:'game of life'};
const pad=n=>String(n).padStart(2,'0');
let web=false,group='All',shown=[],selected=0;
const reel=['aquarium','express','drive','sail','snow','helix'];
let current=0,film,frame=0,playing=!matchMedia('(prefers-reduced-motion: reduce)').matches;
const ctx=$('preview').getContext('2d');
ctx.imageSmoothingEnabled=false;
function paint(){
  ctx.clearRect(0,0,256,50);
  if(film?.naturalHeight)ctx.drawImage(film,0,50*frame,256,50,0,0,256,50);
}
function feature(index){
  current=(index+reel.length)%reel.length;
  const id=reel[current];
  $('featured').textContent=names[id];
  $('preview').setAttribute('aria-label',names[id]+' display preview');
  $('dial').style.transform='rotate('+(-130+current*52)+'deg)';
  [...$('dots').children].forEach((b,i)=>b.setAttribute('aria-pressed',i===current));
  frame=0;
  film=new Image();
  film.onload=paint;
  film.src='apps/'+id+'-motion.png';
}
function playback(){
  $('pause').classList.toggle('stopped',!playing);
  $('pause').title=playing?'Pause animation':'Play animation';
  $('pause').setAttribute('aria-label',$('pause').title);
}
for(const [index,id] of reel.entries()){
  const dot=document.createElement('button');
  dot.setAttribute('aria-label',names[id]);
  dot.title=names[id];
  dot.onclick=()=>feature(index);
  $('dots').append(dot);
}
$('prev').onclick=()=>feature(current-1);
$('next').onclick=$('dial').onclick=()=>feature(current+1);
$('pause').onclick=()=>{playing=!playing;playback()};
playback();
feature(0);
setInterval(()=>{
  if(!playing||document.hidden||$('detail').open||!film?.naturalHeight||$('preview').getBoundingClientRect().bottom<0)return;
  frame=(frame+1)%120;
  paint();
},100);
const label=id=>web?panels[id]:names[id];
const path=id=>(web?'console/':'apps/')+id+'.png';
function inspect(index){
  selected=(index+shown.length)%shown.length;
  const id=shown[selected];
  $('type').textContent=web?'Web console':category(id);
  $('title').textContent=label(id);
  $('large').alt=label(id)+' screenshot';
  $('large').src=$('original').href=path(id);
  $('count').textContent=pad(selected+1)+' / '+pad(shown.length);
  $('forward').disabled=$('back').disabled=shown.length===1;
  $('art').classList.toggle('web',web);
  $('art').scrollTop=0;
  if(!$('detail').open)$('detail').showModal();
}
function render(){
  const q=$('query').value.trim().toLowerCase();
  shown=web?Object.keys(panels):apps.filter(id=>(group==='All'||category(id)===group)&&
    (names[id]+' '+category(id)+' '+(keywords[id]||'')).toLowerCase().includes(q));
  $('filters').hidden=$('find').hidden=web;
  $('about').hidden=!web;
  $('appsTab').setAttribute('aria-pressed',!web);
  $('uiTab').setAttribute('aria-pressed',web);
  for(const b of $('filters').children)b.setAttribute('aria-pressed',b.textContent===group);
  $('results').classList.toggle('web',web);
  $('empty').hidden=!!shown.length;
  $('results').replaceChildren();
  shown.forEach((id,i)=>{
    const tile=document.createElement('button');
    tile.className='tile'+(web&&['screens','overview','themes','visualisers'].includes(id)?' wide':'');
    tile.setAttribute('aria-label','View '+label(id));
    const wrap=document.createElement('span'),image=new Image(),info=document.createElement('span'),number=document.createElement('small');
    wrap.className=web?'ui':'screen';
    image.alt=label(id);
    image.loading='lazy';
    image.src=path(id);
    wrap.append(image);
    info.className='info';
    number.textContent=pad((web?Object.keys(panels):apps).indexOf(id)+1);
    info.append(number,label(id));
    tile.append(wrap,info);
    tile.onclick=()=>inspect(i);
    $('results').append(tile);
  });
}
for(const key of ['All',...Object.keys(groups)]){
  const b=document.createElement('button');
  b.textContent=key;
  b.onclick=()=>{group=key;render()};
  $('filters').append(b);
}
$('query').oninput=render;
$('reset').onclick=()=>{$('query').value='';group='All';render()};
$('dismiss').onclick=()=>$('detail').close();
$('detail').onclick=e=>{if(e.target===$('detail'))$('detail').close()};
$('back').onclick=()=>inspect(selected-1);
$('forward').onclick=()=>inspect(selected+1);
$('detail').onkeydown=e=>{
  if(e.key==='ArrowLeft')inspect(selected-1);
  if(e.key==='ArrowRight')inspect(selected+1);
};
function route(){
  web=location.hash==='#console';
  render();
}
$('uiTab').onclick=()=>{history.replaceState(null,'','#console');route()};
$('appsTab').onclick=()=>{history.replaceState(null,'','#apps');route()};
route();
if(web)$('browse').scrollIntoView();
