#include "WifiWebService.h"

#include <cctype>
#include <cstring>
#include <memory>
#include <new>

namespace {
constexpr uint32_t STATION_TIMEOUT_MS = 15000;
constexpr uint32_t STATION_RETRY_MS = 30000;

const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en" id="htmlRoot"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Portable LoRaWAN Terminal</title><style>
:root{color-scheme:dark;font:15px system-ui;--bg:#0b1220;--card:#162235;--a:#24c8b1;--b:#4f7cff;--muted:#98a7bc}*{box-sizing:border-box}body{margin:0;background:var(--bg);color:#fff}main{max-width:920px;margin:auto;padding:16px}h1{font-size:22px}h2{font-size:17px;margin-top:0}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(290px,1fr));gap:12px}.card{background:var(--card);padding:14px;border-radius:12px;margin-bottom:12px}label{display:block;color:var(--muted);margin:8px 0 3px}input,select,textarea,button{width:100%;padding:9px;border:1px solid #33445e;border-radius:8px;background:#0f1929;color:#fff}textarea{min-height:72px}button{background:var(--b);border:0;font-weight:700;margin-top:10px;cursor:pointer}.alt{background:#31425d}.row{display:flex;gap:8px}.row>*{flex:1}.status{color:var(--a);white-space:pre-wrap}table{width:100%;border-collapse:collapse;font-size:13px}td,th{padding:6px;text-align:left;border-bottom:1px solid #2b3b53;word-break:break-word}.msg{position:sticky;top:0;background:#18263b;padding:8px;border-radius:8px;display:none}small{color:var(--muted)}.txgrid{display:grid;grid-template-columns:repeat(2,1fr);gap:8px}.txitem{display:flex;gap:5px}.txitem button:first-child{flex:1}.txitem .edit{width:auto;background:#31425d}.hdr{display:flex;justify-content:space-between;align-items:center;gap:12px;margin-bottom:12px}.hdr h1{margin:0}.hdr select{width:auto}</style></head>
<body><main><div class="hdr"><h1>Portable LoRaWAN Terminal</h1><select id="lang" onchange="setLang(this.value)"><option value="en">EN</option><option value="de">DE</option></select></div><div id="msg" class="msg"></div><div class="grid">
<section class="card"><h2>Status</h2><div id="status" class="status" data-i18n="loading">Loading...</div><div class="row"><button onclick="join(1)">Join</button><button class="alt" onclick="join(0)" data-i18n="disconnect">Disconnect</button></div></section>
<section class="card"><h2 data-i18n="sendUplink">Send uplink</h2><label>Payload</label><textarea id="payload"></textarea><div class="row"><div><label data-i18n="format">Format</label><select id="format"><option value="ascii">ASCII</option><option value="hex">HEX</option></select></div><div><label>Port</label><input id="port" type="number" min="1" max="223" value="1"></div></div><label><input id="confirmed" type="checkbox" style="width:auto"> <span data-i18n="confirmed">Confirmed</span></label><button onclick="tx()" data-i18n="send">Send</button></section>
</div><section class="card"><h2 data-i18n="messages">Messages</h2><div style="overflow:auto"><table><thead><tr><th data-i18n="thTime">Time</th><th data-i18n="thDir">Direction</th><th>Port</th><th data-i18n="thData">Data</th><th data-i18n="thResult">Result</th></tr></thead><tbody id="log"></tbody></table></div></section>
<section class="card"><h2>TX Board</h2><div id="txBoard" class="txgrid"></div><h2 style="margin-top:18px" data-i18n="editButton">Edit button</h2><input id="txIndex" type="hidden" value="-1"><div class="row"><div><label data-i18n="name">Name</label><input id="txName" maxlength="16"></div><div><label>FPort</label><input id="txPort" type="number" min="1" max="223" value="1"></div></div><label data-i18n="value">Value</label><input id="txValue" maxlength="64"><div class="row"><div><label data-i18n="format">Format</label><select id="txFormat"><option value="ascii">ASCII</option><option value="hex">HEX</option></select></div><div><label data-i18n="color">Color</label><select id="txColor"><option value="4F7CFF" data-i18n="colBlue">Blue</option><option value="168C78" data-i18n="colGreen">Green</option><option value="C74352" data-i18n="colRed">Red</option><option value="8056C7" data-i18n="colPurple">Purple</option><option value="B86717" data-i18n="colOrange">Orange</option><option value="526078" data-i18n="colGray">Gray</option></select></div></div><label><input id="txConfirmed" type="checkbox" style="width:auto"> <span data-i18n="confirmedUplink">Confirmed uplink</span></label><div class="row"><button onclick="saveBoard()" data-i18n="save">Save</button><button class="alt" onclick="deleteBoard()" data-i18n="delete">Delete</button><button class="alt" onclick="editBoard(-1)" data-i18n="new">New</button></div></section>
<div class="grid"><section class="card"><h2 data-i18n="gpsTracker">GPS tracker</h2><div id="gps" class="status" data-i18n="waitingGps">Waiting for GPS...</div><label><input id="trackerEnabled" type="checkbox" style="width:auto"> <span data-i18n="sendPeriodic">Send position periodically</span></label><div class="row"><div><label data-i18n="interval">Interval</label><select id="trackerInterval"><option value="5">5 min</option><option value="15">15 min</option><option value="30">30 min</option><option value="60">60 min</option><option value="180">3 h</option><option value="360">6 h</option><option value="1440">24 h</option></select></div><div><label>FPort</label><input id="trackerPort" type="number" min="1" max="223"></div></div><button onclick="saveTracker()" data-i18n="saveTracker">Save tracker</button><small data-i18n="trackerHint">Only with a current GPS fix and an active LoRaWAN session.</small></section>
<section class="card"><h2 data-i18n="lorawanConfig">LoRaWAN configuration</h2><label data-i18n="profile">Profile</label><select id="loraProfile" onchange="loadLoraProfile()"></select><label data-i18n="profileName">Profile name</label><input id="loraName" maxlength="16"><label>DevEUI</label><input id="devEui" maxlength="23"><label>JoinEUI / AppEUI</label><input id="joinEui" maxlength="23"><label>AppKey</label><input id="appKey" maxlength="47" type="password"><button type="button" class="alt" onclick="revealKey()" data-i18n="showKey">Show AppKey</button><label><input id="adr" type="checkbox" style="width:auto"> ADR</label><button onclick="saveLora()" data-i18n="saveActivate">Save & activate</button><small data-i18n="loraHint">The AppKey is never shown for security; leave empty to keep the stored one. Saving activates the profile.</small></section>
<section class="card"><h2 data-i18n="wifi">Wi-Fi</h2><label data-i18n="mode">Mode</label><select id="wifiMode" onchange="wifiFields()"><option value="0" data-i18n="off">Off</option><option value="1">Access Point</option><option value="2">Station</option></select><label data-i18n="stationProfile">Station profile</label><select id="profile" onchange="loadProfile()"></select><label data-i18n="profileSsid">Profile SSID</label><input id="ssid" maxlength="32" list="ssidList"><datalist id="ssidList"></datalist><button type="button" class="alt" onclick="scanWifi()" data-i18n="scan">Scan networks</button><label data-i18n="profilePassword">Profile password</label><input id="wifiPassword" maxlength="64" type="password" data-i18n-ph="unchanged"><label data-i18n="apSsid">AP SSID</label><input id="apSsid" maxlength="32"><label data-i18n="apPassword">AP password</label><input id="apPassword" maxlength="64" type="password" data-i18n-ph="unchanged"><label data-i18n="webPassword">Web password for admin</label><input id="webPassword" maxlength="32" type="password" data-i18n-ph="unchanged"><button onclick="saveWifi()" data-i18n="saveApply">Save & apply</button><small data-i18n="wifiHint">Station: after 15 seconds without a connection the AP is additionally started.</small></section></div>
</main><script>
let cfg={profiles:[]}; const $=id=>document.getElementById(id);const esc=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));async function api(url,opt){let r=await fetch(url,opt);let j=await r.json();if(!r.ok)throw Error(j.error||r.statusText);return j}function notice(s,bad=false){let m=$('msg');m.textContent=s;m.style.display='block';m.style.color=bad?'#f05d6c':'#24c8b1';setTimeout(()=>m.style.display='none',4000)}
const I18N={en:{loading:'Loading...',disconnect:'Disconnect',sendUplink:'Send uplink',format:'Format',confirmed:'Confirmed',send:'Send',messages:'Messages',thTime:'Time',thDir:'Direction',thData:'Data',thResult:'Result',editButton:'Edit button',name:'Name',value:'Value',color:'Color',colBlue:'Blue',colGreen:'Green',colRed:'Red',colPurple:'Purple',colOrange:'Orange',colGray:'Gray',confirmedUplink:'Confirmed uplink',save:'Save',delete:'Delete',new:'New',gpsTracker:'GPS tracker',waitingGps:'Waiting for GPS...',sendPeriodic:'Send position periodically',interval:'Interval',saveTracker:'Save tracker',trackerHint:'Only with a current GPS fix and an active LoRaWAN session.',lorawanConfig:'LoRaWAN configuration',profile:'Profile',profileName:'Profile name',showKey:'Show AppKey',saveActivate:'Save & activate',loraHint:'The AppKey is never shown for security; leave empty to keep the stored one. Saving activates the profile.',wifi:'Wi-Fi',mode:'Mode',off:'Off',stationProfile:'Station profile',profileSsid:'Profile SSID',profilePassword:'Profile password',apSsid:'AP SSID',apPassword:'AP password',webPassword:'Web password for admin',saveApply:'Save & apply',wifiHint:'Station: after 15 seconds without a connection the AP is additionally started.',unchanged:'empty = unchanged',gpsFixPresent:'GPS fix acquired',noUartData:'No UART data',nmeaStalled:'NMEA stream stalled',nmeaChecksum:'NMEA checksum errors',noSats:'No satellites detected',searching:'Searching for GPS fix (%d satellites)',bytes:'bytes',bad:'bad',fixSentences:'Fix sentences',lastData:'Last data',fixAge:'Fix age',joined:'joined',notJoined:'not joined',joining:'joining',saved:'Saved',savedWifiRestart:'Saved. Wi-Fi is restarting.',selectFirst:'Select a button first',keyStored:'stored - leave empty to keep',keyNotSet:'not set',scan:'Scan networks',scanning:'Scanning...',scanDone:'%d networks found',scanNone:'No networks found',scanTimeout:'Scan timed out',gpsOff:'GPS off (power saving)'},
de:{loading:'Lädt...',disconnect:'Trennen',sendUplink:'Uplink senden',format:'Format',confirmed:'Confirmed',send:'Senden',messages:'Nachrichten',thTime:'Zeit',thDir:'Richtung',thData:'Daten',thResult:'Ergebnis',editButton:'Button bearbeiten',name:'Name',value:'Value',color:'Farbe',colBlue:'Blau',colGreen:'Grün',colRed:'Rot',colPurple:'Violett',colOrange:'Orange',colGray:'Grau',confirmedUplink:'Confirmed Uplink',save:'Speichern',delete:'Löschen',new:'Neu',gpsTracker:'GPS-Tracker',waitingGps:'Warte auf GPS...',sendPeriodic:'Position periodisch senden',interval:'Intervall',saveTracker:'Tracker speichern',trackerHint:'Nur mit aktuellem GPS-Fix und aktiver LoRaWAN-Session.',lorawanConfig:'LoRaWAN-Konfiguration',profile:'Profil',profileName:'Profilname',showKey:'AppKey anzeigen',saveActivate:'Speichern & aktivieren',loraHint:'Der AppKey wird aus Sicherheitsgründen nie angezeigt; leer lassen behält den gespeicherten. Speichern aktiviert das Profil.',wifi:'WLAN',mode:'Modus',off:'Aus',stationProfile:'Stationsprofil',profileSsid:'SSID des Profils',profilePassword:'Passwort des Profils',apSsid:'AP-SSID',apPassword:'AP-Passwort',webPassword:'Web-Passwort für admin',saveApply:'Speichern & anwenden',wifiHint:'Station: Nach 15 Sekunden ohne Verbindung wird zusätzlich der AP gestartet.',unchanged:'leer = unverändert',gpsFixPresent:'GPS-Fix vorhanden',noUartData:'Keine UART-Daten',nmeaStalled:'NMEA-Datenstrom angehalten',nmeaChecksum:'NMEA-Prüfsummenfehler',noSats:'Keine Satelliten erkannt',searching:'Suche GPS-Fix (%d Satelliten)',bytes:'Bytes',bad:'fehlerhaft',fixSentences:'Fix-Sätze',lastData:'Letzte Daten',fixAge:'Fix-Alter',joined:'verbunden',notJoined:'nicht verbunden',joining:'verbinde',saved:'Gespeichert',savedWifiRestart:'Gespeichert. WLAN wird neu gestartet.',selectFirst:'Zuerst einen Button auswählen',keyStored:'gespeichert – leer lassen behält ihn',keyNotSet:'nicht gesetzt',scan:'Netze suchen',scanning:'Suche...',scanDone:'%d Netze gefunden',scanNone:'Keine Netze gefunden',scanTimeout:'Suche abgebrochen',gpsOff:'GPS aus (Energiesparen)'}};
let lang=localStorage.getItem('lang')||((navigator.language||'').toLowerCase().startsWith('de')?'de':'en');
function t(k){return (I18N[lang]&&I18N[lang][k])||I18N.en[k]||k}
function applyLang(){document.documentElement.setAttribute('lang',lang);$('lang').value=lang;document.querySelectorAll('[data-i18n]').forEach(e=>{e.textContent=t(e.getAttribute('data-i18n'))});document.querySelectorAll('[data-i18n-ph]').forEach(e=>{e.placeholder=t(e.getAttribute('data-i18n-ph'))})}
function setLang(l){lang=l;localStorage.setItem('lang',l);applyLang();load();refresh()}
function gpsText(s){
 let state=s.gpsEnabled===false?t('gpsOff'):s.gpsFix?t('gpsFixPresent'):!s.gpsData?t('noUartData'):s.gpsLastDataAge!==null&&s.gpsLastDataAge>3000?t('nmeaStalled'):s.gpsPassed===0&&s.gpsFailed>0?t('nmeaChecksum'):s.satellites===0?t('noSats'):t('searching').replace('%d',s.satellites);
 let lines=[state];
 if(s.gpsFix)lines.push(`${s.latitude.toFixed(6)}, ${s.longitude.toFixed(6)}`);
 lines.push(`Sat ${s.satellites} | HDOP ${s.hdop??'--'} | Alt ${s.altitude??'--'} m`);
 lines.push(`UART ${s.gpsChars} ${t('bytes')} | NMEA ${s.gpsPassed} ok / ${s.gpsFailed} ${t('bad')}`);
 lines.push(`${t('fixSentences')} ${s.gpsFixSentences} | ${t('lastData')} ${s.gpsLastDataAge===null?'--':s.gpsLastDataAge+' ms'}`);
 lines.push(`GPS UTC ${s.gpsUtc||'--'} | ${t('fixAge')} ${s.gpsFixAge===null?'--':s.gpsFixAge+' ms'}`);
 lines.push(s.tracker);
 return lines.join('\n')
}
async function refresh(){try{let s=await api('/api/status');$('status').textContent=`WiFi: ${s.wifi}\nLoRaWAN: ${s.joined?t('joined'):t('notJoined')}${s.joining?' ('+t('joining')+')':''}\nClass ${s.class} | Up ${s.up} / Down ${s.down}\n${s.message}`;$('gps').textContent=gpsText(s);let l=await api('/api/log');$('log').innerHTML=l.entries.map(e=>`<tr><td>${(e.ms/1000).toFixed(1)}s</td><td>${e.direction}</td><td>${e.port}</td><td>${e.payload||e.message}</td><td>${e.result}</td></tr>`).join('')}catch(e){console.log(e)}}
async function load(){try{cfg=await api('/api/config');$('loraProfile').innerHTML=cfg.loraProfiles.map((p,i)=>`<option value="${i}">${i+1}: ${esc(p.name||'<leer>')}</option>`).join('');$('loraProfile').value=cfg.loraSelected;loadLoraProfile();$('trackerEnabled').checked=cfg.trackerEnabled;$('trackerInterval').value=cfg.trackerInterval;$('trackerPort').value=cfg.trackerPort;$('wifiMode').value=cfg.wifiMode;$('profile').innerHTML=cfg.profiles.map((p,i)=>`<option value="${i}">${i+1}: ${esc(p.ssid||'<leer>')}</option>`).join('');$('profile').value=cfg.selectedProfile;$('apSsid').value=cfg.apSsid;loadProfile();renderBoard()}catch(e){notice(e.message,true)}}function loadLoraProfile(){let p=cfg.loraProfiles[+$('loraProfile').value]||{};$('loraName').value=p.name||'';$('devEui').value=p.devEui||'';$('joinEui').value=p.joinEui||'';$('appKey').type='password';$('appKey').value='';$('appKey').placeholder=p.hasKey?t('keyStored'):t('keyNotSet');$('adr').checked=!!p.adr}function loadProfile(){let p=cfg.profiles[+$('profile').value]||{};$('ssid').value=p.ssid||'';$('wifiPassword').value=''}function wifiFields(){}function renderBoard(){$('txBoard').innerHTML=(cfg.txButtons||[]).map(b=>`<div class="txitem"><button style="background:#${b.color}" onclick="sendBoard(${b.index})">${esc(b.name)}<br><small>FPort ${b.port} / ${b.format.toUpperCase()} / ${b.confirmed?'CONF':'UNCONF'}</small></button><button class="edit" onclick="editBoard(${b.index})">✎</button></div>`).join('')}function editBoard(i){let b=(cfg.txButtons||[]).find(x=>x.index===i)||{index:-1,name:'',port:1,value:'',format:'ascii',color:'4F7CFF',confirmed:false};$('txIndex').value=b.index;$('txName').value=b.name;$('txPort').value=b.port;$('txValue').value=b.value;$('txFormat').value=b.format;$('txColor').value=b.color;$('txConfirmed').checked=!!b.confirmed}function sendBoard(i){post('/api/tx-board',{action:'send',index:i})}async function saveBoard(){if(await post('/api/tx-board',{action:'save',index:$('txIndex').value,name:$('txName').value,port:$('txPort').value,value:$('txValue').value,format:$('txFormat').value,color:$('txColor').value,confirmed:$('txConfirmed').checked?1:0}))load()}async function deleteBoard(){if(+$('txIndex').value<0)return notice(t('selectFirst'),true);if(await post('/api/tx-board',{action:'delete',index:$('txIndex').value}))load()}
async function post(url,data){try{let j=await api(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(data)});notice(j.message||t('saved'));return true}catch(e){notice(e.message,true);return false}}
function tx(){post('/api/tx',{payload:$('payload').value,format:$('format').value,port:$('port').value,confirmed:$('confirmed').checked?1:0})}function join(v){post('/api/join',{join:v})}async function revealKey(){try{let j=await api('/api/lorawan-key?profile='+encodeURIComponent($('loraProfile').value));$('appKey').type='text';$('appKey').value=j.appKey;$('appKey').placeholder=''}catch(e){notice(e.message,true)}}
async function saveLora(){if(await post('/api/lorawan',{profile:$('loraProfile').value,name:$('loraName').value,devEui:$('devEui').value,joinEui:$('joinEui').value,appKey:$('appKey').value,adr:$('adr').checked?1:0}))load()}
async function saveTracker(){if(await post('/api/tracker',{enabled:$('trackerEnabled').checked?1:0,interval:$('trackerInterval').value,port:$('trackerPort').value}))load()}
async function saveWifi(){let ok=await post('/api/wifi',{mode:$('wifiMode').value,profile:$('profile').value,ssid:$('ssid').value,password:$('wifiPassword').value,apSsid:$('apSsid').value,apPassword:$('apPassword').value,webPassword:$('webPassword').value});if(ok){notice(t('savedWifiRestart'));setTimeout(load,1500)}}
async function scanWifi(){try{notice(t('scanning'));for(let i=0;i<10;i++){let j=await api('/api/wifi-scan'+(i===0?'?rescan=1':''));if(j.networks){$('ssidList').innerHTML=j.networks.map(s=>`<option value="${esc(s)}">`).join('');notice(j.networks.length?t('scanDone').replace('%d',j.networks.length):t('scanNone'));return}await new Promise(r=>setTimeout(r,1200))}notice(t('scanTimeout'),true)}catch(e){notice(e.message,true)}}
applyLang();load();refresh();setInterval(refresh,2000);
</script></body></html>)HTML";

