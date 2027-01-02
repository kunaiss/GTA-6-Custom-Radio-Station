// The page the phone shows (phone_remote.cpp). One string without outside files: the phone may have no internet.
// Each piece must stay under 16 KB (MSVC takes no longer string literal), all of them together under 64 KB.
static const char kPhonePage[] = R"PAGE(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#160c22">
<meta name="mobile-web-app-capable" content="yes">
<title>Custom Radio</title>
<link rel="icon" href="data:,">
<style>
:root{color-scheme:dark;--bg:#160c22;--card:#24163a;--line:#3d2a5c;--text:#fbf5ff;--dim:#b9a6d3;--hot:#ff5fa2;--sun:#ffb05c}
*{box-sizing:border-box;margin:0}
[hidden]{display:none!important}
body{min-height:100dvh;background:radial-gradient(120% 60% at 50% 0,#4a1f58,var(--bg) 70%) no-repeat var(--bg);color:var(--text);
font:16px/1.4 system-ui,sans-serif;display:flex;justify-content:center;-webkit-tap-highlight-color:transparent}
main{width:100%;max-width:440px;display:flex;flex-direction:column;gap:22px;
padding:max(20px,env(safe-area-inset-top)) 20px max(24px,env(safe-area-inset-bottom))}
button,input,select{font:inherit;color:inherit}
button{background:none;border:0;cursor:pointer;touch-action:manipulation}
button:focus-visible,input:focus-visible{outline:3px solid var(--sun);outline-offset:3px}
button:active{transform:scale(.95)}
svg{width:1em;height:1em;fill:currentColor;display:block}
#station{color:var(--sun);font-weight:700;overflow-wrap:anywhere}
#title{font-size:clamp(26px,8vw,36px);line-height:1.15;font-weight:800;overflow-wrap:anywhere;text-wrap:balance;
display:-webkit-box;-webkit-box-orient:vertical;-webkit-line-clamp:4;overflow:hidden}
#artist{color:var(--dim);font-size:18px;margin-top:6px;overflow-wrap:anywhere}
#song{min-height:150px;display:flex;flex-direction:column;justify-content:flex-end}
#msg{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:12px 14px}
input[type=range]{-webkit-appearance:none;appearance:none;width:100%;height:36px;background:none;cursor:pointer;touch-action:pan-y;--v:0%}
input[type=range]::-webkit-slider-runnable-track{height:6px;border-radius:3px;background:linear-gradient(90deg,var(--hot) var(--v),var(--line) var(--v))}
input[type=range]::-moz-range-track{height:6px;border-radius:3px;background:linear-gradient(90deg,var(--hot) var(--v),var(--line) var(--v))}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:22px;height:22px;margin-top:-8px;border-radius:50%;background:var(--text)}
input[type=range]::-moz-range-thumb{width:22px;height:22px;border:0;border-radius:50%;background:var(--text)}
.times{display:flex;justify-content:space-between;color:var(--dim);font-size:14px;font-variant-numeric:tabular-nums}
.keys{display:flex;align-items:center;justify-content:space-between}
.keys button{width:56px;height:56px;border-radius:50%;display:grid;place-items:center;font-size:30px}
.keys .small{font-size:22px;color:var(--dim)}
.keys .small[aria-pressed=true]{color:var(--hot);background:var(--card)}
#pause{width:80px;height:80px;font-size:38px;background:linear-gradient(145deg,var(--sun),var(--hot));color:#2a0a24}
.vol{display:flex;align-items:center;gap:14px;font-size:22px;color:var(--dim)}
#vol-n{font-size:16px;min-width:3ch;text-align:right;font-variant-numeric:tabular-nums}
h2{font-size:15px;font-weight:600;color:var(--dim);margin-bottom:10px}
#sources{display:flex;flex-direction:column;gap:8px}
#sources button{min-height:48px;padding:10px 16px;text-align:start;border-radius:12px;background:var(--card);border:1px solid var(--line);overflow-wrap:anywhere}
#sources button[aria-pressed=true]{border-color:var(--hot);box-shadow:inset 4px 0 var(--hot);font-weight:700}
:disabled{opacity:.4;cursor:default}
#login{display:flex;flex-direction:column;gap:16px;margin-top:12vh}
#login h1{font-size:32px;line-height:1.15}
#login p{color:var(--dim)}
#pin{height:60px;border-radius:12px;border:1px solid var(--line);background:var(--card);text-align:center;font-size:28px;letter-spacing:.25em}
.go{height:56px;border-radius:12px;padding:0 20px;font-weight:700;background:linear-gradient(145deg,var(--sun),var(--hot));color:#2a0a24}
#login #wrong{color:var(--sun);min-height:1.4em}
.view{display:flex;flex-direction:column;gap:22px;padding-bottom:84px}
#songs,#links{gap:14px}
nav{position:fixed;inset:auto 0 0;display:flex;justify-content:center;background:var(--bg);border-top:1px solid var(--line);
padding-bottom:env(safe-area-inset-bottom)}
nav button{flex:1;max-width:146px;min-height:60px;color:var(--dim);font-size:14px;display:grid;place-items:center;align-content:center;gap:2px}
nav svg{font-size:24px}
nav button[aria-current]{color:var(--hot);font-weight:700}
nav button:focus-visible{outline-offset:-4px}
.field{width:100%;height:52px;border-radius:12px;border:1px solid var(--line);background:var(--card);padding:0 14px}
.dim{color:var(--dim);font-size:14px}
.row{display:flex;align-items:stretch;border-bottom:1px solid var(--line)}
.row>:first-child{flex:1;min-width:0;padding:10px 4px;text-align:start}
.row b,.row span{display:block;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.row b{font-weight:600}
.row span{color:var(--dim);font-size:14px}
.row.on b{color:var(--hot)}
#linklist .row b,#linklist .row span{white-space:normal;overflow-wrap:anywhere}
.row button.side{flex:none;min-width:52px;padding:0 8px;color:var(--dim);display:grid;place-items:center;font-size:24px}
.row button.side.word{font-size:14px;color:var(--text)}
.row button.side.sure{color:var(--sun);font-weight:700}
#more{min-height:52px;color:var(--sun);font-weight:700}
#toast{position:fixed;left:50%;bottom:calc(76px + env(safe-area-inset-bottom));transform:translateX(-50%);width:max-content;max-width:min(400px,90vw);
background:var(--text);color:#2a0a24;border-radius:12px;padding:10px 16px;overflow-wrap:anywhere;pointer-events:none}
</style>
)PAGE" R"PAGE(</head>
<body>
<main>
<form id="login" hidden>
<h1>Custom Radio</h1>
<p>Type the PIN from the game: Pause, Custom Radio Settings, Controls, Phone remote.</p>
<input id="pin" inputmode="numeric" autocomplete="off" maxlength="12" aria-label="PIN">
<button class="go">Connect</button>
<p id="wrong" role="alert"></p>
</form>
<div id="radio" hidden style="display:contents">
<p id="msg" role="status" hidden></p>
<div id="player" class="view">
<section id="song"><p id="station" dir="auto"></p><h1 id="title" dir="auto"></h1><p id="artist" dir="auto"></p></section>
<div id="seekbox"><input id="seek" type="range" min="0" max="1" step="1" value="0" aria-label="Place in the song">
<div class="times"><span id="pos"></span><span id="len"></span></div></div>
<div class="keys">
<button id="shuffle" class="small" aria-label="Shuffle" aria-pressed="false"><svg viewBox="0 0 24 24"><path d="M17 3l4 4-4 4V8h-2.2l-2.6 3.3-1.3-1.6L13.900 6H17zM3 6h4.500l8.300 10H17v-3l4 4-4 4v-3h-2.200L6.500 8H3zm5.900 6.700l1.300 1.600L7.500 18H3v-2h3.500z"/></svg></button>
<button id="prev" aria-label="Previous song"><svg viewBox="0 0 24 24"><path d="M6 5h2.500v14H6zM20 5v14l-10.500-7z"/></svg></button>
<button id="pause" aria-label="Pause"><svg viewBox="0 0 24 24"><path id="pp" d=""/></svg></button>
<button id="next" aria-label="Next song"><svg viewBox="0 0 24 24"><path d="M15.500 5H18v14h-2.500zM4 5l10.500 7L4 19z"/></svg></button>
<button id="repeat" class="small" aria-label="Repeat this song" aria-pressed="false"><svg viewBox="0 0 24 24"><path d="M7 7h9v3l4-4-4-4v3H5v6h2zm10 10H8v-3l-4 4 4 4v-3h11v-6h-2z"/></svg></button>
</div>
<div class="vol"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 9v6h4l5 5V4L8 9zm12-1.500v9a5 5 0 0 0 0-9z"/></svg>
<input id="vol" type="range" min="0" max="100" value="0" aria-label="Volume"><span id="vol-n"></span></div>
<section id="nextbox" hidden><h2>Playing next</h2><div id="queued"></div></section>
<section id="srcbox"><h2>Music sources</h2><div id="sources"></div></section>
</div>
<div id="songs" class="view" hidden>
<select id="from" class="field free" aria-label="Music source"></select>
<input id="find" class="field free" type="search" autocomplete="off" placeholder="Search songs or artists" aria-label="Search songs or artists">
<p id="count" class="dim" role="status"></p>
<div id="list"></div>
<button id="more" class="free" hidden>Show more</button>
</div>
<div id="links" class="view" hidden>
<form id="add" class="view" style="padding:0;gap:12px"><h2 style="margin:0">Add a YouTube, SoundCloud, Bilibili or NetEase link</h2>
<input id="url" class="field" inputmode="url" autocomplete="off" autocapitalize="off" spellcheck="false" maxlength="2048" placeholder="Paste the link here" aria-label="Link">
<button class="go">Add to the radio</button></form>
<h2 style="margin:12px 0 0">Your links</h2>
<p id="nolinks" class="dim">No links yet.</p>
<div id="linklist"></div>
</div>
<p id="toast" role="status" hidden></p>
<nav aria-label="Pages">
<button class="free" data-view="player" aria-current="page"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M8 5v14l11-7z"/></svg>Player</button>
<button class="free" data-view="songs"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M3 6h12v2H3zm0 5h12v2H3zm0 5h8v2H3zM17 6h5v2h-3v9a3 3 0 1 1-2-2.800z"/></svg>Songs</button>
<button class="free" data-view="links"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M11 5h2v6h6v2h-6v6h-2v-6H5v-2h6z"/></svg>Links</button>
</nav>
</div>
</main>
)PAGE" R"PAGE(<script>
'use strict';
const $=id=>document.getElementById(id);
const store={get(k){try{return localStorage.getItem(k)||''}catch{return ''}},set(k,v){try{localStorage.setItem(k,v)}catch{}}};
let token=store.get('radio-token'),state=null,at=0,timer=0,busy=false,listed='';
const held={seek:0,vol:0};
let view='player',songs=null,loading='',picked=null,shown=0,found=[],marked='',said=-1,toastTimer=0,queueShown='',linksShown='';
async function call(path,body,ms){
  const stop=new AbortController(),t=setTimeout(()=>stop.abort(),ms||4000);
  try{return await fetch(path,{method:body?'POST':'GET',headers:{'X-Radio-Token':token},body:body&&JSON.stringify(body),signal:stop.signal,cache:'no-store'})}
  finally{clearTimeout(t)}
}
async function login(pin){
  const r=await call('/api/login',{pin});
  if(r.status===200){token=(await r.json()).token;store.set('radio-token',token);store.set('radio-pin',pin);return ''}
  if(r.status===429)return 'Too many wrong PINs. Try again in '+(await r.json()).wait+' seconds.';
  if(r.status===401)store.set('radio-pin','');
  return 'That PIN is not right.';
}
function show(id){$('login').hidden=id!=='login';$('radio').hidden=id!=='radio'}
function ask(why){clearTimeout(timer);show('login');$('wrong').textContent=why||'';$('pin').focus()}
async function poll(){
  clearTimeout(timer);
  if(busy)return;
  busy=true;
  let wait=1000;
  try{
    let r=await call('/api/state');
    if(r.status===401){  // the game was restarted: connect again with the PIN from before
      const pin=store.get('radio-pin'),why=pin?await login(pin):' ';
      if(why){ask(why.trim());return}
      r=await call('/api/state');
    }
    if(!r.ok)throw 0;
    state=await r.json();at=performance.now();draw();
  }catch{
    wait=3000;show('radio');off("Can't reach the game. Is it running, and is this phone on the same network?");
  }finally{busy=false}
  if(!document.hidden&&$('login').hidden)timer=setTimeout(poll,wait);
}
async function send(what,value,more){
  if(!state)return false;
  let status=0;
  try{status=(await call('/api/do',{do:what,value:value||0,station:state.station,...more})).status}catch{}
  if(status===401){poll();return false}
  if(status===409)toast('The game is paused. Try again when it runs.');
  if(status===404){toast('That song is not in the list any more.');songs=null}
  clearTimeout(timer);timer=setTimeout(poll,200);
  return status===200;
}
function toast(text){
  $('toast').textContent=text;$('toast').hidden=!text;
  clearTimeout(toastTimer);toastTimer=setTimeout(()=>{$('toast').hidden=true},4000);
}
function off(why){
  $('msg').hidden=!why;$('msg').textContent=why;
  for(const e of document.querySelectorAll('#radio button:not(.free),#radio input:not(.free)'))e.disabled=!!why;
}
const clock=ms=>{const s=Math.max(0,Math.floor(ms/1000)),h=Math.floor(s/3600);
  return (h?h+':'+String(Math.floor(s/60)%60).padStart(2,'0'):Math.floor(s/60))+':'+String(s%60).padStart(2,'0')};
const fill=e=>e.style.setProperty('--v',100*e.value/(e.max||1)+'%');
function place(){
  if(!state||!state.len||held.seek>performance.now())return;
  const run=state.running&&state.here&&!state.paused?Math.min(performance.now()-at,5000):0;
  const p=Math.min(state.len,state.pos+run);
  $('seek').value=p/1000;fill($('seek'));$('pos').textContent=clock(p);
}
function draw(){
  const s=state;
  show('radio');
  off(!s.running?'The game is paused or loading. The radio waits with it.':'');
  const on=s.here&&s.running;
  if(s.running&&!s.here){$('msg').hidden=false;$('msg').textContent='Tune to '+(s.name||'Custom')+' in the game to steer its songs.'}
  $('station').textContent=s.name;
  $('title').textContent=s.title||(s.here?'Loading the song':'Not tuned in');
  $('artist').textContent=s.artist;
  for(const id of ['prev','next','pause','repeat'])$(id).disabled=!on;
  $('seek').disabled=!on||s.paused;
  $('pp').setAttribute('d',s.paused?'M8 5v14l11-7z':'M6 5h4v14H6zm8 0h4v14h-4z');
  $('pause').setAttribute('aria-label',s.paused?'Play':'Pause');
  $('shuffle').setAttribute('aria-pressed',s.shuffle);
  $('repeat').setAttribute('aria-pressed',s.repeat);
  $('seekbox').hidden=!s.len;
  $('seek').max=Math.max(1,Math.floor(s.len/1000));$('len').textContent=clock(s.len);place();
  if(held.vol<performance.now()){$('vol').value=s.volume;$('vol-n').textContent=s.volume;fill($('vol'))}
  $('srcbox').hidden=s.sources.length<2;
  const key=JSON.stringify([s.station,s.sources.map(x=>[x[0],x[1]])]);
  if(key!==listed){
    listed=key;
    $('sources').replaceChildren(...s.sources.map(([i,name])=>{
      const b=document.createElement('button');
      b.textContent=name;b.dir='auto';b.dataset.i=i;b.onclick=()=>send('source',i);return b}));
  }
  for(const b of $('sources').children){b.setAttribute('aria-pressed',+b.dataset.i===s.source);b.disabled=!on}
  if(said<0)said=s.said;else if(s.said!==said){said=s.said;if(s.say)toast(s.say)}
  drawQueued();drawFrom();drawLinks();drawSongs();
}
const make=(tag,text,cls)=>{const e=document.createElement(tag);if(text)e.textContent=text;if(cls)e.className=cls;return e};
const heard=()=>state&&state.running&&state.here;
// A row: a wide part with a title and a line under it, and small buttons next to it.
function row(tag,title,under){
  const r=make('div','','row'),m=make(tag),b=make('b',title),u=make('span',under);
  b.dir=u.dir='auto';m.append(b,u);r.append(m);return r;
}
function drawQueued(){
  $('nextbox').hidden=!state.queued.length;
  const key=JSON.stringify(state.queued);
  if(key!==queueShown){
    queueShown=key;
    $('queued').replaceChildren(...state.queued.map(([id,title])=>{
      const r=row('div',title,''),x=make('button','Remove','side word');
      x.setAttribute('aria-label','Remove '+title);x.onclick=()=>send('unqueue',id);r.append(x);return r}));
  }
}
// ---- songs ----
const plain=s=>s.toLowerCase().normalize('NFD').replace(/[\p{M}\u0640]/gu,'').replace(/\u0629/g,'\u0647').replace(/\u0649/g,'\u064a');
const from=()=>state.sources.find(s=>s[0]===(picked===null?state.source:picked));
function drawFrom(){
  if(picked!==null&&!from())picked=null;
  const key=JSON.stringify(state.sources.map(s=>[s[0],s[1],s[3]])),e=$('from');
  if(e.dataset.key!==key&&document.activeElement!==e){
    e.dataset.key=key;
    e.replaceChildren(...state.sources.map(([i,name,,n])=>{const o=make('option',name+(n?' ('+n+')':''));o.value=i;return o}));
  }
  const now=from();
  if(now&&document.activeElement!==e)e.value=now[0];
}
async function drawSongs(){
  if(view!=='songs'||!state)return;
  const s=from(),key=s?state.station+':'+s[0]+':'+s[2]:'';
  if(!s||!s[2]||!s[3]){
    songs=null;$('list').replaceChildren();$('more').hidden=true;
    $('count').textContent=s&&s[2]?'No songs here.':'No song list here. Radio streams and music apps have none, and a new link is still being read.';
    return;
  }
  if(!songs||songs.key!==key){
    if(loading===key)return;
    loading=key;
    if(!songs||songs.key.split(':')[1]!==String(s[0])){$('list').replaceChildren();$('more').hidden=true;$('count').textContent='Loading the songs'}
    let got=null;
    try{const r=await call('/api/songs/'+s[0],null,15000);if(r.ok)got=await r.json()}catch{}
    if(loading!==key)return;
    loading='';
    if(!got){if(!songs)$('count').textContent='The songs did not load. Trying again.';return}   // the next poll asks again
    songs={key,source:s[0],total:got.total,all:got.songs.map(x=>({key:x[0],title:x[1],artist:x[2],len:x[3],text:plain(x[1]+' '+x[2])}))};
    search();
  }
  mark();
}
function search(){
  if(!songs)return;
  const words=plain($('find').value).split(/\s+/).filter(Boolean);
  found=songs.all.filter(s=>words.every(w=>s.text.includes(w)));
  shown=0;$('list').replaceChildren();more();
  $('count').textContent=words.length?(found.length?found.length+' found':'Nothing found. Try fewer letters.'):
    songs.total>songs.all.length?'The first '+songs.all.length+' of '+songs.total+' songs':'';
  mark();
}
function more(){
  const part=found.slice(shown,shown+100);
  $('list').append(...part.map(s=>{
    const r=row('button',s.title||s.key,[s.artist,s.len?clock(s.len*1000):''].filter(Boolean).join(' \u00b7 ')),n=make('button','','side');
    r.dataset.key=s.key;r.firstChild.dataset.play='';
    n.dataset.next='';n.setAttribute('aria-label','Play next: '+s.title);
    n.innerHTML='<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M3 6h12v2H3zm0 5h9v2H3zm0 5h9v2H3zm14-5h2v3h3v2h-3v3h-2v-3h-3v-2h3z"/></svg>';
    r.append(n);return r}));
  shown+=part.length;$('more').hidden=shown>=found.length;
  mark();
}
// Which row plays, and what can be pressed now.
function mark(){
  if(!songs)return;
  const here=heard(),same=songs.source===state.source;
  for(const r of $('list').children){
    const on=same&&r.dataset.key===state.song;
    r.classList.toggle('on',on);
    if(on)r.setAttribute('aria-current','true');else r.removeAttribute('aria-current');
    r.firstChild.disabled=!here;r.lastChild.disabled=!here;r.lastChild.hidden=!same;
  }
}
$('list').onclick=async e=>{
  const b=e.target.closest('button'),r=e.target.closest('.row');
  if(!b||!r||!songs)return;
  const s=songs.all.find(x=>x.key===r.dataset.key),play='play' in b.dataset;
  if(s&&await send(play?'play':'queue',songs.source,{song:s.key}))toast((play?'Starting: ':'Plays next: ')+s.title);
};
$('find').oninput=search;
$('more').onclick=more;
new IntersectionObserver(e=>{if(e.some(x=>x.isIntersecting)&&!$('more').hidden)more()},{rootMargin:'600px'}).observe($('more'));
$('from').onchange=e=>{picked=+e.target.value===state.source?null:+e.target.value;e.target.blur();drawSongs()};
// ---- links ----
function drawLinks(){
  $('nolinks').hidden=!!state.links.length;
  const key=JSON.stringify(state.links);
  if(key===linksShown)return;
  linksShown=key;
  const says={Checking:'Reading its songs',Failed:'Did not work: private, removed, or not a playlist or song','No free slot':'No room: remove a source and restart the game'};
  $('linklist').replaceChildren(...state.links.map(([url,name,status])=>{
    const r=row('div',name,says[status]||status),x=make('button','Remove','side word');
    if(status==='Failed'){const t=make('button','Try again','side word');t.onclick=()=>send('link_retry',0,{link:url});r.append(t)}
    x.setAttribute('aria-label','Remove '+name);
    x.onclick=()=>{   // asks first: a second press removes it
      if(x.classList.contains('sure')){send('link_remove',0,{link:url});return}
      x.classList.add('sure');x.textContent='Sure?';
      setTimeout(()=>{x.classList.remove('sure');x.textContent='Remove'},4000);
    };
    r.append(x);return r}));
}
$('add').onsubmit=async e=>{
  e.preventDefault();
  const link=$('url').value.trim();
  if(link&&await send('link_add',0,{link}))$('url').value='';
};
for(const b of document.querySelectorAll('nav button'))b.onclick=()=>{
  view=b.dataset.view;
  for(const o of document.querySelectorAll('nav button')){
    $(o.dataset.view).hidden=o!==b;
    if(o===b)o.setAttribute('aria-current','page');else o.removeAttribute('aria-current');
  }
  scrollTo(0,0);drawSongs();
};
$('login').onsubmit=async e=>{
  e.preventDefault();
  const pin=$('pin').value.trim();
  if(!pin)return;
  let why;
  try{why=await login(pin)}catch{why="Can't reach the game."}
  $('wrong').textContent=why;
  if(!why){$('pin').value='';show('radio');poll()}
};
$('prev').onclick=()=>send('prev');
$('next').onclick=()=>send('next');
$('pause').onclick=()=>send('pause',state.paused?0:1);
$('shuffle').onclick=()=>send('shuffle',state.shuffle?0:1);
$('repeat').onclick=()=>send('repeat',state.repeat?0:1);
$('seek').oninput=e=>{held.seek=performance.now()+3000;fill(e.target);$('pos').textContent=clock(e.target.value*1000)};
$('seek').onchange=e=>{held.seek=performance.now()+700;send('seek',+e.target.value)};
let volTimer=0;
$('vol').oninput=e=>{
  held.vol=performance.now()+1500;fill(e.target);$('vol-n').textContent=e.target.value;
  if(!volTimer)volTimer=setTimeout(()=>{volTimer=0;send('volume',+$('vol').value)},120);
};
document.addEventListener('visibilitychange',()=>{if(!document.hidden&&$('login').hidden)poll()});
setInterval(place,250);
poll();
</script>
</body>
</html>
)PAGE";
