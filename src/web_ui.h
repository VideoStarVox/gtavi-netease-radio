#pragma once

namespace radio {

inline constexpr const char* kWebUiHtml = R"HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>GTA VI 网易云车载电台控制台</title>
<style>
:root{
  --bg:#0f0e11; --panel:#19171c; --panel2:#221f27; --border:#2e2a35;
  --red:#ec4141; --red2:#ff5c5c; --text:#f3f2f6; --muted:#9a95a6; --ok:#35c47c;
}
*{box-sizing:border-box;margin:0;padding:0}
body{background:radial-gradient(circle at top right,#291217 0%,var(--bg) 45%);color:var(--text);
  font-family:"Microsoft YaHei","PingFang SC",system-ui,-apple-system,sans-serif;min-height:100vh;padding-bottom:96px}
header{display:flex;align-items:center;justify-content:space-between;gap:14px;padding:16px 24px;
  background:rgba(25,23,28,.9);backdrop-filter:blur(12px);border-bottom:1px solid var(--border);position:sticky;top:0;z-index:20}
.brand{display:flex;align-items:center;gap:12px}
.logo{width:36px;height:36px;border-radius:10px;background:linear-gradient(135deg,var(--red),#b81d24);
  display:flex;align-items:center;justify-content:center;font-weight:900;font-size:18px;box-shadow:0 4px 16px rgba(236,65,65,.4)}
.brand h1{font-size:18px;font-weight:700}
.brand small{display:block;color:var(--muted);font-size:12px}
.pill{display:inline-flex;align-items:center;gap:8px;padding:6px 12px;border-radius:999px;
  background:var(--panel2);border:1px solid var(--border);font-size:13px}
.dot{width:8px;height:8px;border-radius:50%;background:var(--muted)}
.dot.on{background:var(--ok);box-shadow:0 0 8px var(--ok)}
.dot.red{background:var(--red)}
.account-bar{display:flex;align-items:center;gap:10px}
.avatar{width:30px;height:30px;border-radius:50%;object-fit:cover;border:1px solid var(--border);display:none}
button{background:var(--panel2);color:var(--text);border:1px solid var(--border);border-radius:8px;
  padding:8px 14px;font-size:13px;cursor:pointer;transition:.15s;font-family:inherit}
button:hover{border-color:var(--red);background:#2b2530}
button.primary{background:var(--red);border-color:var(--red);color:#fff;font-weight:600}
button.primary:hover{background:var(--red2)}
button.small{padding:5px 10px;font-size:12px}
main{max-width:1280px;margin:20px auto;padding:0 20px;display:grid;grid-template-columns:300px 1fr;gap:18px}
@media(max-width:900px){main{grid-template-columns:1fr}}
.card{background:var(--panel);border:1px solid var(--border);border-radius:14px;padding:16px}
.card h2{font-size:15px;margin-bottom:12px;display:flex;align-items:center;justify-content:space-between}
.qr-box{display:flex;flex-direction:column;align-items:center;gap:10px;padding:14px;
  background:var(--panel2);border-radius:12px;text-align:center}
.qr-img{width:190px;height:190px;background:#fff;border-radius:10px;padding:6px;display:block}
.qr-status{font-size:13px;color:var(--muted)}
.qr-status.ok{color:var(--ok);font-weight:600}
.qr-status.warn{color:#ffb84d}
.cookie-area{width:100%;margin-top:8px;display:none}
textarea,input[type=text],select{width:100%;background:#121015;color:var(--text);border:1px solid var(--border);
  border-radius:8px;padding:8px 10px;font-size:13px;font-family:inherit}
.pl-list{display:flex;flex-direction:column;gap:6px;max-height:420px;overflow-y:auto;margin-top:8px}
.pl-item{display:flex;align-items:center;justify-content:space-between;gap:8px;padding:9px 11px;
  border-radius:9px;background:var(--panel2);cursor:pointer;border:1px solid transparent;font-size:13px}
.pl-item:hover{border-color:#443c4f}
.pl-item.active{border-color:var(--red);background:rgba(236,65,65,.14)}
.pl-item .cnt{font-size:11px;color:var(--muted);flex-shrink:0}
.tabs{display:flex;gap:8px;margin-bottom:12px;flex-wrap:wrap}
.tab{padding:7px 14px;border-radius:8px;background:var(--panel2);cursor:pointer;font-size:13px;border:1px solid var(--border)}
.tab.active{background:var(--red);border-color:var(--red);color:#fff;font-weight:600}
.search-row{display:flex;gap:8px;margin-bottom:12px}
.tracks{display:flex;flex-direction:column;gap:4px;max-height:520px;overflow-y:auto}
.track{display:grid;grid-template-columns:34px 1fr 180px 58px;align-items:center;gap:10px;
  padding:9px 12px;border-radius:9px;cursor:pointer;font-size:13px}
.track:hover{background:var(--panel2)}
.track.active{background:rgba(236,65,65,.18);color:#fff}
.track .idx{color:var(--muted);text-align:center;font-size:12px}
.track.active .idx{color:var(--red);font-weight:700}
.track .t-name{white-space:nowrap;overflow:hidden;text-overflow:ellipsis;font-weight:500}
.track .t-art{color:var(--muted);white-space:nowrap;overflow:hidden;text-overflow:ellipsis;font-size:12px}
.track .t-dur{color:var(--muted);text-align:right;font-size:12px}
.cfg-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:12px}
.cfg-item label{display:block;font-size:12px;color:var(--muted);margin-bottom:5px}
.player-bar{position:fixed;left:0;right:0;bottom:0;height:82px;background:rgba(20,18,24,.96);
  backdrop-filter:blur(16px);border-top:1px solid var(--border);display:grid;
  grid-template-columns:1.2fr 1.6fr 1fr;align-items:center;gap:16px;padding:0 24px;z-index:30}
.now-left{display:flex;align-items:center;gap:12px;min-width:0}
.now-cover{width:54px;height:54px;border-radius:8px;object-fit:cover;background:#261a1d;border:1px solid var(--border);flex-shrink:0}
.now-meta{min-width:0}
.now-title{font-size:14px;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.now-artist{font-size:12px;color:var(--muted);white-space:nowrap;overflow:hidden;text-overflow:ellipsis;margin-top:2px}
.now-mid{display:flex;flex-direction:column;align-items:center;gap:6px}
.ctrl-btns{display:flex;align-items:center;gap:12px}
.play-btn{width:38px;height:38px;border-radius:50%;padding:0;display:flex;align-items:center;justify-content:center;
  background:var(--red);border:none;color:#fff;font-size:15px}
.play-btn:hover{background:var(--red2)}
.prog-wrap{display:flex;align-items:center;gap:8px;width:100%;max-width:440px;font-size:11px;color:var(--muted)}
.prog-bg{flex:1;height:4px;border-radius:2px;background:#332f3c;overflow:hidden}
.prog-fill{height:100%;width:0%;background:var(--red);transition:width .25s linear}
.now-right{display:flex;align-items:center;justify-content:flex-end;gap:10px}
input[type=range]{accent-color:var(--red);width:100px}
.hint-toast{position:fixed;top:74px;right:24px;background:var(--red);color:#fff;padding:10px 16px;
  border-radius:10px;font-size:13px;box-shadow:0 8px 24px rgba(0,0,0,.45);display:none;z-index:40}
</style>
</head>
<body>
<header>
  <div class="brand">
    <div class="logo">云</div>
    <div>
      <h1>GTA VI 网易云车载电台</h1>
      <small>独立运行（脱离 Kerosene）· 网页扫码登录并持久化保存 Cookie</small>
    </div>
  </div>
  <div class="pill"><span class="dot" id="carDot"></span><span id="gameRadio">未连接游戏 / 独立模式</span></div>
  <div class="account-bar">
    <img id="accAvatar" class="avatar" alt="">
    <span id="accName" style="font-size:13px;color:var(--muted)">未登录</span>
    <button id="btnLogout" class="small" style="display:none" onclick="doLogout()">退出登录</button>
  </div>
</header>

<div id="toast" class="hint-toast"></div>

<main>
  <div style="display:flex;flex-direction:column;gap:16px">
    <section class="card" id="loginCard">
      <h2>
        <span>网易云扫码登录</span>
        <button class="small" onclick="startQr()">刷新二维码</button>
      </h2>
      <div class="qr-box">
        <img id="qrImg" class="qr-img" alt="等待生成二维码">
        <div id="qrStatus" class="qr-status">正在获取二维码...</div>
        <div style="font-size:11px;color:var(--muted)">请使用手机 <b>网易云音乐 App</b> 扫一扫登录，Cookie 会自动保存到 H 盘</div>
        <button class="small" onclick="toggleCookieBox()">手动粘贴 Cookie 备用</button>
        <div class="cookie-area" id="cookieBox">
          <textarea id="cookieInput" rows="3" placeholder="粘贴 MUSIC_U=...; __csrf=..."></textarea>
          <button class="primary small" style="margin-top:6px;width:100%" onclick="saveManualCookie()">验证并保存 Cookie</button>
        </div>
      </div>
    </section>

    <section class="card">
      <h2><span>歌单 / 频道</span><span id="plCount" style="font-size:12px;color:var(--muted)"></span></h2>
      <div class="pl-list" id="plList"></div>
    </section>
  </div>

  <div style="display:flex;flex-direction:column;gap:16px">
    <section class="card">
      <div class="tabs">
        <div class="tab active" id="tabQueue" onclick="switchTab('queue')">当前播放队列</div>
        <div class="tab" id="tabSearch" onclick="switchTab('search')">在线搜歌</div>
        <div class="tab" id="tabSettings" onclick="switchTab('settings')">车载联动与卡片设置</div>
      </div>

      <div id="paneQueue">
        <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:10px">
          <span id="queueHeader" style="font-size:13px;color:var(--muted)">正在加载...</span>
          <span id="statusHint" style="font-size:12px;color:var(--red2)"></span>
        </div>
        <div class="tracks" id="trackList"></div>
      </div>

      <div id="paneSearch" style="display:none">
        <div class="search-row">
          <input type="text" id="searchInput" placeholder="输入歌名、歌手或专辑名，按回车搜索..." onkeydown="if(event.key==='Enter')doSearch()">
          <button class="primary" onclick="doSearch()">搜索</button>
        </div>
        <div class="tracks" id="searchList"></div>
      </div>

      <div id="paneSettings" style="display:none">
        <div class="cfg-grid">
          <div class="cfg-item">
            <label>启用车载电台联动</label>
            <select id="cfgEnabled" onchange="saveCfg()">
              <option value="1">开启</option><option value="0">关闭</option>
            </select>
          </div>
          <div class="cfg-item">
            <label>车内自动播放触发方式</label>
            <select id="cfgTrigger" onchange="saveCfg()">
              <option value="0">关闭游戏电台时播放</option>
              <option value="1">切到 ON DEMAND 频道时播放</option>
              <option value="2">进入任意载具即播放</option>
              <option value="3">仅手动控制</option>
            </select>
          </div>
          <div class="cfg-item">
            <label>下车 / 切回游戏电台自动暂停</label>
            <select id="cfgPauseExit" onchange="saveCfg()">
              <option value="1">开启</option><option value="0">关闭</option>
            </select>
          </div>
          <div class="cfg-item">
            <label>播放模式</label>
            <select id="cfgPlayMode" onchange="saveCfg()">
              <option value="0">列表循环</option>
              <option value="1">随机播放</option>
              <option value="2">单曲循环</option>
            </select>
          </div>
          <div class="cfg-item">
            <label>音频音质</label>
            <select id="cfgQuality" onchange="saveCfg()">
              <option value="0">标准音质 (128k MP3)</option>
              <option value="1">极高音质 (320k MP3)</option>
              <option value="2">无损音质 (FLAC，需黑胶 VIP)</option>
            </select>
          </div>
          <div class="cfg-item">
            <label>手柄车内快捷键</label>
            <select id="cfgPad" onchange="saveCfg()">
              <option value="1">按住右摇杆 + 十字键</option>
              <option value="2">A 播放暂停 / X 下一首</option>
              <option value="0">关闭</option>
            </select>
          </div>
          <div class="cfg-item">
            <label>游戏内歌曲悬浮卡片</label>
            <select id="cfgCardMode" onchange="saveCfg()">
              <option value="1">自动（上车/切歌时显示）</option>
              <option value="2">常驻显示</option>
              <option value="0">关闭</option>
            </select>
          </div>
          <div class="cfg-item">
            <label>卡片停靠位置</label>
            <select id="cfgCardPos" onchange="saveCfg()">
              <option value="0">右上角</option><option value="1">左上角</option><option value="2">顶部居中</option>
              <option value="3">右下角</option><option value="4">左下角</option><option value="5">底部居中</option>
            </select>
          </div>
          <div class="cfg-item">
            <label>卡片缩放比例 (<span id="cfgSizeVal">100%</span>)</label>
            <input type="range" id="cfgCardSize" min="50" max="200" step="10" value="100" oninput="document.getElementById('cfgSizeVal').textContent=this.value+'%'" onchange="saveCfg()">
          </div>
        </div>
        <p style="margin-top:14px;font-size:12px;color:var(--muted)">
          所有设置自动保存至 <code>Larp\mods\NetEaseRadio\config.ini</code>，游戏内按 <b>F5</b> 可随时呼出独立中文菜单。
        </p>
      </div>
    </section>
  </div>
</main>

<footer class="player-bar">
  <div class="now-left">
    <img id="nowCover" class="now-cover" src="" alt="" onerror="this.style.opacity=0.2">
    <div class="now-meta">
      <div class="now-title" id="nowTitle">暂未播放</div>
      <div class="now-artist" id="nowArtist">请选择歌单或搜索歌曲</div>
    </div>
  </div>
  <div class="now-mid">
    <div class="ctrl-btns">
      <button class="small" onclick="apiPost('/api/prev')">⏮ 上一首</button>
      <button class="play-btn" id="btnPlay" onclick="apiPost('/api/toggle')">▶</button>
      <button class="small" onclick="apiPost('/api/next')">下一首 ⏭</button>
    </div>
    <div class="prog-wrap">
      <span id="posTxt">0:00</span>
      <div class="prog-bg"><div class="prog-fill" id="progFill"></div></div>
      <span id="durTxt">0:00</span>
    </div>
  </div>
  <div class="now-right">
    <span style="font-size:12px;color:var(--muted)">音量</span>
    <input type="range" id="volRange" min="0" max="100" value="70" oninput="onVolInput(this.value)">
    <span id="volTxt" style="font-size:12px;width:36px">70%</span>
  </div>
</footer>

<script>
let qrKey = '', qrTimer = null, lastTrackId = -1, lastLoggedIn = null, cfgLoaded = false, volDebounce = null;
let lastQueueSig = '', lastPlSig = '';

function showToast(msg){
  const el = document.getElementById('toast');
  el.textContent = msg; el.style.display = 'block';
  clearTimeout(el._t); el._t = setTimeout(()=>{ el.style.display = 'none'; }, 3000);
}
function fmtMs(ms){
  if(!ms || ms < 0) return '0:00';
  const s = Math.floor(ms/1000), m = Math.floor(s/60), r = s%60;
  return m + ':' + (r < 10 ? '0'+r : r);
}
async function apiGet(u){ const r = await fetch(u); return r.json(); }
async function apiPost(u, obj){
  const r = await fetch(u, {method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify(obj||{})});
  const j = await r.json();
  setTimeout(refreshState, 250);
  return j;
}
function toggleCookieBox(){
  const b = document.getElementById('cookieBox');
  b.style.display = b.style.display === 'block' ? 'none' : 'block';
}
async function saveManualCookie(){
  const ck = document.getElementById('cookieInput').value.trim();
  if(!ck){ showToast('请先粘贴 Cookie'); return; }
  const r = await apiPost('/api/cookie', {cookie: ck});
  if(r.ok){ showToast('Cookie 验证并保存成功！'); document.getElementById('cookieBox').style.display='none'; loadPlaylists(); }
  else showToast(r.error || 'Cookie 无效');
}
async function doLogout(){
  await apiPost('/api/logout');
  showToast('已退出登录并清除本地 Cookie');
  lastLoggedIn = false;
  startQr();
  loadPlaylists();
}
async function startQr(){
  clearInterval(qrTimer);
  const st = document.getElementById('qrStatus');
  st.className = 'qr-status'; st.textContent = '正在请求网易云二维码...';
  try{
    const r = await apiGet('/api/qr/create');
    if(!r.ok){ st.textContent = r.error || '二维码获取失败'; return; }
    qrKey = r.key;
    document.getElementById('qrImg').src = '/api/qr/svg?text=' + encodeURIComponent(r.url) + '&t=' + Date.now();
    st.textContent = '等待手机网易云 App 扫码...';
    qrTimer = setInterval(pollQr, 1800);
  }catch(e){ st.textContent = '请求失败，请刷新重试'; }
}
async function pollQr(){
  if(!qrKey) return;
  try{
    const r = await apiGet('/api/qr/check?key=' + encodeURIComponent(qrKey));
    const st = document.getElementById('qrStatus');
    if(r.code === 801){ st.className='qr-status'; st.textContent='等待手机网易云 App 扫码...'; }
    else if(r.code === 802){ st.className='qr-status warn'; st.textContent='已扫码（'+(r.nickname||'')+'），请在手机点击确认登录'; }
    else if(r.code === 803){
      clearInterval(qrTimer); qrKey='';
      st.className='qr-status ok'; st.textContent='登录成功！Cookie 已保存，正在加载你的歌单...';
      showToast('扫码登录成功，Cookie 已永久保存！');
      setTimeout(()=>{ refreshState(); loadPlaylists(); }, 600);
    } else if(r.code === 800){
      clearInterval(qrTimer); qrKey='';
      st.className='qr-status warn'; st.textContent='二维码已过期，请点击「刷新二维码」';
    }
  }catch(e){}
}
function switchTab(name){
  ['queue','search','settings'].forEach(t=>{
    document.getElementById('pane'+t[0].toUpperCase()+t.slice(1)).style.display = t===name ? 'block' : 'none';
    document.getElementById('tab'+t[0].toUpperCase()+t.slice(1)).classList.toggle('active', t===name);
  });
}
async function loadPlaylists(){
  try{
    const pls = await apiGet('/api/playlists');
    const sig = JSON.stringify(pls.map(p=>p.id+p.name));
    if(sig === lastPlSig) return;
    lastPlSig = sig;
    document.getElementById('plCount').textContent = pls.length + ' 个';
    const box = document.getElementById('plList');
    box.innerHTML = '';
    pls.forEach(p=>{
      const d = document.createElement('div');
      d.className = 'pl-item';
      d.dataset.id = p.id;
      d.innerHTML = `<span style="overflow:hidden;text-overflow:ellipsis;white-space:nowrap">${esc(p.name)}</span><span class="cnt">${p.trackCount?p.trackCount+'首':''}</span>`;
      d.onclick = async ()=>{
        showToast('正在加载：' + p.name);
        await apiPost('/api/playlist/load', {id: p.id, play: true});
        switchTab('queue');
        setTimeout(loadQueue, 900);
      };
      box.appendChild(d);
    });
  }catch(e){}
}
async function loadQueue(){
  try{
    const q = await apiGet('/api/queue');
    const sig = q.currentIndex + ':' + q.tracks.map(t=>t.id).join(',');
    if(sig === lastQueueSig) return;
    lastQueueSig = sig;
    const box = document.getElementById('trackList');
    box.innerHTML = '';
    q.tracks.forEach((t, i)=>{
      const d = document.createElement('div');
      d.className = 'track' + (i === q.currentIndex ? ' active' : '');
      d.innerHTML = `<div class="idx">${i===q.currentIndex?'▶':(i+1)}</div><div class="t-name">${esc(t.title)}</div><div class="t-art">${esc(t.artist)}</div><div class="t-dur">${fmtMs(t.durationMs)}</div>`;
      d.onclick = ()=>apiPost('/api/track/select', {index: i});
      box.appendChild(d);
    });
  }catch(e){}
}
async function doSearch(){
  const q = document.getElementById('searchInput').value.trim();
  if(!q) return;
  const box = document.getElementById('searchList');
  box.innerHTML = '<div style="padding:14px;color:var(--muted)">正在搜索...</div>';
  const r = await apiGet('/api/search?q=' + encodeURIComponent(q));
  box.innerHTML = '';
  if(!r.tracks || !r.tracks.length){ box.innerHTML = '<div style="padding:14px;color:var(--muted)">未找到匹配歌曲</div>'; return; }
  r.tracks.forEach((t, i)=>{
    const d = document.createElement('div');
    d.className = 'track';
    d.innerHTML = `<div class="idx">${i+1}</div><div class="t-name">${esc(t.title)}</div><div class="t-art">${esc(t.artist)}</div><div class="t-dur">${fmtMs(t.durationMs)}</div>`;
    d.onclick = async ()=>{
      showToast('正在播放：' + t.title);
      await apiPost('/api/track/play', t);
      switchTab('queue');
      setTimeout(loadQueue, 700);
    };
    box.appendChild(d);
  });
}
function onVolInput(v){
  document.getElementById('volTxt').textContent = v + '%';
  clearTimeout(volDebounce);
  volDebounce = setTimeout(()=>apiPost('/api/volume', {volume: parseInt(v,10)}), 120);
}
async function saveCfg(){
  const cfg = {
    enabled: document.getElementById('cfgEnabled').value === '1',
    triggerMode: parseInt(document.getElementById('cfgTrigger').value,10),
    pauseOnExit: document.getElementById('cfgPauseExit').value === '1',
    playMode: parseInt(document.getElementById('cfgPlayMode').value,10),
    quality: parseInt(document.getElementById('cfgQuality').value,10),
    padMode: parseInt(document.getElementById('cfgPad').value,10),
    cardMode: parseInt(document.getElementById('cfgCardMode').value,10),
    cardPos: parseInt(document.getElementById('cfgCardPos').value,10),
    cardSize: parseInt(document.getElementById('cfgCardSize').value,10),
  };
  await apiPost('/api/config', cfg);
  showToast('设置已保存并同步到游戏');
}
function esc(s){ return String(s||'').replace(/[&<>"']/g, c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c])); }
async function refreshState(){
  try{
    const s = await apiGet('/api/state');
    // Account
    const acc = s.account || {};
    document.getElementById('loginCard').style.display = acc.loggedIn ? 'none' : 'block';
    document.getElementById('btnLogout').style.display = acc.loggedIn ? 'inline-block' : 'none';
    const av = document.getElementById('accAvatar');
    if(acc.loggedIn && acc.avatarUrl){ av.src = acc.avatarUrl; av.style.display='block'; } else av.style.display='none';
    document.getElementById('accName').textContent = acc.loggedIn ? (acc.nickname + (acc.vipType>0?' [VIP]':'')) : '未登录（游客试听）';
    if(lastLoggedIn !== acc.loggedIn){
      lastLoggedIn = acc.loggedIn;
      if(!acc.loggedIn) startQr();
      else { clearInterval(qrTimer); qrKey=''; }
      loadPlaylists();
    }
    // Car status
    document.getElementById('carDot').className = 'dot ' + (s.inCar ? 'on' : '');
    document.getElementById('gameRadio').textContent = s.gameRadioText || '独立控制台模式';
    // Track & player bar
    document.getElementById('statusHint').textContent = s.statusHint || '';
    document.getElementById('queueHeader').textContent = (s.currentPlaylistName || '未加载歌单') + ' · 共 ' + (s.queueSize||0) + ' 首';
    document.getElementById('btnPlay').textContent = s.playing ? '⏸' : '▶';
    if(s.hasTrack && s.currentTrack){
      document.getElementById('nowTitle').textContent = s.currentTrack.title || '未知曲目';
      document.getElementById('nowArtist').textContent = s.currentTrack.artist || '未知歌手';
      if(s.currentTrack.id !== lastTrackId){
        lastTrackId = s.currentTrack.id;
        const cov = document.getElementById('nowCover');
        cov.style.opacity = 1;
        cov.src = s.currentTrack.coverUrl ? (s.currentTrack.coverUrl + '?param=120y120') : ('/api/cover?t=' + Date.now());
        loadQueue();
      }
    }
    const pct = s.durMs > 0 ? Math.min(100, Math.max(0, (s.posMs / s.durMs)*100)) : 0;
    document.getElementById('progFill').style.width = pct.toFixed(1) + '%';
    document.getElementById('posTxt').textContent = fmtMs(s.posMs);
    document.getElementById('durTxt').textContent = fmtMs(s.durMs);
    // Highlight active playlist
    document.querySelectorAll('.pl-item').forEach(el=>el.classList.toggle('active', el.dataset.id === s.currentPlaylistId));
    // Sync config once / volume
    if(s.config){
      if(!cfgLoaded){
        cfgLoaded = true;
        document.getElementById('cfgEnabled').value = s.config.enabled ? '1' : '0';
        document.getElementById('cfgTrigger').value = String(s.config.triggerMode);
        document.getElementById('cfgPauseExit').value = s.config.pauseOnExit ? '1' : '0';
        document.getElementById('cfgPlayMode').value = String(s.config.playMode);
        document.getElementById('cfgQuality').value = String(s.config.quality);
        document.getElementById('cfgPad').value = String(s.config.padMode);
        document.getElementById('cfgCardMode').value = String(s.config.cardMode);
        document.getElementById('cfgCardPos').value = String(s.config.cardPos);
        document.getElementById('cfgCardSize').value = String(s.config.cardSize);
        document.getElementById('cfgSizeVal').textContent = s.config.cardSize + '%';
      }
      if(document.activeElement !== document.getElementById('volRange')){
        document.getElementById('volRange').value = s.config.volume;
        document.getElementById('volTxt').textContent = s.config.volume + '%';
      }
    }
  }catch(e){}
}
refreshState(); loadPlaylists(); loadQueue();
setInterval(refreshState, 1000);
setInterval(loadQueue, 4000);
</script>
</body>
</html>
)HTML";

}  // namespace radio