const char* directionName(LogDirection direction) {
  switch (direction) {
    case LogDirection::UPLINK: return "uplink";
    case LogDirection::DOWNLINK: return "downlink";
    case LogDirection::SNIFF: return "sniff";
    default: return "system";
  }
}
}  // namespace

WifiWebService::WifiWebService(ConfigStore& store, PacketLog& log, LoRaWanService& radio,
                               GpsService& gps)
    : store_(store), log_(log), radio_(radio), gps_(gps) {}

bool WifiWebService::begin() {
  settings_ = store_.loadWifiSettings();
  configureRoutes();
  applySettings();
  return true;
}

void WifiWebService::configureRoutes() {
  if (routesConfigured_) return;
  routesConfigured_ = true;
  server_.on("/", HTTP_GET, [this]() { handleRoot(); });
  server_.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
  server_.on("/api/log", HTTP_GET, [this]() { handleLog(); });
  server_.on("/api/config", HTTP_GET, [this]() { handleConfig(); });
  server_.on("/api/tx", HTTP_POST, [this]() { handleTransmit(); });
  server_.on("/api/join", HTTP_POST, [this]() { handleJoin(); });
  server_.on("/api/lorawan", HTTP_POST, [this]() { handleLorawanConfig(); });
  server_.on("/api/lorawan-key", HTTP_GET, [this]() { handleLorawanKey(); });
  server_.on("/api/wifi-scan", HTTP_GET, [this]() { handleWifiScan(); });
  server_.on("/api/wifi", HTTP_POST, [this]() { handleWifiConfig(); });
  server_.on("/api/tracker", HTTP_POST, [this]() { handleTrackerConfig(); });
  server_.on("/api/tx-board", HTTP_POST, [this]() { handleTxBoard(); });
  server_.onNotFound([this]() {
    if (!authorized()) return;
    sendJson(404, "{\"error\":\"Not found\"}");
  });
}

