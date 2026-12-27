#pragma once
#include <pgmspace.h>

static const char INDEX_HTML[] PROGMEM = R"APRS_EOF(
<!DOCTYPE html>
<html lang="tr">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>TA1XC APRS Kontrol Paneli</title>
<link rel="stylesheet" href="https://unpkg.com/leaflet@1.9.4/dist/leaflet.css">
<style>
:root{
  --bg:#0d1520;--card:#142233;--card2:#1a2c42;--border:#294361;
  --text:#e6eef8;--muted:#9cb3cb;--accent:#19b5a6;--accent2:#e59a3c;
  --ok:#27b67c;--err:#e05a5a;
}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--text)}
header{background:var(--card);border-bottom:1px solid var(--border);padding:14px 18px;display:flex;flex-wrap:wrap;gap:10px;align-items:center;justify-content:space-between}
.brand{font-weight:700;font-size:1.1rem;letter-spacing:.3px}
.pill{background:var(--card2);border:1px solid var(--border);padding:6px 12px;border-radius:999px;font-size:.85rem;color:var(--accent)}
.wrap{max-width:1180px;margin:0 auto;padding:16px;display:grid;grid-template-columns:1fr;gap:16px}
@media(min-width:920px){.wrap{grid-template-columns:1.15fr .85fr}}
.card{background:var(--card);border:1px solid var(--border);border-radius:14px;padding:16px}
h2{margin:0 0 12px;font-size:1rem;color:var(--accent2)}
.grid2{display:grid;grid-template-columns:1fr;gap:10px}
@media(min-width:560px){.grid2{grid-template-columns:1fr 1fr}}
label{display:block;font-size:.82rem;color:var(--muted);margin-bottom:4px}
input,select{width:100%;padding:10px 12px;border-radius:10px;border:1px solid var(--border);background:var(--card2);color:var(--text);font-size:.95rem}
.row{display:flex;flex-wrap:wrap;gap:10px;margin-top:12px;align-items:center}
button,.link-btn{cursor:pointer;border:none;border-radius:10px;padding:10px 15px;font-weight:600;font-size:.9rem;transition:.15s;text-decoration:none;display:inline-flex;align-items:center;gap:6px}
.btn-primary{background:var(--accent);color:#08161a}
.btn-warn{background:var(--accent2);color:#1b1206}
.btn-ghost,.link-btn{background:var(--card2);color:var(--text);border:1px solid var(--border)}
#map{height:320px;border-radius:12px;border:1px solid var(--border);overflow:hidden}
.kv{display:grid;grid-template-columns:130px 1fr;gap:6px 10px;font-size:.88rem;margin-top:8px}
.kv div:nth-child(odd){color:var(--muted)}
.mono{font-family:ui-monospace,Consolas,monospace;word-break:break-all;font-size:.82rem}
.toast{margin-top:10px;padding:10px 12px;border-radius:10px;font-size:.88rem;display:none}
.toast.ok{display:block;background:#13382c;border:1px solid var(--ok);color:#9bf2cf}
.toast.err{display:block;background:#3b191f;border:1px solid var(--err);color:#ffc0c0}
.tbl-wrap{overflow:auto;max-height:280px;border:1px solid var(--border);border-radius:10px;margin-top:10px}
table{width:100%;border-collapse:collapse;font-size:.85rem}
th,td{padding:8px 10px;border-bottom:1px solid var(--border);text-align:left;vertical-align:top}
th{background:var(--card2);color:var(--muted);position:sticky;top:0}
.badge{padding:2px 7px;border-radius:999px;font-size:.75rem;font-weight:700}
.badge.in{background:#123c42;color:#6ef0df}
.badge.out{background:#473114;color:#ffd08a}
</style>
</head>
<body>
<header>
  <div class="brand">ESP32-C6 APRS-IS Kontrol Paneli</div>
  <div class="pill" id="hdrStation">Yukleniyor...</div>
</header>

<div class="wrap">
  <div style="display:flex;flex-direction:column;gap:16px">
    <div class="card">
      <h2>Harita ve Konum Secimi</h2>
      <div id="map"></div>
      <div class="row">
        <button id="btnSendNow" class="btn-primary" type="button">Simdi Konum Gonder</button>
        <button id="btnCenter" class="btn-ghost" type="button">Konuma Ortala</button>
      </div>
      <div class="kv">
        <div>Durum</div><div id="stStatus">-</div>
        <div>Kalan Sure</div><div id="stCountdown">-</div>
        <div>WiFi IP</div><div id="stIp" class="mono">-</div>
        <div>Son Paket</div><div id="stPacket" class="mono">-</div>
        <div>Sunucu Yaniti</div><div id="stResp" class="mono">-</div>
      </div>
    </div>

    <div class="card">
      <h2>APRS Mesaj Gonder</h2>
      <div class="grid2">
        <div>
          <label for="msgTarget">Hedef Cagri Isareti (SSID dahil)</label>
          <input id="msgTarget" placeholder="Ornek: TA1XC-1 veya TB2ABC">
        </div>
        <div>
          <label for="msgText">Mesaj (en fazla 67 karakter)</label>
          <input id="msgText" maxlength="67" placeholder="Kisa APRS mesaji...">
        </div>
      </div>
      <div class="row">
        <button id="btnSendMsg" class="btn-warn" type="button">Mesaji Gonder</button>
        <a id="aprsFiLink" class="link-btn" href="https://aprs.fi/?c=message&call=TA1XC-6" target="_blank" rel="noopener">aprs.fi Mesaj Gecmisi</a>
      </div>
      <div id="msgToast" class="toast"></div>

      <div class="tbl-wrap">
        <table id="msgTable">
          <thead>
            <tr><th>Yon</th><th>Kimden</th><th>Kime</th><th>Mesaj</th><th>Sure</th></tr>
          </thead>
          <tbody></tbody>
        </table>
      </div>
    </div>
  </div>

  <div class="card">
    <h2>Istasyon, Wi-Fi ve APRS Ayarlari</h2>
    <div class="grid2">
      <div><label for="callsign">Cagri Isareti</label><input id="callsign"></div>
      <div><label for="ssid">SSID (bos veya -6)</label><input id="ssid"></div>
      <div><label for="aprsPass">APRS Passcode</label><input id="aprsPass" type="password" placeholder="Degistirmeyecekseniz bos birakin"></div>
      <div><label for="delaySec">Gonderim Araligi (sn)</label><input id="delaySec" type="number" min="60" max="86400"></div>
      <div><label for="server">APRS Sunucu</label><input id="server"></div>
      <div><label for="port">Port</label><input id="port" type="number" min="1" max="65535"></div>
      <div><label for="lat">Enlem (DDMM.MMN)</label><input id="lat"></div>
      <div><label for="lon">Boylam (DDDMM.MME)</label><input id="lon"></div>
      <div><label for="symPri">Birincil Sembol</label><input id="symPri" maxlength="1"></div>
      <div><label for="symSec">Ikincil Sembol</label><input id="symSec" maxlength="1"></div>
      <div><label for="wifiSsid">Wi-Fi Adi (SSID)</label><input id="wifiSsid"></div>
      <div><label for="wifiPass">Wi-Fi Sifre</label><input id="wifiPass" type="password" placeholder="Degistirmeyecekseniz bos birakin"></div>
    </div>
    <div style="margin-top:10px">
      <label for="comment">Aciklama / Yorum</label>
      <input id="comment" maxlength="80">
    </div>
    <div class="row">
      <button id="btnSaveCfg" class="btn-primary" type="button">Ayarlari Kaydet</button>
    </div>
    <div id="cfgToast" class="toast"></div>
  </div>
</div>

<script src="https://unpkg.com/leaflet@1.9.4/dist/leaflet.js"></script>
<script>
let map = null, marker = null, curLat = 41.1607, curLon = 27.8010;

function showToast(el, ok, msg){
  if(!el) return;
  el.className = 'toast ' + (ok ? 'ok' : 'err');
  el.textContent = msg;
}

function aprsToDeg(val, isLat){
  if(!val || val.length < 6) return null;
  const hemi = val.slice(-1).toUpperCase();
  const num = val.slice(0, -1);
  const dLen = isLat ? 2 : 3;
  const deg = parseFloat(num.slice(0, dLen));
  const min = parseFloat(num.slice(dLen));
  if(isNaN(deg) || isNaN(min)) return null;
  let r = deg + min / 60;
  if(hemi === 'S' || hemi === 'W') r = -r;
  return r;
}

function degToAprs(deg, isLat){
  const hemi = isLat ? (deg >= 0 ? 'N' : 'S') : (deg >= 0 ? 'E' : 'W');
  const abs = Math.abs(deg);
  const d = Math.floor(abs);
  const m = (abs - d) * 60;
  const dStr = String(d).padStart(isLat ? 2 : 3, '0');
  const mStr = m.toFixed(2).padStart(5, '0');
  return dStr + mStr + hemi;
}

function setPosition(lat, lng, pan){
  curLat = lat; curLon = lng;
  if(marker) marker.setLatLng([curLat, curLon]);
  if(map && pan) map.setView([curLat, curLon], map.getZoom() || 13);
  const latEl = document.getElementById('lat');
  const lonEl = document.getElementById('lon');
  if(latEl) latEl.value = degToAprs(curLat, true);
  if(lonEl) lonEl.value = degToAprs(curLon, false);
}

function syncMarkerFromInputs(){
  const la = aprsToDeg(document.getElementById('lat').value.trim(), true);
  const lo = aprsToDeg(document.getElementById('lon').value.trim(), false);
  if(la !== null && lo !== null){
    curLat = la; curLon = lo;
    if(marker) marker.setLatLng([curLat, curLon]);
    if(map) map.setView([curLat, curLon], map.getZoom() || 13);
  }
}

function initMap(){
  if(map || typeof L === 'undefined') return;
  try{
    map = L.map('map').setView([curLat, curLon], 13);
    L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png', {maxZoom:19, attribution:'OSM'}).addTo(map);
    marker = L.marker([curLat, curLon], {draggable:true}).addTo(map);
    map.on('click', function(e){ setPosition(e.latlng.lat, e.latlng.lng, false); });
    marker.on('dragend', function(e){
      const p = e.target.getLatLng();
      setPosition(p.lat, p.lng, false);
    });
  }catch(_){}
}

function centerMap(){
  if(map) map.setView([curLat, curLon], 14);
}

async function loadConfig(){
  try{
    const r = await fetch('/api/config', {cache:'no-store'});
    if(!r.ok) return;
    const d = await r.json();
    const station = (d.callsign || '') + (d.ssid || '');
    const hdr = document.getElementById('hdrStation');
    if(hdr) hdr.textContent = station + ' | ' + d.server + ':' + d.port;
    const link = document.getElementById('aprsFiLink');
    if(link) link.href = 'https://aprs.fi/?c=message&call=' + encodeURIComponent(station);
    for(const k of ['callsign','ssid','delaySec','server','port','lat','lon','symPri','symSec','wifiSsid','comment']){
      const el = document.getElementById(k);
      if(el && d[k] !== undefined) el.value = d[k];
    }
    const la = aprsToDeg(d.lat, true), lo = aprsToDeg(d.lon, false);
    if(la !== null && lo !== null){
      curLat = la; curLon = lo;
      initMap();
      if(marker) marker.setLatLng([curLat, curLon]);
      if(map) map.setView([curLat, curLon], 13);
    }
  }catch(_){}
}

async function saveCfg(){
  const portNum = Number(document.getElementById('port').value);
  const delayNum = Number(document.getElementById('delaySec').value);
  const payload = {
    callsign: document.getElementById('callsign').value,
    ssid: document.getElementById('ssid').value,
    aprsPass: document.getElementById('aprsPass').value,
    delaySec: Number.isFinite(delayNum) ? delayNum : 600,
    server: document.getElementById('server').value,
    port: Number.isFinite(portNum) ? portNum : 0,
    lat: document.getElementById('lat').value,
    lon: document.getElementById('lon').value,
    symPri: document.getElementById('symPri').value,
    symSec: document.getElementById('symSec').value,
    wifiSsid: document.getElementById('wifiSsid').value,
    wifiPass: document.getElementById('wifiPass').value,
    comment: document.getElementById('comment').value
  };
  try{
    const r = await fetch('/api/config', {
      method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify(payload)
    });
    const d = await r.json();
    showToast(document.getElementById('cfgToast'), r.ok, d.message || (r.ok ? 'Kaydedildi' : 'Hata'));
    document.getElementById('aprsPass').value = '';
    document.getElementById('wifiPass').value = '';
    loadConfig();
    pollMessages();
  }catch(_){
    showToast(document.getElementById('cfgToast'), false, 'Baglanti hatasi');
  }
}

async function sendNow(){
  try{
    const r = await fetch('/api/beacon', {method:'POST'});
    const d = await r.json();
    showToast(document.getElementById('cfgToast'), r.ok, d.message);
    pollStatus();
    pollMessages();
  }catch(_){
    showToast(document.getElementById('cfgToast'), false, 'Gonderim hatasi');
  }
}

async function sendMsg(){
  try{
    const r = await fetch('/api/message', {
      method:'POST',
      headers:{'Content-Type':'application/json'},
      body:JSON.stringify({
        target: document.getElementById('msgTarget').value,
        text: document.getElementById('msgText').value
      })
    });
    const d = await r.json();
    showToast(document.getElementById('msgToast'), r.ok, d.message);
    if(r.ok) document.getElementById('msgText').value = '';
    pollStatus();
    pollMessages();
  }catch(_){
    showToast(document.getElementById('msgToast'), false, 'Mesaj gonderilemedi');
  }
}

function fmtAgo(sec){
  if(sec < 60) return sec + ' sn';
  const m = Math.floor(sec / 60);
  if(m < 60) return m + ' dk';
  return Math.floor(m / 60) + ' sa';
}

async function pollMessages(){
  try{
    const r = await fetch('/api/messages', {cache:'no-store'});
    if(!r.ok) return;
    const d = await r.json();
    if(d.aprsFiUrl) document.getElementById('aprsFiLink').href = d.aprsFiUrl;
    const tb = document.querySelector('#msgTable tbody');
    const items = d.items || [];
    if(items.length === 0){
      tb.innerHTML = '<tr><td colspan="5" style="color:var(--muted)">Henuz mesaj kaydi yok. Tam gecmis icin aprs.fi baglantisini kullanin.</td></tr>';
      return;
    }
    tb.innerHTML = items.map(function(m){
      const cls = m.dir === 'IN' ? 'in' : 'out';
      return '<tr><td><span class="badge ' + cls + '">' + m.dir + '</span></td>' +
             '<td class="mono">' + m.from + '</td>' +
             '<td class="mono">' + m.to + '</td>' +
             '<td>' + m.text + '</td>' +
             '<td>' + fmtAgo(m.agoSec) + '</td></tr>';
    }).join('');
  }catch(_){}
}

async function pollStatus(){
  try{
    const r = await fetch('/api/status', {cache:'no-store'});
    if(!r.ok) return;
    const d = await r.json();
    document.getElementById('stStatus').textContent = d.status;
    const m = Math.floor(d.remainingSec / 60), s = d.remainingSec % 60;
    document.getElementById('stCountdown').textContent = String(m).padStart(2,'0') + ':' + String(s).padStart(2,'0');
    document.getElementById('stIp').textContent = d.ip;
    document.getElementById('stPacket').textContent = d.lastPacket;
    document.getElementById('stResp').textContent = d.lastResp;
  }catch(_){}
}

document.addEventListener('DOMContentLoaded', function(){
  document.getElementById('btnSendNow').addEventListener('click', sendNow);
  document.getElementById('btnCenter').addEventListener('click', centerMap);
  document.getElementById('btnSendMsg').addEventListener('click', sendMsg);
  document.getElementById('btnSaveCfg').addEventListener('click', saveCfg);
  document.getElementById('lat').addEventListener('change', syncMarkerFromInputs);
  document.getElementById('lon').addEventListener('change', syncMarkerFromInputs);

  initMap();
  loadConfig();
  pollStatus();
  pollMessages();
  setInterval(pollStatus, 2000);
  setInterval(pollMessages, 5000);
});
</script>
</body>
</html>
)APRS_EOF";
