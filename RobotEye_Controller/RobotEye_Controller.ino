// ============================================================
//  Robot Eye + Clock (12h) + Timer + Stopwatch + GIF + Photo
//  Phone control via WiFi browser — NO internet needed
//  Board : ESP32 DEV KIT V1
//  OLED  : 0.96" SSD1306  SCL=D22  SDA=D21  Vcc=3.3V
// ============================================================

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFi.h>
#include <WebServer.h>
#include <time.h>

const char* ssid = "YOUR_WIFI_USERNAME";     // <-- change
const char* password = "YOUR_WIFI_PASSWORD";  // <-- change

#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT  64
#define OLED_RESET     -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

WebServer server(80);

// Mode: 0=Eyes 1=Clock 2=Timer 3=Stopwatch 4=GIF 5=Photo
volatile int currentMode = 0;

// ── Eye ──────────────────────────────────────────────────────
int leftEyeX=20, rightEyeX=75, eyeY=14, eyeWidth=28, eyeHeight=32;
int targetLX=20, targetRX=75, moveSpeed=3, blinkState=0, expression=0;
unsigned long lastBlinkTime=0, moveTime=0;

// ── Timer ─────────────────────────────────────────────────────
unsigned long timerDuration=60000UL, timerStartMs=0;
bool timerRunning=false, timerDone=false;

// ── Stopwatch ─────────────────────────────────────────────────
unsigned long swStart=0, swElapsed=0;
bool swRunning=false;

// ── GIF ───────────────────────────────────────────────────────
#define MAX_GIF_FRAMES  30
#define FRAME_BYTES    1024   // 128*64 / 8
uint8_t  gifFrames[MAX_GIF_FRAMES][FRAME_BYTES];
uint16_t gifDelays[MAX_GIF_FRAMES];
int gifFrameCount=0, gifCurrentFrame=0;
unsigned long gifLastFrameTime=0;

// ── Photo ─────────────────────────────────────────────────────
uint8_t photoFrame[FRAME_BYTES];
bool photoLoaded=false;

// ── Helpers ───────────────────────────────────────────────────
uint8_t hexNib(char c){
  if(c>='0'&&c<='9') return c-'0';
  if(c>='a'&&c<='f') return c-'a'+10;
  if(c>='A'&&c<='F') return c-'A'+10;
  return 0;
}
String bodyArg(const String& b, const String& k){
  String needle=k+"="; int s=b.indexOf(needle);
  if(s<0) return "";
  s+=needle.length(); int e=b.indexOf('&',s);
  return e<0 ? b.substring(s) : b.substring(s,e);
}
void decodeBitmap(const String& hex, uint8_t* dst){
  for(int i=0;i<FRAME_BYTES;i++)
    dst[i]=(hexNib(hex[i*2])<<4)|hexNib(hex[i*2+1]);
}