void WifiWebService::loop() {
  if (serverRunning_) server_.handleClient();
  if (applyAt_ && static_cast<int32_t>(millis() - applyAt_) >= 0) {
    applyAt_ = 0;
    settings_ = store_.loadWifiSettings();
    applySettings();
  }
  if (settings_.mode != WifiMode::STATION) return;
  if (WiFi.status() == WL_CONNECTED) {
    stationConnecting_ = false;
    startServer();
    return;
  }
  if (stationConnecting_ && millis() - stationStartedAt_ >= STATION_TIMEOUT_MS) {
    stationConnecting_ = false;
    startAccessPoint(true);
    reconnectAt_ = millis() + STATION_RETRY_MS;
  } else if (!stationConnecting_ && reconnectAt_ && static_cast<int32_t>(millis() - reconnectAt_) >= 0) {
    reconnectAt_ = millis() + STATION_RETRY_MS;
    const WifiProfile& profile = settings_.profiles[settings_.selectedProfile];
    if (profile.ssid[0]) WiFi.begin(profile.ssid, profile.password);
  }
}

void WifiWebService::reloadSettings() {
  applyAt_ = millis() + 100;
}

void WifiWebService::beginScan() {
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;
  // Scanning needs the station interface. Keep the AP up if it is running so a
  // web client scanning over the AP is not cut off; otherwise station-only.
  const wifi_mode_t mode = WiFi.getMode();
  if (!(mode & WIFI_MODE_STA)) {
    WiFi.mode((mode & WIFI_MODE_AP) ? WIFI_AP_STA : WIFI_STA);
  }
  WiFi.scanDelete();
  WiFi.scanNetworks(true /*async*/, false /*show hidden*/);
}

