#pragma once

namespace pico_page::platform {
inline constexpr char upload_page_en[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Meta Page · Wi-Fi Transfer</title>
<style>
:root{--bg:#f2efe9;--card:#fff;--ink:#1a1917;--muted:#68645c;--line:#d8d2c7;--accent:#1a1917;--danger:#a33327}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.5 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;padding:18px 14px 56px}
.wrap{max-width:780px;margin:0 auto}
header{display:flex;justify-content:space-between;align-items:flex-end;gap:12px;flex-wrap:wrap;margin-bottom:14px}
h1{margin:0;font-size:26px;letter-spacing:-.02em}
.sub{color:var(--muted);font-size:13px;margin-top:2px}
.pill{display:inline-block;padding:4px 10px;border:1px solid var(--line);border-radius:999px;background:var(--card);font-size:12px;font-weight:600}
.bar-wrap{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:10px 14px;margin-bottom:14px}
.bar-row{display:flex;justify-content:space-between;font-size:13px;margin-bottom:6px}
.bar{height:8px;background:#e5e0d6;border-radius:99px;overflow:hidden}
.bar>i{display:block;height:100%;background:var(--ink);width:0;transition:width .2s}
.tabs{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-bottom:14px}
.tab{padding:10px 8px;border:1.5px solid var(--ink);background:transparent;color:var(--ink);font-weight:600;border-radius:10px;cursor:pointer;font-size:14px}
.tab.active{background:var(--ink);color:#fff}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:16px;margin-bottom:14px}
.card h2{margin:0 0 6px;font-size:18px}
.hint{margin:0 0 12px;color:var(--muted);font-size:13px}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
button{font:inherit;padding:8px 14px;border-radius:9px;border:1px solid var(--line);background:#faf8f4;color:var(--ink);cursor:pointer;font-weight:500}
button:disabled{opacity:.45;cursor:not-allowed}
button.primary{background:var(--ink);color:#fff;border-color:var(--ink)}
button.danger{color:var(--danger);border-color:#e2c3be;background:#fff8f7}
button.sm{padding:5px 10px;font-size:13px;border-radius:7px}
input[type=file]{font:inherit;max-width:100%}
.prog{margin-top:10px;font-size:13px;color:var(--muted);min-height:20px}
.pbar{height:6px;background:#e5e0d6;border-radius:99px;overflow:hidden;margin-top:6px;display:none}
.pbar>i{display:block;height:100%;background:var(--ink);width:0}
.list{list-style:none;margin:12px 0 0;padding:0;border-top:1px solid var(--line)}
.list li{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:10px 2px;border-bottom:1px solid #ece7de;flex-wrap:wrap}
.fname{flex:1;min-width:180px;word-break:break-word}
.fname button{border:0;background:none;padding:0;font-weight:600;text-align:left}
.fname button:hover{text-decoration:underline}
.fmeta{display:block;font-size:12px;color:var(--muted)}
.crop-box{display:flex;gap:18px;flex-wrap:wrap;align-items:flex-start}
canvas{border:1.5px solid var(--ink);border-radius:8px;background:#e8e4dc;touch-action:none;cursor:grab;max-width:100%;height:auto}
canvas:active{cursor:grabbing}
.crop-ctrl{flex:1;min-width:220px}
.crop-ctrl label{display:block;font-weight:600;font-size:13px;margin:12px 0 4px}
.crop-ctrl input[type=range]{width:100%;accent-color:var(--ink)}
.hidden{display:none!important}
dialog{border:1px solid var(--line);border-radius:14px;padding:18px;max-width:400px;width:92%}
dialog::backdrop{background:rgba(0,0,0,.35)}
dialog input[type=text]{width:100%;padding:9px 10px;border:1px solid var(--line);border-radius:8px;font:inherit;margin:10px 0 14px}
</style></head><body><div class="wrap">
<header>
  <div><h1>Meta Page</h1><div class="sub">Wi-Fi Transfer &amp; SD Card Manager</div></div>
  <div class="pill" id="netBadge">Connecting...</div>
</header>

<div class="bar-wrap">
  <div class="bar-row"><span id="storText">SD Card: loading...</span><button class="sm" id="btnRefreshInfo">Refresh</button></div>
  <div class="bar"><i id="storBar"></i></div>
</div>

<div class="tabs">
  <button class="tab active" data-tab="quick">Quick Upload</button>
  <button class="tab" data-tab="files">SD Files</button>
  <button class="tab" data-tab="wall">Lock Screen</button>
</div>

<div id="pane-quick">
  <div class="card">
    <h2>Books (EPUB / TXT)</h2>
    <p class="hint">Automatically saved to <b>Books/</b> (up to 64 MB per file).</p>
    <div class="row"><input type="file" id="inBook" accept=".epub,.txt" multiple><button class="primary" id="btnBook">Upload Books</button></div>
    <div class="pbar" id="pbBook"><i></i></div><div class="prog" id="stBook"></div>
  </div>
  <div class="card">
    <h2>Fonts (TTF / OTF)</h2>
    <p class="hint">Automatically saved to <b>Fonts/</b> (up to 32 MB per file).</p>
    <div class="row"><input type="file" id="inFont" accept=".ttf,.otf" multiple><button class="primary" id="btnFont">Upload Fonts</button></div>
    <div class="pbar" id="pbFont"><i></i></div><div class="prog" id="stFont"></div>
  </div>
  <div class="card">
    <h2>Lock Screen Images (PNG / JPG)</h2>
    <p class="hint">Saved to <b>LockScreens/</b> (up to 2 MB). Use the <b>Lock Screen</b> tab to crop photos to 684 × 1216.</p>
    <div class="row"><input type="file" id="inImg" accept=".png,.jpg,.jpeg" multiple><button class="primary" id="btnImg">Upload Images</button></div>
    <div class="pbar" id="pbImg"><i></i></div><div class="prog" id="stImg"></div>
  </div>
</div>

<div id="pane-files" class="hidden">
  <div class="card">
    <div class="row" style="justify-content:space-between;margin-bottom:10px">
      <div class="row"><button class="sm" id="btnUp">↑ Up</button><b id="curPath">/</b></div>
      <div class="row"><button class="sm" id="btnMkdir">+ Folder</button><button class="sm" id="btnReloadDir">Reload</button></div>
    </div>
    <div class="row" style="padding:10px;background:#faf8f4;border:1px dashed var(--line);border-radius:10px">
      <input type="file" id="inAny" multiple>
      <button class="primary sm" id="btnAny">Upload to this folder</button>
    </div>
    <div class="pbar" id="pbAny"><i></i></div><div class="prog" id="stAny"></div>
    <ul class="list" id="fileList"></ul>
  </div>
</div>

<div id="pane-wall" class="hidden">
  <div class="card">
    <h2>Crop &amp; Set Lock Screen (684 × 1216)</h2>
    <p class="hint">Choose any photo, drag to frame, adjust zoom, then upload to set it immediately as your Lock Screen.</p>
    <div class="crop-box">
      <canvas id="cropCv" width="342" height="608"></canvas>
      <div class="crop-ctrl">
        <input type="file" id="inWall" accept="image/*">
        <label for="wallZoom">Zoom (<span id="zoomVal">1.00×</span>)</label>
        <input type="range" id="wallZoom" min="1" max="3" step="0.01" value="1">
        <div class="row" style="margin-top:12px">
          <button id="btnWallReset">Center Reset</button>
          <button class="primary" id="btnWallSend" disabled>Crop &amp; Set Lock Screen</button>
        </div>
        <div class="pbar" id="pbWall"><i></i></div>
        <div class="prog" id="stWall">Select an image to begin.</div>
      </div>
    </div>
  </div>
</div>

<dialog id="dlg">
  <h3 id="dlgTitle" style="margin:0 0 6px"></h3>
  <div id="dlgDesc" class="hint" style="margin-bottom:6px"></div>
  <input type="text" id="dlgInput">
  <div class="row" style="justify-content:flex-end">
    <button id="dlgCancel">Cancel</button>
    <button class="primary" id="dlgOk">Confirm</button>
  </div>
</dialog>
</div>
<script>
const $=id=>document.getElementById(id);
let curDir='',busy=false;
const fmtBytes=b=>{if(b<1024)return b+' B';if(b<1048576)return(b/1024).toFixed(1)+' KB';if(b<1073741824)return(b/1048576).toFixed(2)+' MB';return(b/1073741824).toFixed(2)+' GB';};
const crcTable=(()=>{const t=new Uint32Array(256);for(let i=0;i<256;i++){let c=i;for(let k=0;k<8;k++)c=(c&1)?(0xedb88320^(c>>>1)):(c>>>1);t[i]=c>>>0;}return t;})();
async function crc32Hex(blob){const buf=new Uint8Array(await blob.arrayBuffer());let c=0xffffffff;for(let i=0;i<buf.length;i++)c=crcTable[(c^buf[i])&255]^(c>>>8);return((c^0xffffffff)>>>0).toString(16).padStart(8,'0');}

document.querySelectorAll('.tab').forEach(b=>b.onclick=()=>{
  document.querySelectorAll('.tab').forEach(x=>x.classList.remove('active'));
  b.classList.add('active');
  ['quick','files','wall'].forEach(t=>$('pane-'+t).classList.toggle('hidden',t!==b.dataset.tab));
  if(b.dataset.tab==='files')loadDir(curDir);
});

async function apiJson(url,opts={}){
  const r=await fetch(url,{cache:'no-store',...opts,headers:{'X-Pico-Token':token,...(opts.headers||{})}});
  const j=await r.json().catch(()=>({error:'Invalid response'}));
  if(!r.ok)throw new Error(j.error||('HTTP '+r.status));
  return j;
}

async function loadInfo(){
  try{
    const d=await apiJson('/api/info');
    $('netBadge').textContent=(d.hotspot?'Hotspot: ':'Wi-Fi: ')+(d.network||'Connected');
    const used=Math.max(0,d.total_bytes-d.free_bytes);
    const pct=d.total_bytes?Math.min(100,Math.round(used*100/d.total_bytes)):0;
    $('storText').textContent='SD Card: '+fmtBytes(d.free_bytes)+' free / '+fmtBytes(d.total_bytes);
    $('storBar').style.width=pct+'%';
  }catch(e){$('storText').textContent='Status: '+e.message;}
}
$('btnRefreshInfo').onclick=loadInfo;

function xhrUpload(url,blob,headers,pbEl,stEl,label){
  return new Promise((resolve,reject)=>{
    const xhr=new XMLHttpRequest();const t0=Date.now();
    pbEl.style.display='block';pbEl.firstElementChild.style.width='0%';
    xhr.open('POST',url,true);
    xhr.setRequestHeader('X-Pico-Token',token);
    for(const[k,v]of Object.entries(headers))xhr.setRequestHeader(k,v);
    xhr.upload.onprogress=e=>{
      if(!e.lengthComputable)return;
      const pct=Math.min(100,Math.round(e.loaded*100/e.total));
      const dt=Math.max(0.05,(Date.now()-t0)/1000);
      pbEl.firstElementChild.style.width=pct+'%';
      stEl.textContent='Uploading '+label+': '+pct+'% ('+fmtBytes(e.loaded/dt)+'/s)';
    };
    xhr.onload=()=>{
      if(xhr.status>=200&&xhr.status<300)resolve(xhr.responseText);
      else reject(new Error(xhr.responseText||('HTTP '+xhr.status)));
    };
    xhr.onerror=()=>reject(new Error('Network error'));
    xhr.send(blob);
  });
}

async function precheck(headers){
  const r=await fetch('/check',{method:'POST',cache:'no-store',headers:{'X-Pico-Token':token,...headers}});
  if(!r.ok)throw new Error((await r.text().catch(()=>''))||('HTTP '+r.status));
}

async function uploadTyped(inputEl,pbEl,stEl){
  const files=[...inputEl.files];if(!files.length||busy)return;
  busy=true;let ok=0;
  try{
    for(const f of files){
      stEl.textContent='Checking '+f.name+'...';
      const crc=await crc32Hex(f);
      const hdr={'X-Pico-Name':encodeURIComponent(f.name),'X-Pico-CRC':crc};
      await precheck({...hdr,'X-Pico-Size':String(f.size)});
      await xhrUpload('/upload',f,hdr,pbEl,stEl,f.name);
      ok++;
    }
    stEl.textContent='Uploaded '+ok+' file(s) successfully.';
    inputEl.value='';loadInfo();
  }catch(e){stEl.textContent='Error: '+e.message;}
  finally{busy=false;setTimeout(()=>{pbEl.style.display='none';},1200);}
}
$('btnBook').onclick=()=>uploadTyped($('inBook'),$('pbBook'),$('stBook'));
$('btnFont').onclick=()=>uploadTyped($('inFont'),$('pbFont'),$('stFont'));
$('btnImg').onclick=()=>uploadTyped($('inImg'),$('pbImg'),$('stImg'));

async function loadDir(path){
  curDir=path||'';
  $('curPath').textContent='/'+curDir;
  $('btnUp').disabled=!curDir;
  $('fileList').innerHTML='<li><span class="fmeta">Loading...</span></li>';
  try{
    const d=await apiJson('/api/files?path='+encodeURIComponent(curDir));
    const ul=$('fileList');ul.innerHTML='';
    if(!d.entries.length){ul.innerHTML='<li><span class="fmeta">Empty folder</span></li>';return;}
    for(const e of d.entries){
      const rel=curDir?(curDir+'/'+e.name):e.name;
      const li=document.createElement('li');
      const left=document.createElement('div');left.className='fname';
      if(e.dir){
        const b=document.createElement('button');b.textContent='[Folder] '+e.name;b.onclick=()=>loadDir(rel);left.append(b);
      }else{
        const s=document.createElement('div');s.textContent=e.name;
        const m=document.createElement('span');m.className='fmeta';m.textContent=fmtBytes(e.size);
        left.append(s,m);
      }
      const act=document.createElement('div');act.className='row';
      if(!e.dir){
        const dl=document.createElement('button');dl.className='sm';dl.textContent='Download';
        dl.onclick=()=>{location.href='/api/download?path='+encodeURIComponent(rel)+'&token='+encodeURIComponent(token);};
        const cp=document.createElement('button');cp.className='sm';cp.textContent='Copy';
        cp.onclick=()=>openDlg('copy',rel,e.name);
        act.append(dl,cp);
      }
      const rn=document.createElement('button');rn.className='sm';rn.textContent='Rename';rn.onclick=()=>openDlg('rename',rel,e.name);
      const del=document.createElement('button');del.className='sm danger';del.textContent='Delete';del.onclick=()=>openDlg('delete',rel,e.name,e.dir);
      act.append(rn,del);li.append(left,act);ul.append(li);
    }
  }catch(err){$('fileList').innerHTML='<li><span class="fmeta">Error: '+err.message+'</span></li>';}
}
$('btnUp').onclick=()=>{const i=curDir.lastIndexOf('/');loadDir(i<0?'':curDir.slice(0,i));};
$('btnReloadDir').onclick=()=>loadDir(curDir);
$('btnMkdir').onclick=()=>openDlg('mkdir',curDir,'');

$('btnAny').onclick=async()=>{
  const files=[...$('inAny').files];if(!files.length||busy)return;
  busy=true;let ok=0;
  try{
    for(const f of files){
      const hdr={'X-Pico-Name':encodeURIComponent(f.name),'X-Pico-Dir':encodeURIComponent(curDir||'/')};
      try{await xhrUpload('/upload',f,hdr,$('pbAny'),$('stAny'),f.name);}
      catch(e){
        if(String(e.message).includes('already exists')&&confirm('Overwrite '+f.name+'?')){
          await xhrUpload('/upload',f,{...hdr,'X-Pico-Overwrite':'1'},$('pbAny'),$('stAny'),f.name);
        }else throw e;
      }
      ok++;
    }
    $('stAny').textContent='Uploaded '+ok+' file(s) to /'+curDir;
    $('inAny').value='';loadInfo();loadDir(curDir);
  }catch(e){$('stAny').textContent='Error: '+e.message;}
  finally{busy=false;setTimeout(()=>{$('pbAny').style.display='none';},1200);}
};

let dlgState=null;
function openDlg(action,path,name,isDir){
  dlgState={action,path,name};
  $('dlgTitle').textContent={mkdir:'New Folder',rename:'Rename',copy:'Copy File',delete:'Delete'}[action];
  $('dlgDesc').textContent=action==='delete'?('Delete /'+path+(isDir?' and all contents?':'?')):('Folder: /'+(curDir||''));
  $('dlgInput').classList.toggle('hidden',action==='delete');
  $('dlgInput').value=action==='copy'?name.replace(/(\.[^.]+)?$/,'_copy$1'):(action==='rename'?name:'');
  $('dlgOk').className=action==='delete'?'danger':'primary';
  $('dlg').showModal();
  if(action!=='delete')$('dlgInput').focus();
}
$('dlgCancel').onclick=()=>$('dlg').close();
$('dlgOk').onclick=async()=>{
  if(!dlgState)return;
  const{action,path}=dlgState;const val=$('dlgInput').value.trim();
  if(action!=='delete'&&(!val||/[\\/:*?"<>|]/.test(val))){alert('Invalid name');return;}
  const target=curDir?(curDir+'/'+val):val;
  try{
    await apiJson('/api/files',{method:'POST',headers:{'Content-Type':'application/json'},
      body:JSON.stringify({action,path,target})});
    $('dlg').close();loadInfo();loadDir(curDir);
  }catch(e){alert(e.message);}
};

// 684x1216 Lock Screen Cropper
const CW=684,CH=1216,cv=$('cropCv'),ctx=cv.getContext('2d');
let wImg=null,wZoom=1,wX=0,wY=0,drag=null;
function baseScale(){return wImg?Math.max(CW/wImg.naturalWidth,CH/wImg.naturalHeight):1;}
function clampCrop(){
  if(!wImg)return;
  const s=baseScale()*wZoom,dw=wImg.naturalWidth*s,dh=wImg.naturalHeight*s;
  wX=Math.min(0,Math.max(CW-dw,wX));wY=Math.min(0,Math.max(CH-dh,wY));
}
function resetCrop(){
  wZoom=1;$('wallZoom').value='1';$('zoomVal').textContent='1.00×';
  if(wImg){const s=baseScale();wX=(CW-wImg.naturalWidth*s)/2;wY=(CH-wImg.naturalHeight*s)/2;}
  drawCrop(cv);
}
function drawCrop(target){
  const c=target.getContext('2d');
  c.setTransform(target.width/CW,0,0,target.height/CH,0,0);
  c.fillStyle='#e8e4dc';c.fillRect(0,0,CW,CH);
  if(wImg){const s=baseScale()*wZoom;c.drawImage(wImg,wX,wY,wImg.naturalWidth*s,wImg.naturalHeight*s);}
  else{c.fillStyle='#68645c';c.font='30px sans-serif';c.textAlign='center';c.fillText('684 × 1216',CW/2,CH/2);}
}
$('inWall').onchange=()=>{
  const f=$('inWall').files[0];wImg=null;$('btnWallSend').disabled=true;
  if(!f){drawCrop(cv);return;}
  const u=URL.createObjectURL(f),img=new Image();
  img.onload=()=>{URL.revokeObjectURL(u);wImg=img;$('btnWallSend').disabled=false;resetCrop();$('stWall').textContent='Drag image to position, then click Crop & Set Lock Screen.';};
  img.onerror=()=>{URL.revokeObjectURL(u);$('stWall').textContent='Cannot read this image.';};
  img.src=u;
};
$('wallZoom').oninput=()=>{
  const prev=baseScale()*wZoom;wZoom=parseFloat($('wallZoom').value);$('zoomVal').textContent=wZoom.toFixed(2)+'×';
  if(wImg){const next=baseScale()*wZoom;wX=CW/2-(CW/2-wX)*(next/prev);wY=CH/2-(CH/2-wY)*(next/prev);clampCrop();drawCrop(cv);}
};
$('btnWallReset').onclick=resetCrop;
cv.onpointerdown=e=>{if(!wImg)return;cv.setPointerCapture(e.pointerId);drag={x:e.clientX,y:e.clientY,ox:wX,oy:wY};};
cv.onpointermove=e=>{if(!drag)return;const r=cv.getBoundingClientRect();wX=drag.ox+(e.clientX-drag.x)*(CW/r.width);wY=drag.oy+(e.clientY-drag.y)*(CH/r.height);clampCrop();drawCrop(cv);};
cv.onpointerup=cv.onpointercancel=()=>{drag=null;};
$('btnWallSend').onclick=async()=>{
  if(!wImg||busy)return;busy=true;
  try{
    $('stWall').textContent='Generating 684 × 1216 JPEG...';
    const out=document.createElement('canvas');out.width=CW;out.height=CH;drawCrop(out);
    let blob=null;
    for(const q of[0.88,0.76,0.62,0.48]){
      blob=await new Promise(r=>out.toBlob(r,'image/jpeg',q));
      if(blob&&blob.size<=2097152)break;
    }
    if(!blob||blob.size>2097152)throw new Error('Image exceeds 2 MB limit');
    const name='lockscreen-'+Date.now()+'.jpg';
    const crc=await crc32Hex(blob);
    const hdr={'X-Pico-Name':encodeURIComponent(name),'X-Pico-CRC':crc,'X-Pico-Wallpaper':'1'};
    await precheck({...hdr,'X-Pico-Size':String(blob.size)});
    await xhrUpload('/upload',blob,hdr,$('pbWall'),$('stWall'),name);
    $('stWall').textContent='Saved '+name+' & activated as Lock Screen!';
    loadInfo();
  }catch(e){$('stWall').textContent='Error: '+e.message;}
  finally{busy=false;setTimeout(()=>{$('pbWall').style.display='none';},1200);}
};

drawCrop(cv);
loadInfo();
</script></body></html>)HTML";
}