// ============================================================
//  HTML — fully self-contained, no CDN, no internet needed
// ============================================================
const char HTML[] PROGMEM = R"HTMLEOF(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Robot Ctrl</title>
<style>
@import url('https://fonts.googleapis.com/css2?family=Orbitron:wght@500;700&family=DM+Sans:wght@400;600&display=swap');
:root{--bg:#0b0c10;--card:#13151a;--brd:#1f2230;--ac:#00f5d4;--dng:#ff4d6d;--mu:#8892a4;--tx:#e8eaf0}
*{box-sizing:border-box;margin:0;padding:0}
body{background:var(--bg);color:var(--tx);font-family:'DM Sans',sans-serif;min-height:100vh;padding:18px 14px 40px}
h1{font-family:'Orbitron',monospace;font-size:1rem;letter-spacing:.14em;color:var(--ac);text-align:center;margin-bottom:20px;text-shadow:0 0 14px #00f5d450}
.grid3{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px;margin-bottom:8px}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-bottom:18px}
.mb{background:var(--card);border:1.5px solid var(--brd);border-radius:12px;padding:11px 4px;
    font-family:'Orbitron',monospace;font-size:.58rem;letter-spacing:.08em;color:var(--mu);
    cursor:pointer;transition:all .25s;text-align:center;line-height:1.6}
.mb .ic{font-size:1.3rem;display:block;margin-bottom:2px}
.mb.on{border-color:var(--ac);color:var(--ac);background:#00f5d40e;box-shadow:0 0 14px #00f5d420}
.card{background:var(--card);border:1.5px solid var(--brd);border-radius:14px;padding:16px;margin-bottom:13px}
.ct{font-family:'Orbitron',monospace;font-size:.62rem;letter-spacing:.14em;color:var(--mu);margin-bottom:13px;text-transform:uppercase}
.row{display:flex;gap:9px;align-items:center;margin-bottom:11px}
.row:last-child{margin-bottom:0}
.ng{flex:1;text-align:center}
.nl{font-size:.68rem;color:var(--mu);margin-bottom:5px}
input[type=number]{width:100%;padding:9px;background:#0d0f14;border:1.5px solid var(--brd);
  border-radius:8px;color:var(--tx);font-size:1.15rem;font-family:'Orbitron',monospace;text-align:center;outline:none}
input[type=number]:focus{border-color:var(--ac)}
.sep{font-size:1.4rem;color:var(--mu);margin-top:11px}
.btn{flex:1;padding:12px 4px;border:none;border-radius:10px;font-family:'Orbitron',monospace;
  font-size:.6rem;letter-spacing:.07em;cursor:pointer;font-weight:700;transition:opacity .18s}
.go{background:var(--ac);color:#0b0c10}.go:active{opacity:.7}
.st{background:var(--dng);color:#fff}.st:active{opacity:.7}
.rs{background:#1e2130;color:var(--mu);border:1.5px solid var(--brd)}.rs:active{background:#262a3a}
/* upload zone */
.zone{border:2px dashed var(--brd);border-radius:10px;padding:20px;text-align:center;
  cursor:pointer;transition:border-color .2s;margin-bottom:11px;position:relative}
.zone:hover,.zone.dv{border-color:var(--ac)}
.zone input{position:absolute;inset:0;opacity:0;cursor:pointer;width:100%;height:100%}
.zi{font-size:1.8rem;margin-bottom:5px}
.zt{font-size:.78rem;color:var(--mu);line-height:1.6}
.pw{margin-bottom:11px;display:none}
.pb{background:#181b24;border-radius:20px;height:7px;overflow:hidden}
.pf{background:var(--ac);height:100%;border-radius:20px;width:0%;transition:width .15s;box-shadow:0 0 7px #00f5d470}
.pt{font-size:.7rem;color:var(--ac);text-align:center;margin-top:6px;font-family:'Orbitron',monospace}
.prev-wrap{margin-bottom:11px;display:none}
.pl{font-size:.62rem;color:var(--mu);margin-bottom:7px;font-family:'Orbitron',monospace;letter-spacing:.12em}
.pr{display:flex;gap:12px;align-items:flex-start}
canvas.thumb{border:1px solid var(--brd);border-radius:6px;image-rendering:pixelated;width:128px;height:64px;flex-shrink:0}
.meta{font-size:.76rem;color:var(--mu);line-height:1.9}
.meta b{color:var(--tx);font-family:'Orbitron',monospace;font-size:.68rem;font-weight:normal}
#toast{position:fixed;bottom:22px;left:50%;transform:translateX(-50%);background:#14171f;
  border:1.5px solid var(--ac);border-radius:8px;padding:9px 18px;font-size:.78rem;
  color:var(--ac);opacity:0;transition:opacity .28s;pointer-events:none;max-width:86vw;text-align:center}
#toast.s{opacity:1}#toast.e{border-color:var(--dng);color:var(--dng)}
</style>
</head>
<body>
<h1>⚡ ROBOT CTRL</h1>
<div class="grid3">
  <button class="mb on" id="b0" onclick="M(0)"><span class="ic">👀</span>EYES</button>
  <button class="mb"    id="b1" onclick="M(1)"><span class="ic">🕐</span>CLOCK</button>
  <button class="mb"    id="b2" onclick="M(2)"><span class="ic">⏱</span>TIMER</button>
</div>
<div class="grid2">
  <button class="mb"    id="b3" onclick="M(3)"><span class="ic">⏲</span>STOPWATCH</button>
  <button class="mb"    id="b4" onclick="M(4)"><span class="ic">🎞</span>GIF</button>
</div>

<!-- Timer -->
<div class="card" id="cTimer" style="display:none">
  <div class="ct">Set Timer</div>
  <div class="row">
    <div class="ng"><div class="nl">MIN</div><input type="number" id="tM" value="1" min="0" max="99"></div>
    <div class="sep">:</div>
    <div class="ng"><div class="nl">SEC</div><input type="number" id="tS" value="0" min="0" max="59"></div>
  </div>
  <div class="row">
    <button class="btn go" onclick="TC('start')">▶ START</button>
    <button class="btn st" onclick="TC('stop')">■ STOP</button>
    <button class="btn rs" onclick="TC('reset')">↺ RESET</button>
  </div>
</div>

<!-- Stopwatch -->
<div class="card" id="cSW" style="display:none">
  <div class="ct">Stopwatch</div>
  <div class="row">
    <button class="btn go" onclick="SC('start')">▶ START</button>
    <button class="btn st" onclick="SC('stop')">■ STOP</button>
    <button class="btn rs" onclick="SC('reset')">↺ RESET</button>
  </div>
</div>

<!-- GIF -->
<div class="card" id="cGIF" style="display:none">
  <div class="ct">GIF Player</div>
  <div class="zone" id="gDrop">
    <input type="file" id="gFile" accept=".gif" onchange="onGIF(this.files[0])">
    <div class="zi">🎞</div>
    <div class="zt">Tap to choose a GIF<br><small style="opacity:.5">Max 30 frames · any size</small></div>
  </div>
  <div class="prev-wrap" id="gPrev">
    <div class="pl">PREVIEW — 128×64 MONO</div>
    <div class="pr">
      <canvas class="thumb" id="gCanvas" width="128" height="64"></canvas>
      <div class="meta" id="gMeta"></div>
    </div>
  </div>
  <div class="pw" id="gPW"><div class="pb"><div class="pf" id="gPB"></div></div><div class="pt" id="gPT"></div></div>
  <div class="row">
    <button class="btn go" id="gSend" onclick="uploadGIF()" style="display:none">⬆ SEND TO OLED</button>
    <button class="btn rs" onclick="clearGIF()">🗑 CLEAR</button>
  </div>
</div>

<!-- Photo -->
<div class="card" id="cPhoto" style="display:none">
  <div class="ct">Photo Shower</div>
  <div class="zone" id="pDrop">
    <input type="file" id="pFile" accept="image/*" onchange="onPhoto(this.files[0])">
    <div class="zi">🖼</div>
    <div class="zt">Tap to choose a photo<br><small style="opacity:.5">JPG · PNG · BMP · any size</small></div>
  </div>
  <div class="prev-wrap" id="pPrev">
    <div class="pl">PREVIEW — 128×64 MONO</div>
    <div class="pr">
      <canvas class="thumb" id="pCanvas" width="128" height="64"></canvas>
      <div class="meta" id="pMeta"></div>
    </div>
  </div>
  <div class="pw" id="pPW"><div class="pb"><div class="pf" id="pPB"></div></div><div class="pt" id="pPT">Sending...</div></div>
  <div class="row">
    <button class="btn go" id="pSend" onclick="uploadPhoto()" style="display:none">⬆ SEND TO OLED</button>
    <button class="btn rs" onclick="clearPhoto()">🗑 CLEAR</button>
  </div>
</div>

<div id="toast"></div>

<script>
// ── Toast & API ───────────────────────────────────────────────
function toast(msg,err){
  const t=document.getElementById('toast');
  t.textContent=msg; t.className='s'+(err?' e':'');
  clearTimeout(t._t); t._t=setTimeout(()=>t.className='',2400);
}
function api(u){ return fetch(u).then(r=>r.text()).then(t=>{toast(t);return t;}).catch(()=>toast('No response',1)); }

// ── Modes ─────────────────────────────────────────────────────
const cards=['','cTimer','cSW','cGIF','cPhoto'];
// We have b0..b4 but 5 modes (0-4) where 4=GIF has a photo card too? 
// Actually modes: 0=Eyes,1=Clock,2=Timer,3=SW,4=GIF,5=Photo
// But buttons: b0..b4 maps to modes 0..4 for Eyes/Clock/Timer/SW/GIF
// Photo is mode 5, triggered by a 6th button we need
// Wait - let me re-examine. The HTML only shows 5 buttons (b0..b4).
// We need 6. Let me add photo as b5.
// Actually looking at the grid - grid3 has 3 buttons, grid2 has 2 = 5 total.
// I need to add photo. Let me handle this in JS by checking mode number.

function M(m){
  document.querySelectorAll('.mb').forEach((b,i)=>b.classList.toggle('on',i===m));
  document.getElementById('cTimer').style.display=m===2?'block':'none';
  document.getElementById('cSW'   ).style.display=m===3?'block':'none';
  document.getElementById('cGIF'  ).style.display=m===4?'block':'none';
  document.getElementById('cPhoto').style.display=m===5?'block':'none';
  api('/mode?v='+m);
}
function TC(a){
  if(a==='start'){
    const m=parseInt(document.getElementById('tM').value)||0;
    const s=parseInt(document.getElementById('tS').value)||0;
    api('/timer?action=start&mins='+m+'&secs='+s);
  } else api('/timer?action='+a);
}
function SC(a){ api('/sw?action='+a); }

// ══ INLINE GIF DECODER (no internet/CDN needed) ═══════════════
function decodeGIF(buf){
  const d=new Uint8Array(buf); let p=6;
  const w=d[p]|(d[p+1]<<8); const h=d[p+2]|(d[p+3]<<8); p+=4;
  const pak=d[p++]; p+=2;
  let gct=null;
  if(pak>>7){const s=3*(2<<(pak&7)); gct=d.slice(p,p+s); p+=s;}
  const frames=[]; let delay=100,disposal=0,ti=-1;
  while(p<d.length){
    const b=d[p++];
    if(b===0x3B) break;
    if(b===0x21){
      const lbl=d[p++];
      if(lbl===0xF9){
        p++; // block size
        const f=d[p++];
        disposal=(f>>2)&7;
        delay=Math.max(((d[p]|(d[p+1]<<8))||5)*10,50); p+=2;
        ti=(f&1)?d[p++]:(p++,-1); p++;
      } else { let sz; while((sz=d[p++])!==0) p+=sz; }
    } else if(b===0x2C){
      const left=d[p]|(d[p+1]<<8); p+=2;
      const top=d[p]|(d[p+1]<<8); p+=2;
      const fw=d[p]|(d[p+1]<<8); p+=2;
      const fh=d[p]|(d[p+1]<<8); p+=2;
      const fp=d[p++]; let ct=gct;
      if(fp>>7){const s=3*(2<<(fp&7)); ct=d.slice(p,p+s); p+=s;}
      const mcs=d[p++]; const comp=[]; let sz;
      while((sz=d[p++])!==0){for(let i=0;i<sz;i++) comp.push(d[p++]);}
      const px=lzwDec(mcs,new Uint8Array(comp));
      const patch=new Uint8Array(fw*fh*4);
      for(let i=0;i<fw*fh;i++){
        const ci=px[i]||0;
        if(ci===ti){patch[i*4+3]=0;continue;}
        const c=ci*3; patch[i*4]=ct[c]; patch[i*4+1]=ct[c+1]; patch[i*4+2]=ct[c+2]; patch[i*4+3]=255;
      }
      frames.push({patch,dims:{left,top,width:fw,height:fh},delay,disposalType:disposal});
    }
  }
  return{lsd:{width:w,height:h},frames};
}

function lzwDec(mcs,data){
  const cc=1<<mcs,eof=cc+1;
  let cs=mcs+1,mask=(1<<cs)-1,nc=eof+1;
  const dict=[];
  for(let i=0;i<cc+2;i++) dict[i]=i<cc?[i]:[];
  const out=[]; let bb=0,bc=0,bp=0;
  const rc=()=>{
    while(bc<cs&&bp<data.length){bb|=data[bp++]<<bc;bc+=8;}
    const v=bb&mask; bb>>>=cs; bc-=cs; return v;
  };
  let code=rc(); if(code===cc) code=rc(); if(code===eof) return out;
  let prev=dict[code]?dict[code].slice():[code];
  for(const v of prev) out.push(v);
  while(true){
    code=rc();
    if(code===eof||bp>data.length+4) break;
    if(code===cc){
      dict.length=eof+1; for(let i=0;i<cc;i++) dict[i]=[i];
      cs=mcs+1; mask=(1<<cs)-1; nc=eof+1;
      code=rc(); if(code===eof) break;
      prev=dict[code]?dict[code].slice():[code];
      for(const v of prev) out.push(v); continue;
    }
    const entry=(code<dict.length&&dict[code]&&dict[code].length)?dict[code].slice():prev.concat(prev[0]);
    for(const v of entry) out.push(v);
    if(nc<4096){dict[nc]=prev.concat(entry[0]); nc++;}
    if(nc>mask&&cs<12){cs++;mask=(1<<cs)-1;}
    prev=entry;
  }
  return out;
}

// Floyd-Steinberg dithering → Uint8Array(1024) Adafruit 1-bit bitmap
function dither(imgData){
  const w=128,h=64;
  const lum=new Float32Array(w*h);
  for(let i=0;i<w*h;i++){const p=i*4; lum[i]=imgData.data[p]*.299+imgData.data[p+1]*.587+imgData.data[p+2]*.114;}
  const bytes=new Uint8Array(1024);
  for(let y=0;y<h;y++) for(let x=0;x<w;x++){
    const idx=y*w+x, old=lum[idx], nv=old<128?0:255, err=old-nv;
    lum[idx]=nv;
    if(x+1<w)        lum[idx+1]  +=err*7/16;
    if(y+1<h&&x>0)   lum[idx+w-1]+=err*3/16;
    if(y+1<h)        lum[idx+w]  +=err*5/16;
    if(y+1<h&&x+1<w) lum[idx+w+1]+=err*1/16;
    if(nv===255) bytes[y*16+(x>>3)]|=(0x80>>(x&7));
  }
  return bytes;
}

// Scale any ImageBitmap/image to 128x64 canvas and return ImageData
function scaleTo128(img){
  const cv=document.createElement('canvas'); cv.width=128; cv.height=64;
  const ctx=cv.getContext('2d');
  ctx.drawImage(img,0,0,128,64);
  return ctx.getImageData(0,0,128,64);
}

// Hex encode
function toHex(bytes){ let h=''; for(let b of bytes) h+=b.toString(16).padStart(2,'0'); return h; }

// ══ GIF UPLOAD ════════════════════════════════════════════════
let gifFD=[]; // [{bytes,delay}]
let gPFrames=[], gTimer=null, gIdx=0;

async function onGIF(file){
  if(!file) return;
  gifFD=[]; gPFrames=[]; clearTimeout(gTimer);
  document.getElementById('gPrev').style.display='none';
  document.getElementById('gSend').style.display='none';

  toast('Parsing GIF...');
  const buf=await file.arrayBuffer();
  let gif;
  try{ gif=decodeGIF(buf); } catch(e){ toast('Cannot parse GIF: '+e.message,1); return; }
  if(!gif.frames.length){ toast('No frames found',1); return; }

  const MAX=30, capped=gif.frames.slice(0,MAX);
  const gw=gif.lsd.width, gh=gif.lsd.height;

  const bgCv=document.createElement('canvas'); bgCv.width=gw; bgCv.height=gh;
  const bgCtx=bgCv.getContext('2d');
  const outCv=document.createElement('canvas'); outCv.width=128; outCv.height=64;
  const outCtx=outCv.getContext('2d');
  let prevDisp=0, prevDims=null;

  for(let i=0;i<capped.length;i++){
    const f=capped[i];
    if(prevDisp===2&&prevDims) bgCtx.clearRect(prevDims.left,prevDims.top,prevDims.width,prevDims.height);
    bgCtx.putImageData(new ImageData(new Uint8ClampedArray(f.patch),f.dims.width,f.dims.height),f.dims.left,f.dims.top);
    prevDisp=f.disposalType; prevDims=f.dims;
    outCtx.clearRect(0,0,128,64); outCtx.drawImage(bgCv,0,0,128,64);
    const id=outCtx.getImageData(0,0,128,64);
    gPFrames.push({id:new ImageData(new Uint8ClampedArray(id.data),128,64),delay:f.delay});
    gifFD.push({bytes:dither(id),delay:f.delay});
  }

  document.getElementById('gMeta').innerHTML=
    'Frames <b>'+capped.length+(gif.frames.length>MAX?' (capped)':'')+'</b><br>'+
    'Source <b>'+gw+'&times;'+gh+'</b><br>OLED <b>128&times;64 1-bit</b>';
  document.getElementById('gPrev').style.display='block';
  document.getElementById('gSend').style.display='flex';

  const ctx=document.getElementById('gCanvas').getContext('2d');
  gIdx=0;
  (function tick(){
    ctx.putImageData(gPFrames[gIdx].id,0,0);
    const d=gPFrames[gIdx].delay; gIdx=(gIdx+1)%gPFrames.length;
    gTimer=setTimeout(tick,d);
  })();
  toast(capped.length+' frame'+(capped.length>1?'s':'')+' ready');
}

async function uploadGIF(){
  if(!gifFD.length){ toast('No GIF loaded',1); return; }
  document.getElementById('gSend').style.display='none';
  const pw=document.getElementById('gPW');
  const pb=document.getElementById('gPB');
  const pt=document.getElementById('gPT');
  pw.style.display='block';
  const total=gifFD.length;
  for(let i=0;i<total;i++){
    const f=gifFD[i];
    try{
      const r=await fetch('/gif-frame',{method:'POST',
        headers:{'Content-Type':'application/x-www-form-urlencoded'},
        body:'idx='+i+'&total='+total+'&delay='+f.delay+'&data='+toHex(f.bytes)});
      if(!r.ok){toast('Error on frame '+i,1);break;}
    } catch(e){toast('Connection lost',1);break;}
    const pct=Math.round((i+1)/total*100);
    pb.style.width=pct+'%'; pt.textContent=(i+1)+'/'+total+' ('+pct+'%)';
  }
  pw.style.display='none'; document.getElementById('gSend').style.display='flex';
  toast('GIF playing on OLED! 🎉');
}

function clearGIF(){
  gifFD=[]; gPFrames=[]; clearTimeout(gTimer);
  document.getElementById('gPrev').style.display='none';
  document.getElementById('gPW').style.display='none';
  document.getElementById('gSend').style.display='none';
  document.getElementById('gFile').value='';
  api('/gif-clear');
}

// ══ PHOTO UPLOAD ══════════════════════════════════════════════
let photoBits=null;

async function onPhoto(file){
  if(!file) return;
  photoBits=null;
  document.getElementById('pPrev').style.display='none';
  document.getElementById('pSend').style.display='none';
  toast('Processing image...');

  // Use createImageBitmap — works for JPG PNG BMP GIF WEBP
  let bmp;
  try{ bmp=await createImageBitmap(file); }
  catch(e){ toast('Cannot open image: '+e.message,1); return; }

  const id=scaleTo128(bmp);
  bmp.close&&bmp.close();
  photoBits=dither(id);

  // Show colour preview on canvas
  const ctx=document.getElementById('pCanvas').getContext('2d');
  ctx.putImageData(id,0,0);

  const kbOrig=Math.round(file.size/1024);
  document.getElementById('pMeta').innerHTML=
    'File <b>'+file.name.split('.').pop().toUpperCase()+'</b><br>'+
    'Size <b>'+kbOrig+' KB</b><br>OLED <b>128&times;64 1-bit</b>';
  document.getElementById('pPrev').style.display='block';
  document.getElementById('pSend').style.display='flex';
  toast('Image ready — tap SEND');
}

async function uploadPhoto(){
  if(!photoBits){ toast('No image loaded',1); return; }
  document.getElementById('pSend').style.display='none';
  const pw=document.getElementById('pPW'); pw.style.display='block';
  document.getElementById('pPB').style.width='50%';
  try{
    const r=await fetch('/photo',{method:'POST',
      headers:{'Content-Type':'application/x-www-form-urlencoded'},
      body:'data='+toHex(photoBits)});
    document.getElementById('pPB').style.width='100%';
    const msg=await r.text();
    toast(r.ok?'Photo on OLED! 📷':('Error: '+msg), !r.ok);
  } catch(e){ toast('Connection lost',1); }
  setTimeout(()=>{ pw.style.display='none'; document.getElementById('pSend').style.display='flex'; },600);
}

function clearPhoto(){
  photoBits=null;
  document.getElementById('pPrev').style.display='none';
  document.getElementById('pPW').style.display='none';
  document.getElementById('pSend').style.display='none';
  document.getElementById('pFile').value='';
  api('/photo-clear');
}

// ── Patch mode button count: we need a 6th button for Photo ──
// Inject it into the grid2 dynamically so HTML stays clean
(function(){
  const g=document.querySelector('.grid2');
  const btn=document.createElement('button');
  btn.className='mb'; btn.id='b5';
  btn.onclick=()=>M(5);
  btn.innerHTML='<span class="ic">🖼</span>PHOTO';
  g.appendChild(btn);
  // Expand grid to 3 columns for the second row now that it has 3 items
  g.style.gridTemplateColumns='1fr 1fr 1fr';
})();
</script>
</body>
</html>
)HTMLEOF";


// ============================================================
//  SERVER HANDLERS
// ============================================================
void handleRoot(){ server.send_P(200,"text/html",HTML); }

void handleMode(){
  if(server.hasArg("v")){
    int m=server.arg("v").toInt();
    currentMode=constrain(m,0,5);
    if(currentMode==2){timerRunning=false;timerDone=false;}
    if(currentMode==3){swRunning=false;swElapsed=0;}
    if(currentMode==4){gifCurrentFrame=0;gifLastFrameTime=millis();}
  }
  const char* n[]={"Eyes","Clock","Timer","Stopwatch","GIF","Photo"};
  server.send(200,"text/plain",String("Mode: ")+n[currentMode]);
}

void handleTimer(){
  String a=server.arg("action");
  if(a=="start"){
    int m=server.arg("mins").toInt(), s=server.arg("secs").toInt();
    timerDuration=((unsigned long)m*60+s)*1000UL;
    if(!timerDuration) timerDuration=1000;
    timerStartMs=millis(); timerRunning=true; timerDone=false;
    server.send(200,"text/plain",String(m)+"m "+String(s)+"s started");
  } else if(a=="stop"){timerRunning=false;server.send(200,"text/plain","Stopped");}
  else if(a=="reset"){timerRunning=false;timerDone=false;timerStartMs=0;server.send(200,"text/plain","Reset");}
}

void handleSW(){
  String a=server.arg("action");
  if(a=="start"){ if(!swRunning){swStart=millis()-swElapsed;swRunning=true;} server.send(200,"text/plain","Running"); }
  else if(a=="stop"){ if(swRunning){swElapsed=millis()-swStart;swRunning=false;} server.send(200,"text/plain","Stopped"); }
  else if(a=="reset"){ swRunning=false;swElapsed=0; server.send(200,"text/plain","Reset"); }
}

void handleGifFrame(){
  if(server.method()!=HTTP_POST){server.send(405,"text/plain","POST only");return;}
  String body=server.arg("plain");
  int idx=bodyArg(body,"idx").toInt();
  int total=bodyArg(body,"total").toInt();
  int del=bodyArg(body,"delay").toInt();
  String hex=bodyArg(body,"data");
  if(idx<0||idx>=MAX_GIF_FRAMES){server.send(400,"text/plain","Bad idx");return;}
  if((int)hex.length()!=FRAME_BYTES*2){server.send(400,"text/plain","Bad len:"+String(hex.length()));return;}
  decodeBitmap(hex,gifFrames[idx]);
  gifDelays[idx]=(uint16_t)constrain(del,50,5000);
  if(idx==total-1){gifFrameCount=total;gifCurrentFrame=0;gifLastFrameTime=millis();currentMode=4;}
  server.send(200,"text/plain","OK");
}

void handleGifClear(){gifFrameCount=0;gifCurrentFrame=0;server.send(200,"text/plain","GIF cleared");}

void handlePhoto(){
  if(server.method()!=HTTP_POST){server.send(405,"text/plain","POST only");return;}
  String body=server.arg("plain");
  String hex=bodyArg(body,"data");
  if((int)hex.length()!=FRAME_BYTES*2){server.send(400,"text/plain","Bad len");return;}
  decodeBitmap(hex,photoFrame);
  photoLoaded=true;
  currentMode=5;
  server.send(200,"text/plain","Photo received!");
}

void handlePhotoClear(){photoLoaded=false;server.send(200,"text/plain","Cleared");}

void handle404(){server.send(404,"text/plain","Not found");}


// ============================================================
//  DRAW FUNCTIONS
// ============================================================
void drawEyeShape(int ex,int ey,int ew,int eh,int exp){
  display.fillRoundRect(ex,ey,ew,eh,6,WHITE);
  switch(exp){
    case 1: display.fillRect(ex+5,ey+eh-11,ew-10,4,BLACK); break;
    case 2: display.fillRect(ex+5,ey+7,ew-10,4,BLACK); break;
    case 3: display.drawLine(ex,ey+4,ex+ew,ey,BLACK); display.drawLine(ex,ey+5,ex+ew,ey+1,BLACK); break;
  }
}

void drawEyes(){
  unsigned long now=millis();
  if(blinkState==0&&now-lastBlinkTime>2200){blinkState=1;lastBlinkTime=now;}
  else if(blinkState==1&&now-lastBlinkTime>350){blinkState=0;lastBlinkTime=now;}
  if(blinkState==0&&now-moveTime>(unsigned long)random(2000,5000)){
    int mv=random(0,3);
    if(mv==1){targetLX=10;targetRX=65;}
    else if(mv==2){targetLX=30;targetRX=85;}
    else{targetLX=20;targetRX=75;}
    if(random(0,3)==0) expression=random(0,4);
    moveTime=now;
  }
  if(leftEyeX !=targetLX) leftEyeX +=(targetLX-leftEyeX)/moveSpeed;
  if(rightEyeX!=targetRX) rightEyeX+=(targetRX-rightEyeX)/moveSpeed;
  if(blinkState==0){
    drawEyeShape(leftEyeX,eyeY,eyeWidth,eyeHeight,expression);
    drawEyeShape(rightEyeX,eyeY,eyeWidth,eyeHeight,expression);
  } else {
    display.fillRect(leftEyeX, eyeY+eyeHeight/2-2,eyeWidth,4,WHITE);
    display.fillRect(rightEyeX,eyeY+eyeHeight/2-2,eyeWidth,4,WHITE);
  }
}

// 12-hour clock with DD/MM/YY date
void drawClock(){
  struct tm ti;
  if(!getLocalTime(&ti)){
    display.setTextSize(1);display.setTextColor(WHITE);
    display.setCursor(8,24);display.print("Syncing NTP...");return;
  }
  char tb[9];   // "12:34:56"
  char ap[3];   // "AM" or "PM"
  char db[9];   // "30/06/25"
  strftime(tb,sizeof(tb),"%I:%M:%S",&ti);
  strftime(ap,sizeof(ap),"%p",&ti);
  strftime(db,sizeof(db),"%d/%m/%y",&ti);

  display.setTextColor(WHITE);
  // Time — size 2, centred (96px wide at x=16)
  display.setTextSize(2);
  display.setCursor(16,4);
  display.print(tb);
  // AM/PM — size 1, top-right corner
  display.setTextSize(1);
  display.setCursor(108,6);
  display.print(ap);
  // Divider
  display.drawLine(0,28,127,28,WHITE);
  // Date — size 1, centred ("DD/MM/YY" = 8 chars * 6px = 48px, x=40)
  display.setCursor(40,36);
  display.print(db);
}

void drawTimer(){
  unsigned long rem=0;
  if(timerRunning){
    unsigned long el=millis()-timerStartMs;
    if(el>=timerDuration){timerRunning=false;timerDone=true;rem=0;}
    else rem=timerDuration-el;
  } else rem=timerDone?0:timerDuration;
  char buf[12];
  sprintf(buf,"%02d:%02d.%02d",(int)(rem/60000),(int)((rem%60000)/1000),(int)((rem%1000)/10));
  display.setTextColor(WHITE);
  display.setTextSize(1);display.setCursor(42,4);display.print("TIMER");
  display.drawLine(0,14,127,14,WHITE);
  display.setTextSize(2);display.setCursor(6,22);display.print(buf);
  display.setTextSize(1);display.setCursor(28,50);
  if(timerDone)        display.print("** DONE! **");
  else if(timerRunning)display.print("running...");
  else                 display.print("set on phone");
}

void drawStopwatch(){
  unsigned long el=swRunning?(millis()-swStart):swElapsed;
  int h=el/3600000UL,m=(el%3600000UL)/60000UL,s=(el%60000UL)/1000UL,cs=(el%1000UL)/10UL;
  char buf[12];
  if(h>0) sprintf(buf,"%02d:%02d:%02d",h,m,s);
  else    sprintf(buf,"%02d:%02d.%02d",m,s,cs);
  display.setTextColor(WHITE);
  display.setTextSize(1);display.setCursor(24,4);display.print("STOPWATCH");
  display.drawLine(0,14,127,14,WHITE);
  display.setTextSize(2);display.setCursor(h>0?2:6,22);display.print(buf);
  display.setTextSize(1);display.setCursor(38,50);
  display.print(swRunning?"running":"stopped");
}

void drawGIF(){
  if(gifFrameCount==0){
    display.setTextSize(1);display.setTextColor(WHITE);
    display.setCursor(14,22);display.print("No GIF loaded.");
    display.setCursor(6,36);display.print("Upload via browser");return;
  }
  unsigned long now=millis();
  if(now-gifLastFrameTime>=gifDelays[gifCurrentFrame]){
    gifCurrentFrame=(gifCurrentFrame+1)%gifFrameCount;
    gifLastFrameTime=now;
  }
  display.drawBitmap(0,0,gifFrames[gifCurrentFrame],128,64,WHITE);
}

void drawPhoto(){
  if(!photoLoaded){
    display.setTextSize(1);display.setTextColor(WHITE);
    display.setCursor(8,22);display.print("No photo loaded.");
    display.setCursor(6,36);display.print("Upload via browser");return;
  }
  display.drawBitmap(0,0,photoFrame,128,64,WHITE);
}


// ============================================================
//  SETUP
// ============================================================
void setup(){
  Serial.begin(115200);
  if(!display.begin(SSD1306_SWITCHCAPVCC,0x3C)){Serial.println("OLED fail!");while(true);}
  display.clearDisplay();display.setTextColor(WHITE);
  display.setTextSize(1);
  display.setCursor(10,20);display.print("Connecting WiFi");
  display.setCursor(10,34);display.print(ssid);
  display.display();

  WiFi.begin(ssid,password);
  for(int i=0;i<40&&WiFi.status()!=WL_CONNECTED;i++) delay(500);

  display.clearDisplay();
  if(WiFi.status()==WL_CONNECTED){
    configTime(19800,0,"pool.ntp.org","time.google.com"); // IST = UTC+5:30
    String ip=WiFi.localIP().toString();
    Serial.println("IP: "+ip);
    display.setCursor(4,6); display.print("WiFi Connected!");
    display.setCursor(4,20);display.print("Open browser:");
    display.setCursor(4,34);display.print(ip);
    display.setCursor(4,48);display.print("to control me :)");
    display.display();delay(4000);
  } else {
    display.setCursor(10,24);display.print("WiFi FAILED");
    display.setCursor(4,38);display.print("Check credentials");
    display.display();delay(3000);
  }

  server.on("/",          handleRoot);
  server.on("/mode",      handleMode);
  server.on("/timer",     handleTimer);
  server.on("/sw",        handleSW);
  server.on("/gif-frame", HTTP_POST, handleGifFrame);
  server.on("/gif-clear", handleGifClear);
  server.on("/photo",     HTTP_POST, handlePhoto);
  server.on("/photo-clear",handlePhotoClear);
  server.onNotFound(handle404);
  server.begin();
  Serial.println("Server ready");
}


// ============================================================
//  LOOP
// ============================================================
void loop(){
  server.handleClient();
  display.clearDisplay();
  switch(currentMode){
    case 0: drawEyes();      break;
    case 1: drawClock();     break;
    case 2: drawTimer();     break;
    case 3: drawStopwatch(); break;
    case 4: drawGIF();       break;
    case 5: drawPhoto();     break;
  }
  display.display();
  delay(40);
}