WifiWebService::ScanState WifiWebService::scanState() const {
  const int result = WiFi.scanComplete();
  if (result == WIFI_SCAN_RUNNING) return ScanState::Running;
  if (result >= 0) return ScanState::Done;
  return ScanState::Idle;
}

uint8_t WifiWebService::scanResults(String* out, uint8_t max) const {
  const int found = WiFi.scanComplete();
  if (found <= 0 || !out) return 0;
  uint8_t count = 0;
  // Results come back strongest-first; keeping the first occurrence of each
  // name therefore keeps the strongest cell and drops multi-cell duplicates.
  for (int i = 0; i < found && count < max; ++i) {
    const String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;  // Hidden network.
    bool seen = false;
    for (uint8_t j = 0; j < count; ++j) {
      if (out[j] == ssid) { seen = true; break; }
    }
    if (!seen) out[count++] = ssid;
  }
  return count;
}

bool WifiWebService::consumeSettingsChanged() {
  const bool changed = settingsChanged_;
  settingsChanged_ = false;
  return changed;
}

String WifiWebService::statusText() const {
  if (settings_.mode == WifiMode::OFF) return "WiFi off";
  if (WiFi.status() == WL_CONNECTED) return String("STA ") + WiFi.localIP().toString();
  if (fallbackAp_) return String("Fallback AP ") + WiFi.softAPIP().toString();
  if (settings_.mode == WifiMode::ACCESS_POINT) return String("AP ") + WiFi.softAPIP().toString();
  return "STA connecting...";
}

void WifiWebService::applySettings() {
  stopWifi();
  if (settings_.mode == WifiMode::ACCESS_POINT) startAccessPoint(false);
  else if (settings_.mode == WifiMode::STATION) startStation();
}

void WifiWebService::startAccessPoint(bool fallback) {
  fallbackAp_ = fallback;
  WiFi.mode(fallback ? WIFI_AP_STA : WIFI_AP);
  const char* password = strlen(settings_.apPassword) >= 8 ? settings_.apPassword : nullptr;
  const bool ok = WiFi.softAP(settings_.apSsid[0] ? settings_.apSsid : "PortableLoRaWAN", password);
  if (ok) {
    startServer();
    Serial.printf("WiFi %s: %s / %s\n", fallback ? "fallback AP" : "AP",
                  settings_.apSsid, WiFi.softAPIP().toString().c_str());
  }
}

void WifiWebService::startStation() {
  fallbackAp_ = false;
  const WifiProfile& profile = settings_.profiles[settings_.selectedProfile];
  if (!profile.ssid[0]) {
    startAccessPoint(true);
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(profile.ssid, profile.password);
  stationConnecting_ = true;
  stationStartedAt_ = millis();
  Serial.printf("WiFi station: connecting to %s\n", profile.ssid);
}

void WifiWebService::stopWifi() {
  if (serverRunning_) server_.stop();
  serverRunning_ = false;
  stationConnecting_ = false;
  fallbackAp_ = false;
  reconnectAt_ = 0;
  WiFi.disconnect(true, false);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
}

void WifiWebService::startServer() {
  if (serverRunning_) return;
  server_.begin();
  serverRunning_ = true;
  Serial.println("Web server listening on port 80");
}

bool WifiWebService::authorized() {
  if (server_.authenticate("admin", settings_.webPassword)) return true;
  server_.requestAuthentication(BASIC_AUTH, "Portable LoRaWAN Terminal", "Login required");
  return false;
}

void WifiWebService::sendJson(int code, const String& json) {
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(code, "application/json; charset=utf-8", json);
}

void WifiWebService::handleRoot() {
  if (!authorized()) return;
  server_.sendHeader("Cache-Control", "no-store");
  server_.send_P(200, "text/html; charset=utf-8", PAGE);
}

void WifiWebService::handleStatus() {
  if (!authorized()) return;
  const RadioStatus status = radio_.status();
  const GpsStatus gps = gps_.status();
  String json;
  json.reserve(520);
  json = "{\"wifi\":\"" + jsonEscape(statusText().c_str()) + "\",\"joined\":";
  json += status.joined ? "true" : "false";
  json += ",\"joining\":";
  json += status.joining ? "true" : "false";
  json += ",\"class\":\"";
  json += status.activeClass == TargetClass::C ? "C" : "A";
  json += "\",\"up\":" + String(status.fCntUp) + ",\"down\":" + String(status.fCntDown);
  json += ",\"rssi\":";
  json += isnan(status.rssi) ? "null" : String(status.rssi);
  json += ",\"snr\":";
  json += isnan(status.snr) ? "null" : String(status.snr);
  json += ",\"message\":\"" + jsonEscape(status.message) + "\",\"gpsEnabled\":";
  json += gps.enabled ? "true" : "false";
  json += ",\"gpsData\":";
  json += gps.dataReceived ? "true" : "false";
  json += ",\"gpsFix\":";
  json += gps.fixValid ? "true" : "false";
  json += ",\"latitude\":" + String(gps.latitude, 7) + ",\"longitude\":" + String(gps.longitude, 7);
  json += ",\"satellites\":" + String(gps.satellites) + ",\"hdop\":";
  json += isnan(gps.hdop) ? "null" : String(gps.hdop, 1);
  json += ",\"altitude\":";
  json += isnan(gps.altitudeMeters) ? "null" : String(gps.altitudeMeters, 1);
  json += ",\"tracker\":\"" + jsonEscape(gps_.trackerStatusText().c_str()) + "\"";
  json += ",\"gpsChars\":" + String(gps.charactersProcessed);
  json += ",\"gpsPassed\":" + String(gps.passedChecksum);
  json += ",\"gpsFailed\":" + String(gps.failedChecksum);
  json += ",\"gpsFixSentences\":" + String(gps.sentencesWithFix);
  json += ",\"gpsLastDataAge\":";
  json += gps.lastDataAgeMs == UINT32_MAX ? "null" : String(gps.lastDataAgeMs);
  json += ",\"gpsFixAge\":";
  json += gps.fixAgeMs == UINT32_MAX ? "null" : String(gps.fixAgeMs);
  json += ",\"gpsUtc\":\"";
  if (gps.utcValid) {
    char utc[24];
    snprintf(utc, sizeof(utc), "%04u-%02u-%02u %02u:%02u:%02u",
             gps.utcYear, gps.utcMonth, gps.utcDay,
             gps.utcHour, gps.utcMinute, gps.utcSecond);
    json += utc;
  }
  json += "\"}";
  sendJson(200, json);
}

void WifiWebService::handleLog() {
  if (!authorized()) return;
  std::unique_ptr<PacketLogEntry[]> entries(new (std::nothrow) PacketLogEntry[PacketLog::CAPACITY]);
  if (!entries) {
    sendJson(503, "{\"error\":\"Out of memory\"}");
    return;
  }
  const size_t count = log_.snapshot(entries.get(), PacketLog::CAPACITY);
  String json = "{\"entries\":[";
  json.reserve(128 + count * 160);
  const char hex[] = "0123456789ABCDEF";
  for (size_t i = 0; i < count; ++i) {
    if (i) json += ',';
    const PacketLogEntry& entry = entries[i];
    json += "{\"ms\":" + String(entry.timestampMs) + ",\"direction\":\"";
    json += directionName(entry.direction);
    json += "\",\"port\":" + String(entry.port) + ",\"payload\":\"";
    for (uint8_t j = 0; j < entry.length; ++j) {
      json += hex[entry.payload[j] >> 4];
      json += hex[entry.payload[j] & 0x0F];
    }
    json += "\",\"result\":" + String(entry.result) + ",\"message\":\"";
    json += jsonEscape(entry.message);
    json += "\"}";
  }
  json += "]}";
  sendJson(200, json);
}

void WifiWebService::handleConfig() {
  if (!authorized()) return;
  const AppConfig config = store_.loadConfig();
  const TrackerSettings tracker = store_.loadTrackerSettings();
  settings_ = store_.loadWifiSettings();
  String json;
  json.reserve(2048);
  // The AppKey is a secret and is never sent to the browser; the form leaves it
  // blank and an empty AppKey on save means "keep the stored key".
  json = "{\"loraSelected\":" + String(config.profileIndex()) + ",\"loraProfiles\":[";
  for (size_t i = 0; i < LORAWAN_PROFILE_COUNT; ++i) {
    const LoRaWanProfile& p = config.profiles[i];
    if (i) json += ',';
    json += "{\"name\":\"" + jsonEscape(p.name) + "\",\"devEui\":\"" + String(p.devEui);
    json += "\",\"joinEui\":\"" + String(p.joinEui) + "\",\"hasKey\":";
    json += p.appKey[0] && strcmp(p.appKey, "00000000000000000000000000000000") ? "true" : "false";
    json += ",\"adr\":";
    json += p.adr ? "true" : "false";
    json += '}';
  }
  json += "],\"trackerEnabled\":";
  json += tracker.enabled ? "true" : "false";
  json += ",\"trackerInterval\":" + String(tracker.intervalMinutes);
  json += ",\"trackerPort\":" + String(tracker.port);
  json += ",\"wifiMode\":" + String(static_cast<uint8_t>(settings_.mode));
  json += ",\"selectedProfile\":" + String(settings_.selectedProfile);
  json += ",\"apSsid\":\"" + jsonEscape(settings_.apSsid) + "\",\"profiles\":[";
  for (size_t i = 0; i < WIFI_PROFILE_COUNT; ++i) {
    if (i) json += ',';
    json += "{\"ssid\":\"" + jsonEscape(settings_.profiles[i].ssid) + "\"}";
  }
  const TxBoardSettings board = store_.loadTxBoardSettings();
  json += "],\"txButtons\":[";
  bool firstButton = true;
  for (size_t i = 0; i < TX_BOARD_BUTTON_COUNT; ++i) {
    const TxBoardButton& button = board.buttons[i];
    if (!button.used) continue;
    if (!firstButton) json += ',';
    firstButton = false;
    char color[7];
    snprintf(color, sizeof(color), "%06lX", static_cast<unsigned long>(button.color & 0xFFFFFF));
    json += "{\"index\":" + String(i) + ",\"name\":\"" + jsonEscape(button.name);
    json += "\",\"port\":" + String(button.port) + ",\"value\":\"" + jsonEscape(button.value);
    json += "\",\"format\":\"";
    json += button.mode == PayloadMode::Hex ? "hex" : "ascii";
    json += "\",\"confirmed\":";
    json += button.confirmed ? "true" : "false";
    json += ",\"color\":\"" + String(color) + "\"}";
  }
  json += "]}";
  sendJson(200, json);
}

void WifiWebService::handleTransmit() {
  if (!authorized()) return;
  const int port = server_.arg("port").toInt();
  if (port < 1 || port > 223) {
    sendJson(400, "{\"error\":\"Port must be 1..223\"}");
    return;
  }
  uint8_t payload[255];
  size_t length = 0;
  const String text = server_.arg("payload");
  if (server_.arg("format") == "hex") {
    if (!parseHex(text, payload, length)) {
      sendJson(400, "{\"error\":\"Invalid HEX payload\"}");
      return;
    }
  } else {
    length = text.length();
    if (length > sizeof(payload)) {
      sendJson(400, "{\"error\":\"Payload is too long\"}");
      return;
    }
    memcpy(payload, text.c_str(), length);
  }
  if (!radio_.requestSend(payload, static_cast<uint8_t>(length), port, server_.arg("confirmed") == "1")) {
    sendJson(409, "{\"error\":\"Send rejected; join first or retry\"}");
    return;
  }
  sendJson(202, "{\"message\":\"Uplink queued\"}");
}

void WifiWebService::handleJoin() {
  if (!authorized()) return;
  bool ok = false;
  if (server_.arg("join") == "1") ok = radio_.requestJoin(store_.loadConfig());
  else ok = radio_.requestDisconnect();
  sendJson(ok ? 202 : 409, ok ? "{\"message\":\"Radio command queued\"}"
                              : "{\"error\":\"Radio command rejected\"}");
}

void WifiWebService::handleLorawanConfig() {
  if (!authorized()) return;
  AppConfig config = store_.loadConfig();
  const int profileIndex = server_.hasArg("profile") ? server_.arg("profile").toInt()
                                                     : config.profileIndex();
  if (profileIndex < 0 || profileIndex >= static_cast<int>(LORAWAN_PROFILE_COUNT)) {
    sendJson(400, "{\"error\":\"Invalid LoRaWAN profile index\"}");
    return;
  }
  char devEui[17], joinEui[17], appKey[33];
  if (!normalizeHex(server_.arg("devEui"), devEui, 16) ||
      !normalizeHex(server_.arg("joinEui"), joinEui, 16)) {
    sendJson(400, "{\"error\":\"Invalid DevEUI or JoinEUI length or characters\"}");
    return;
  }
  // An empty AppKey means "keep the stored key" so the secret never has to be
  // sent to the browser and back. A non-empty value must be a full 32 hex key.
  const String appKeyArg = server_.arg("appKey");
  const bool appKeyProvided = appKeyArg.length() > 0;
  if (appKeyProvided && !normalizeHex(appKeyArg, appKey, 32)) {
    sendJson(400, "{\"error\":\"AppKey must be 32 hex characters\"}");
    return;
  }
  LoRaWanProfile& profile = config.profiles[profileIndex];
  const bool keysChanged = strcmp(profile.devEui, devEui) || strcmp(profile.joinEui, joinEui) ||
                           (appKeyProvided && strcmp(profile.appKey, appKey));
  const bool wasActive = config.profileIndex() == profileIndex;
  strlcpy(profile.name, server_.arg("name").c_str(), sizeof(profile.name));
  strlcpy(profile.devEui, devEui, sizeof(profile.devEui));
  strlcpy(profile.joinEui, joinEui, sizeof(profile.joinEui));
  if (appKeyProvided) strlcpy(profile.appKey, appKey, sizeof(profile.appKey));
  profile.adr = server_.arg("adr") == "1";
  config.selectedProfile = static_cast<uint8_t>(profileIndex);
  if (keysChanged) store_.clearSession(static_cast<uint8_t>(profileIndex));
  if (!store_.saveConfig(config)) {
    sendJson(500, "{\"error\":\"Could not store configuration\"}");
    return;
  }
  // Drop the live session when its credentials changed or we switched networks.
  const bool disconnected = (keysChanged || !wasActive) && radio_.status().joined;
  if (disconnected) radio_.requestDisconnect();
  settingsChanged_ = true;
  const char* message = keysChanged ? "{\"message\":\"Saved; session cleared, profile activated\"}"
                        : !wasActive ? "{\"message\":\"Saved; profile activated, disconnected\"}"
                                     : "{\"message\":\"LoRaWAN configuration saved\"}";
  sendJson(200, message);
}

void WifiWebService::handleLorawanKey() {
  if (!authorized()) return;
  // Explicit, on-demand reveal for debugging: the AppKey is only ever returned
  // when the authenticated user actively requests this endpoint, never on the
  // regular page load or status poll.
  const AppConfig config = store_.loadConfig();
  const int profileIndex = server_.hasArg("profile") ? server_.arg("profile").toInt()
                                                     : config.profileIndex();
  if (profileIndex < 0 || profileIndex >= static_cast<int>(LORAWAN_PROFILE_COUNT)) {
    sendJson(400, "{\"error\":\"Invalid LoRaWAN profile index\"}");
    return;
  }
  sendJson(200, "{\"appKey\":\"" + jsonEscape(config.profiles[profileIndex].appKey) + "\"}");
}

void WifiWebService::handleWifiScan() {
  if (!authorized()) return;
  if (server_.arg("rescan") == "1") WiFi.scanDelete();
  switch (scanState()) {
    case ScanState::Idle:
      beginScan();
      sendJson(202, "{\"scanning\":true}");
      return;
    case ScanState::Running:
      sendJson(200, "{\"scanning\":true}");
      return;
    case ScanState::Done:
      break;
  }
  String ssids[24];
  const uint8_t count = scanResults(ssids, 24);
  String json = "{\"networks\":[";
  for (uint8_t i = 0; i < count; ++i) {
    if (i) json += ',';
    json += "\"" + jsonEscape(ssids[i].c_str()) + "\"";
  }
  json += "]}";
  sendJson(200, json);
}

void WifiWebService::handleWifiConfig() {
  if (!authorized()) return;
  WifiSettings next = store_.loadWifiSettings();
  const int mode = server_.arg("mode").toInt();
  const int profile = server_.arg("profile").toInt();
  if (mode < 0 || mode > 2 || profile < 0 || profile >= static_cast<int>(WIFI_PROFILE_COUNT)) {
    sendJson(400, "{\"error\":\"Invalid WiFi mode or profile\"}");
    return;
  }
  const String ssid = server_.arg("ssid");
  const String password = server_.arg("password");
  const String apSsid = server_.arg("apSsid");
  const String apPassword = server_.arg("apPassword");
  const String webPassword = server_.arg("webPassword");
  if (ssid.length() > 32 || apSsid.length() > 32 || password.length() > 64 ||
      apPassword.length() > 64 || webPassword.length() > 32) {
    sendJson(400, "{\"error\":\"A WiFi field is too long\"}");
    return;
  }
  if (!apPassword.isEmpty() && !validPassword(apPassword, false)) {
    sendJson(400, "{\"error\":\"AP password must contain 8..63 characters\"}");
    return;
  }
  if (!webPassword.isEmpty() && webPassword.length() < 8) {
    sendJson(400, "{\"error\":\"Web password must contain at least 8 characters\"}");
    return;
  }
  next.mode = static_cast<WifiMode>(mode);
  next.selectedProfile = profile;
  strlcpy(next.profiles[profile].ssid, ssid.c_str(), sizeof(next.profiles[profile].ssid));
  if (!password.isEmpty()) strlcpy(next.profiles[profile].password, password.c_str(), sizeof(next.profiles[profile].password));
  if (!apSsid.isEmpty()) strlcpy(next.apSsid, apSsid.c_str(), sizeof(next.apSsid));
  if (!apPassword.isEmpty()) strlcpy(next.apPassword, apPassword.c_str(), sizeof(next.apPassword));
  if (!webPassword.isEmpty()) strlcpy(next.webPassword, webPassword.c_str(), sizeof(next.webPassword));
  if (next.mode == WifiMode::STATION && !next.profiles[profile].ssid[0]) {
    sendJson(400, "{\"error\":\"The selected station profile needs an SSID\"}");
    return;
  }
  if (!store_.saveWifiSettings(next)) {
    sendJson(500, "{\"error\":\"Could not store WiFi settings\"}");
    return;
  }
  settingsChanged_ = true;
  sendJson(200, "{\"message\":\"WiFi settings saved\"}");
  applyAt_ = millis() + 1000;
}

void WifiWebService::handleTrackerConfig() {
  if (!authorized()) return;
  const int interval = server_.arg("interval").toInt();
  const int port = server_.arg("port").toInt();
  const bool validInterval = interval == 5 || interval == 15 || interval == 30 || interval == 60 ||
                             interval == 180 || interval == 360 || interval == 1440;
  if (!validInterval || port < 1 || port > 223) {
    sendJson(400, "{\"error\":\"Invalid tracker interval or FPort\"}");
    return;
  }
  TrackerSettings tracker;
  tracker.enabled = server_.arg("enabled") == "1";
  tracker.intervalMinutes = interval;
  tracker.port = port;
  if (!store_.saveTrackerSettings(tracker)) {
    sendJson(500, "{\"error\":\"Could not store tracker settings\"}");
    return;
  }
  gps_.reloadSettings();
  settingsChanged_ = true;
  sendJson(200, "{\"message\":\"GPS tracker settings saved\"}");
}

void WifiWebService::handleTxBoard() {
  if (!authorized()) return;
  TxBoardSettings board = store_.loadTxBoardSettings();
  const String action = server_.arg("action");
  int index = server_.arg("index").toInt();
  if (action == "save" && index < 0) {
    for (size_t i = 0; i < TX_BOARD_BUTTON_COUNT; ++i) {
      if (!board.buttons[i].used) { index = static_cast<int>(i); break; }
    }
  }
  if (index < 0 || index >= static_cast<int>(TX_BOARD_BUTTON_COUNT)) {
    sendJson(400, "{\"error\":\"Invalid TX board index or board is full\"}");
    return;
  }
  if (action == "send") {
    const TxBoardButton& button = board.buttons[index];
    uint8_t payload[255];
    size_t length = 0;
    bool valid = button.used;
    if (valid && button.mode == PayloadMode::Hex) {
      valid = parseHex(String(button.value), payload, length);
    } else if (valid) {
      length = strlen(button.value);
      memcpy(payload, button.value, length);
    }
    if (!valid || !radio_.requestSend(payload, static_cast<uint8_t>(length), button.port,
                                      button.confirmed)) {
      sendJson(409, "{\"error\":\"Send rejected; join first or retry\"}");
      return;
    }
    sendJson(202, "{\"message\":\"TX board uplink queued\"}");
    return;
  }
  if (action == "delete") {
    board.buttons[index] = TxBoardButton{};
  } else if (action == "save") {
    const String name = server_.arg("name");
    const String value = server_.arg("value");
    const int port = server_.arg("port").toInt();
    const String colorText = server_.arg("color");
    const String format = server_.arg("format");
    static const char* colors[] = {"4F7CFF", "168C78", "C74352", "8056C7", "B86717", "526078"};
    int colorIndex = -1;
    for (int i = 0; i < 6; ++i) if (colorText.equalsIgnoreCase(colors[i])) colorIndex = i;
    if (!name.length() || name.length() > 16 || value.length() > 64 ||
        port < 1 || port > 223 || colorIndex < 0 ||
        (format != "ascii" && format != "hex")) {
      sendJson(400, "{\"error\":\"Invalid name, value, color or FPort\"}");
      return;
    }
    TxBoardButton& button = board.buttons[index];
    button.used = true;
    strlcpy(button.name, name.c_str(), sizeof(button.name));
    strlcpy(button.value, value.c_str(), sizeof(button.value));
    button.port = port;
    button.mode = format == "hex" ? PayloadMode::Hex : PayloadMode::ASCII;
    button.confirmed = server_.arg("confirmed") == "1";
    button.color = strtoul(colors[colorIndex], nullptr, 16);
    if (button.mode == PayloadMode::Hex) {
      uint8_t payload[255];
      size_t length = 0;
      if (!parseHex(value, payload, length)) {
        sendJson(400, "{\"error\":\"HEX value needs complete byte pairs\"}");
        return;
      }
    }
  } else {
    sendJson(400, "{\"error\":\"Invalid TX board action\"}");
    return;
  }
  if (!store_.saveTxBoardSettings(board)) {
    sendJson(500, "{\"error\":\"Could not store TX board\"}");
    return;
  }
  settingsChanged_ = true;
  sendJson(200, action == "delete" ? "{\"message\":\"TX button deleted\"}"
                                    : "{\"message\":\"TX button saved\"}");
}

String WifiWebService::jsonEscape(const char* text) {
  String result;
  if (!text) return result;
  result.reserve(strlen(text) + 8);
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p; ++p) {
    if (*p == '"' || *p == '\\') { result += '\\'; result += static_cast<char>(*p); }
    else if (*p == '\n') result += "\\n";
    else if (*p == '\r') result += "\\r";
    else if (*p == '\t') result += "\\t";
    else if (*p >= 0x20) result += static_cast<char>(*p);
  }
  return result;
}

bool WifiWebService::parseHex(const String& text, uint8_t* output, size_t& length) {
  length = 0;
  int high = -1;
  for (size_t i = 0; i < text.length(); ++i) {
    const char value = text[i];
    if (isspace(static_cast<unsigned char>(value)) || value == ':' || value == '-') continue;
    if (!isxdigit(static_cast<unsigned char>(value))) return false;
    const int nibble = isdigit(static_cast<unsigned char>(value)) ? value - '0'
                       : toupper(static_cast<unsigned char>(value)) - 'A' + 10;
    if (high < 0) high = nibble;
    else {
      if (length >= 255) return false;
      output[length++] = static_cast<uint8_t>((high << 4) | nibble);
      high = -1;
    }
  }
  return high < 0;
}

bool WifiWebService::normalizeHex(const String& input, char* output, size_t digits) {
  size_t written = 0;
  for (size_t i = 0; i < input.length(); ++i) {
    const char value = input[i];
    if (isspace(static_cast<unsigned char>(value)) || value == ':' || value == '-') continue;
    if (!isxdigit(static_cast<unsigned char>(value)) || written >= digits) return false;
    output[written++] = toupper(static_cast<unsigned char>(value));
  }
  output[written] = '\0';
  return written == digits;
}

bool WifiWebService::validPassword(const String& password, bool allowEmpty) {
  return (allowEmpty && password.isEmpty()) || (password.length() >= 8 && password.length() <= 63);
}
