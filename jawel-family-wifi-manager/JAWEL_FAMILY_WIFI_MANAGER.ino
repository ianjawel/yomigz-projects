/*
  JAWEL FAMILY WIFI MANAGER
  Board: ESP32 Dev Module / classic ESP32 (select the exact board matching the chip)
  IDE: Arduino IDE / ESP32 Arduino Core
  Dashboard AP: JAWEL FAMILY WIFI
  Dashboard password: CHANGE_ME_1234 (change before flashing)
  Admin URL: http://192.168.4.1/

  IMPORTANT:
  This firmware provides Wi-Fi AP + upstream STA, NAPT internet sharing,
  dashboard, manual device naming, and a basic deauthentication block list.
  Custom DNS domain blocking is included. DNS filtering can be bypassed by clients using private DNS/VPN or hard-coded IPs; category filtering is not included.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <WiFiUdp.h>
#include <esp_wifi.h>

WebServer server(80);
Preferences prefs;
WiFiUDP dnsUdp;
WiFiUDP dnsForwardUdp;
const IPAddress AP_IP(192, 168, 4, 1);
const IPAddress DNS_UPSTREAM(1, 1, 1, 1);
unsigned long lastScanStart = 0;

const char* AP_SSID = "JAWEL FAMILY WIFI";
const char* AP_PASS = "CHANGE_ME_1234";

String upstreamSSID = "";
String upstreamPASS = "";
bool internetOK = false;
bool naptEnabled = false;
unsigned long lastNaptCheck = 0;
unsigned long lastInternetCheck = 0;
unsigned long lastBlockCheck = 0;

String macKey(const uint8_t* mac) {
  char out[13];
  snprintf(out, sizeof(out), "%02X%02X%02X%02X%02X%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(out);
}

String macText(const uint8_t* mac) {
  char out[18];
  snprintf(out, sizeof(out), "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(out);
}

bool isBlocked(const uint8_t* mac) {
  return prefs.getBool(("b" + macKey(mac)).c_str(), false);
}

String deviceName(const uint8_t* mac) {
  return prefs.getString(("n" + macKey(mac)).c_str(), "");
}

// Keep a persistent registry so blocked devices remain visible after deauthentication.
void rememberDevice(const uint8_t* mac) {
  String key = macKey(mac);
  String known = prefs.getString("known", "|");
  String token = "|" + key + "|";
  if (known.indexOf(token) < 0) {
    if (!known.startsWith("|")) known = "|" + known;
    known += key + "|";
    prefs.putString("known", known);
  }
}

bool keyToMac(const String& key, uint8_t mac[6]) {
  if (key.length() != 12) return false;
  for (int i = 0; i < 6; i++) {
    String part = key.substring(i * 2, i * 2 + 2);
    char* endptr = nullptr;
    long v = strtol(part.c_str(), &endptr, 16);
    if (endptr == part.c_str() || *endptr != '\0' || v < 0 || v > 255) return false;
    mac[i] = (uint8_t)v;
  }
  return true;
}

String jsonEscape(const String& s) {
  String out;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if ((uint8_t)c >= 32) out += c;
  }
  return out;
}

String htmlPage() {
  return R"HTML(
<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1">
<title>JAWEL FAMILY WIFI MANAGER</title>
<style>
:root{color-scheme:dark}*{box-sizing:border-box}body{margin:0;background:#081426;color:#eaf2ff;font:15px Arial,sans-serif}
header{padding:22px 18px;background:linear-gradient(120deg,#102e54,#075985)}
h1{font-size:21px;margin:0 0 6px}header p{margin:0;color:#c6dcf7}
main{max-width:900px;margin:auto;padding:16px}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(220px,1fr));gap:12px}
.card{background:#10223b;border:1px solid #244362;border-radius:14px;padding:16px;margin-bottom:12px}
.label{color:#9db7d5;font-size:13px}.value{font-size:19px;font-weight:bold;margin-top:7px;overflow-wrap:anywhere}
button{border:0;border-radius:9px;padding:10px 13px;background:#1684c7;color:white;font-weight:bold;cursor:pointer;margin:4px 3px 4px 0}
button.danger{background:#b83245}button.muted{background:#40566f}
input,select{width:100%;padding:11px;border-radius:8px;border:1px solid #385777;background:#07172a;color:#fff;margin:6px 0 10px}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}.row input{flex:1;min-width:130px}
small,.mutedText{color:#a9bfd8}.device{border-top:1px solid #29445f;padding:12px 0}.device:first-child{border-top:0}
.status{display:inline-block;border-radius:20px;padding:5px 10px;background:#344b63;font-size:12px}
.good{background:#145b43}.bad{background:#79313b}.sectionTitle{margin:0 0 12px;font-size:17px}
a{color:#7dd3fc}
nav{display:flex;gap:8px;flex-wrap:wrap;padding:12px 16px;background:#0b1c31;border-bottom:1px solid #244362}
nav a{display:inline-block;text-decoration:none;padding:10px 14px;border-radius:9px;background:#1b3654;color:#eaf2ff;font-weight:bold}
nav a.active{background:#087fbd}
</style></head><body>
<header><h1>JAWEL FAMILY WIFI MANAGER</h1><p>Family network administration</p></header>
<nav>
 <a href="/">HOME / WI-FI</a>
 <a href="/devices">CONNECTED PHONES</a>
 <a href="/websites">BLOCKED URLS</a>
</nav>
<main>
<div id="overview" class="grid">
 <div class="card"><div class="label">HOTSPOT</div><div class="value" id="ap">Starting...</div><small>Admin page: http://192.168.4.1</small></div>
 <div class="card"><div class="label">MY INTERNET WI-FI CONNECTION</div>
 <div class="value" id="sta">Checking...</div>
 <span id="wifiState" class="status">CHECKING WI-FI...</span>
 <span id="net" class="status">CHECKING INTERNET...</span>
 <div id="internetDetail" class="mutedText" style="margin-top:8px">Waiting for connection status...</div></div>
 <div class="card"><div class="label">CONNECTED DEVICES</div><div class="value" id="count">0</div></div>
 <div class="card"><div class="label">INTERNET SHARING (NAPT)</div><div class="value" id="nat">Starting...</div></div>
</div>
<div id="wifiSetup" class="card">
 <h2 class="sectionTitle">Internet Wi-Fi setup</h2>
 <p class="mutedText">Scan and select your 2.4 GHz internet Wi-Fi. Enter its password below.</p>
 <button onclick="scan()">SCAN WI-FI</button>
 <select id="networks"><option value="">Select Wi-Fi network</option></select>
 <label>Wi-Fi name (SSID)</label><input id="ssid" placeholder="Select a network or type its name">
 <label>Wi-Fi password</label><div class="row"><input id="pass" type="password" placeholder="Enter Wi-Fi password"><button class="muted" onclick="togglePass()">SHOW</button></div>
 <button onclick="connectWifi()">SAVE & CONNECT</button><span id="connectMsg" class="mutedText"></span>
</div>
<div id="familyDevices" class="card">
 <h2 class="sectionTitle">Family devices</h2>
 <p class="mutedText">Only phones connected to JAWEL FAMILY WIFI appear here. Names are assigned manually; unidentified phones show their MAC address.</p>
 <button type="button" onclick="refresh()">REFRESH PHONE LIST</button>
 <div id="devices">Loading connected phones...</div>
</div>
<div id="blockedDevicesCard" class="card">
 <h2 class="sectionTitle">Blocked devices</h2>
 <p class="mutedText">Blocked devices stay listed here even after they disconnect. Press ALLOW to remove the block.</p>
 <div id="blockedDevices">Loading blocked devices...</div>
</div>
<div id="websiteBlocking" class="card">
 <h2 class="sectionTitle">Website blocking</h2>
 <p class="mutedText">Type the website domain you want to block. Example: roblox.com or youtube.com</p>
 <label for="domainInput"><b>WEBSITE / DOMAIN TO BLOCK</b></label>
 <input id="domainInput" type="text" autocomplete="off" autocapitalize="none" placeholder="Example: roblox.com">
 <button type="button" onclick="addDomain()" style="width:100%;padding:14px;font-size:15px">＋ ADD WEBSITE TO BLOCK LIST</button>
 <p class="mutedText">Enter only the domain name. You may type a full URL too; it will be normalized.</p>
 <h3>BLOCKED WEBSITE LIST</h3>
 <div id="domainList">Loading blocked websites...</div>
</div>
<div id="filterStatus" class="card">
 <h2 class="sectionTitle">Filtering status</h2>
 <p class="mutedText">Custom domain DNS blocking is enabled for devices using JAWEL Wi-Fi DNS. Apps using private DNS/VPN or hard-coded IPs may bypass it.</p>
 <div class="row">
  <span class="status">Roblox: not enforced</span><span class="status">Adult content: not enforced</span>
  <span class="status">Gambling: not enforced</span><span class="status">Violence/gore: not enforced</span>
 </div>
</div>
<p class="mutedText">Dashboard refreshes automatically every 5 seconds.</p>
</main>
<script>
const currentPage=location.pathname;
function setupPage(){
 const groups={home:["overview","wifiSetup"],devices:["familyDevices","blockedDevicesCard"],websites:["websiteBlocking","filterStatus"]};
 let page=currentPage==="/devices"?"devices":(currentPage==="/websites"?"websites":"home");
 document.querySelectorAll("main > div").forEach(el=>el.style.display="none");
 groups[page].forEach(id=>{let el=document.getElementById(id);if(el)el.style.display="block"});
 document.querySelectorAll("nav a").forEach(a=>{
  let h=a.getAttribute("href");
  if((page==="home"&&h==="/")||(page==="devices"&&h==="/devices")||(page==="websites"&&h==="/websites"))a.classList.add("active");
 });
}
setupPage();
function togglePass(){let p=document.getElementById('pass');p.type=p.type==='password'?'text':'password'}
async function scan(){
 const sel=document.getElementById('networks');sel.innerHTML='<option>Scanning...</option>';
 try{let r=await fetch('/api/scan');let a=await r.json();sel.innerHTML='<option value="">Select Wi-Fi network</option>';
 a.forEach(n=>{let o=document.createElement('option');o.value=n.ssid;o.textContent=n.ssid+' ('+n.rssi+' dBm)'+(n.secure?' 🔒':'');sel.appendChild(o)});
 }catch(e){sel.innerHTML='<option>Scan failed</option>'}
}
document.getElementById('networks').addEventListener('change',e=>document.getElementById('ssid').value=e.target.value);
async function connectWifi(){
 let ssid=document.getElementById('ssid').value.trim(),pass=document.getElementById('pass').value;
 if(!ssid){alert('Select or enter a Wi-Fi name first.');return}
 document.getElementById('connectMsg').textContent='Saving and connecting...';
 let body=new URLSearchParams({ssid:ssid,pass:pass});
 try{let r=await fetch('/api/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});
 let j=await r.json();document.getElementById('connectMsg').textContent=j.message;
 }catch(e){document.getElementById('connectMsg').textContent='Request failed.'}
 setTimeout(refresh,2500);
}
async function renameDevice(mac){
 let name=prompt('Enter the family member/device name:');
 if(name===null)return;
 let body=new URLSearchParams({mac:mac,name:name});
 await fetch('/api/name',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});refresh();
}
async function blockDevice(mac,block){
 let body=new URLSearchParams({mac:mac});
 await fetch(block?'/api/block':'/api/allow',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});refresh();
}
async function loadBlocked(){
 try{
  let items=await (await fetch('/api/blocked')).json();
  let box=document.getElementById('blockedDevices');box.innerHTML='';
  if(!items.length){box.innerHTML='<p class="mutedText">No blocked devices.</p>';return}
  items.forEach(x=>{
   let div=document.createElement('div');div.className='device';
   let title=document.createElement('b');title.textContent=x.name||'Unidentified device';
   let line=document.createElement('div');line.className='mutedText';line.textContent=x.mac;
   let state=document.createElement('span');state.className='status bad';state.textContent='BLOCKED';
   let allow=document.createElement('button');allow.className='muted';allow.textContent='ALLOW';allow.onclick=()=>blockDevice(x.mac,false);
   div.append(title,line,state,document.createElement('br'),allow);box.appendChild(div);
  });
 }catch(e){document.getElementById('blockedDevices').textContent='Could not load blocked devices.'}
}
async function addDomain(){
 let domain=document.getElementById('domainInput').value.trim();
 if(!domain){alert('Enter a domain first.');return}
 let body=new URLSearchParams({domain:domain});
 try{
  let r=await fetch('/api/domain/add',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});
  let j=await r.json();
  alert(j.message||'Server response received.');
  if(r.ok)document.getElementById('domainInput').value='';
  loadDomains();
 }catch(e){alert('Could not reach JAWEL. Check that you are connected to its Wi-Fi and try again.')}
}
async function removeDomain(domain){
 let body=new URLSearchParams({domain:domain});
 await fetch('/api/domain/remove',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});loadDomains();
}
async function loadDomains(){
 try{
  let items=await (await fetch('/api/domains')).json(),box=document.getElementById('domainList');box.innerHTML='';
  if(!items.length){box.innerHTML='<p class="mutedText">No websites blocked yet.</p>';return}
  items.forEach(domain=>{
   let row=document.createElement('div');row.className='device';
   let label=document.createElement('b');label.textContent=domain;
   let btn=document.createElement('button');btn.className='muted';btn.textContent='REMOVE / ALLOW';btn.onclick=()=>removeDomain(domain);
   row.append(label,btn);box.appendChild(row);
  });
 }catch(e){document.getElementById('domainList').textContent='Could not load blocked websites.'}
}
async function refresh(){
 try{
  let r=await fetch('/api/status'),s=await r.json();
  document.getElementById('ap').textContent=s.ap;
  const wifiConnected=!!s.wifiConnected;
  document.getElementById('sta').textContent=s.ssid||'Not connected to your internet Wi-Fi';
  let w=document.getElementById('wifiState');
  w.textContent=wifiConnected?'WI-FI CONNECTED':'WI-FI NOT CONNECTED';
  w.className='status '+(wifiConnected?'good':'bad');
  let n=document.getElementById('net');
  n.textContent=s.internet?'INTERNET AVAILABLE':'INTERNET NOT AVAILABLE';
  n.className='status '+(s.internet?'good':'bad');
  document.getElementById('internetDetail').textContent =
    wifiConnected ? ('Connected to: '+s.ssid+' | '+(s.internet?'Internet access verified':'Wi-Fi connected, but internet access is not verified')) :
                    'ESP32 is not connected to your selected internet Wi-Fi.';
  document.getElementById('count').textContent=s.count;
  document.getElementById('nat').textContent=s.napt?'ENABLED':'WAITING / NOT ENABLED';
  let clientsResponse=await fetch('/api/clients',{cache:'no-store'});
  if(!clientsResponse.ok)throw new Error('Device API HTTP '+clientsResponse.status);
  let d=await clientsResponse.json(),box=document.getElementById('devices');
  loadBlocked();
  if(!Array.isArray(d))throw new Error('Invalid device list response');
  if(!d.length){box.innerHTML='<p class="mutedText">No phones connected to JAWEL yet. Connect a phone to JAWEL FAMILY WIFI, then wait a few seconds.</p>';return}
  box.innerHTML='';
  d.forEach(x=>{
   let div=document.createElement('div');div.className='device';
   let title=document.createElement('b');title.textContent=x.name||'Unidentified device';
   let line=document.createElement('div');line.className='mutedText';line.textContent=x.mac;
   let state=document.createElement('span');state.className='status '+(x.blocked?'bad':'good');state.textContent=x.blocked?'BLOCKED (deauth active)':'CONNECTED';
   let rename=document.createElement('button');rename.textContent='ASSIGN / RENAME';rename.onclick=()=>renameDevice(x.mac);
   let toggle=document.createElement('button');toggle.className=x.blocked?'muted':'danger';toggle.textContent=x.blocked?'ALLOW':'BLOCK';toggle.onclick=()=>blockDevice(x.mac,!x.blocked);
   div.append(title,line,state,document.createElement('br'),rename,toggle);box.appendChild(div);
  });
 }catch(e){
  let box=document.getElementById('devices');
  if(box)box.innerHTML='<p class="mutedText">Unable to load phone list: '+String(e.message||e)+'</p><button onclick="refresh()">RETRY</button>';
 }
}
refresh();loadDomains();setInterval(refresh,3000);setInterval(loadDomains,10000);
</script></body></html>
)HTML";
}

void sendJson(const String& body) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", body);
}

String normalizeDomain(String domain) {
  domain.trim();
  domain.toLowerCase();
  int scheme = domain.indexOf("://");
  if (scheme >= 0) domain = domain.substring(scheme + 3);
  int slash = domain.indexOf('/');
  if (slash >= 0) domain = domain.substring(0, slash);
  int colon = domain.indexOf(':');
  if (colon >= 0) domain = domain.substring(0, colon);
  if (domain.startsWith("www.")) domain = domain.substring(4);
  while (domain.endsWith(".")) domain.remove(domain.length() - 1);
  if (domain.length() < 3 || domain.length() > 120 || domain.indexOf('.') < 1) return "";
  for (size_t i = 0; i < domain.length(); i++) {
    char c = domain[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.')) return "";
  }
  return domain;
}

String getBlockedDomains() {
  return prefs.getString("domains", "|");
}

bool domainIsBlocked(const String& domain) {
  String list = getBlockedDomains();
  String d = domain;
  d.toLowerCase();
  int pos = 0;
  while (true) {
    int a = list.indexOf('|', pos);
    if (a < 0) break;
    int b = list.indexOf('|', a + 1);
    if (b < 0) break;
    String item = list.substring(a + 1, b);
    pos = b + 1;
    if (!item.length()) continue;
    if (d == item || (d.length() > item.length() &&
        d.endsWith("." + item))) return true;
  }
  return false;
}

void handleDomains() {
  String list = getBlockedDomains();
  String json = "[";
  int pos = 0;
  bool first = true;
  while (true) {
    int a = list.indexOf('|', pos);
    if (a < 0) break;
    int b = list.indexOf('|', a + 1);
    if (b < 0) break;
    String item = list.substring(a + 1, b);
    pos = b + 1;
    if (!item.length()) continue;
    if (!first) json += ",";
    first = false;
    json += "\"" + jsonEscape(item) + "\"";
  }
  json += "]";
  sendJson(json);
}

void handleDomainAdd() {
  String domain = normalizeDomain(server.arg("domain"));
  if (!domain.length()) {
    server.send(400, "application/json", "{\"message\":\"Invalid domain. Enter a name like roblox.com.\"}");
    return;
  }
  String list = getBlockedDomains();
  if (list.indexOf("|" + domain + "|") >= 0) {
    server.send(200, "application/json", "{\"message\":\"That domain is already blocked.\"}");
    return;
  }
  if (list.length() > 3000) {
    server.send(507, "application/json", "{\"message\":\"Block list is full.\"}");
    return;
  }
  if (!list.startsWith("|")) list = "|" + list;
  list += domain + "|";
  prefs.putString("domains", list);
  server.send(200, "application/json", "{\"message\":\"Domain added to DNS block list.\"}");
}

void handleDomainRemove() {
  String domain = normalizeDomain(server.arg("domain"));
  String list = getBlockedDomains();
  String updated = "|";
  int pos = 0;
  while (true) {
    int a = list.indexOf('|', pos);
    if (a < 0) break;
    int b = list.indexOf('|', a + 1);
    if (b < 0) break;
    String item = list.substring(a + 1, b);
    pos = b + 1;
    if (item.length() && item != domain) updated += item + "|";
  }
  prefs.putString("domains", updated);
  server.send(200, "text/plain", "OK");
}

// Extract the queried hostname from a standard DNS question section.
bool dnsQuestionName(const uint8_t* packet, int len, String& hostname, int& questionEnd) {
  if (len < 17) return false;
  int pos = 12;
  hostname = "";
  while (pos < len) {
    uint8_t n = packet[pos++];
    if (n == 0) break;
    if ((n & 0xC0) || n > 63 || pos + n > len) return false;
    if (hostname.length()) hostname += ".";
    for (int i = 0; i < n; i++) hostname += (char)packet[pos++];
  }
  if (pos + 4 > len) return false;
  questionEnd = pos + 4;
  hostname.toLowerCase();
  return hostname.length() > 0;
}

void answerBlockedDns(WiFiUDP& udp, const IPAddress& clientIP, uint16_t clientPort,
                      uint8_t* query, int len, int questionEnd) {
  uint8_t response[512];
  if (len > 480) return;
  memcpy(response, query, len);
  response[2] = 0x81; response[3] = 0x80; // standard successful response
  response[6] = 0; response[7] = 1;       // one answer
  response[8] = 0; response[9] = 0;       // authority count
  response[10] = 0; response[11] = 0;     // additional count
  int p = len;
  response[p++] = 0xC0; response[p++] = 0x0C; // answer name pointer
  response[p++] = 0; response[p++] = 1;       // A
  response[p++] = 0; response[p++] = 1;       // IN
  response[p++] = 0; response[p++] = 0; response[p++] = 0; response[p++] = 30; // TTL
  response[p++] = 0; response[p++] = 4;       // IPv4 length
  response[p++] = 0; response[p++] = 0; response[p++] = 0; response[p++] = 0; // 0.0.0.0
  udp.beginPacket(clientIP, clientPort);
  udp.write(response, p);
  udp.endPacket();
}

void processDnsRequests() {
  int packetSize = dnsUdp.parsePacket();
  if (packetSize <= 0) return;
  uint8_t query[512];
  int len = dnsUdp.read(query, sizeof(query));
  IPAddress clientIP = dnsUdp.remoteIP();
  uint16_t clientPort = dnsUdp.remotePort();
  if (len < 12 || len > 480) return;

  String hostname;
  int questionEnd = 0;
  if (!dnsQuestionName(query, len, hostname, questionEnd)) return;

  if (domainIsBlocked(hostname)) {
    answerBlockedDns(dnsUdp, clientIP, clientPort, query, len, questionEnd);
    return;
  }

  // Forward non-blocked DNS questions to Cloudflare DNS, then relay the answer.
  dnsForwardUdp.beginPacket(DNS_UPSTREAM, 53);
  dnsForwardUdp.write(query, len);
  dnsForwardUdp.endPacket();
  unsigned long started = millis();
  while (millis() - started < 1400) {
    int replySize = dnsForwardUdp.parsePacket();
    if (replySize > 0) {
      uint8_t reply[512];
      int replyLen = dnsForwardUdp.read(reply, sizeof(reply));
      if (replyLen > 0) {
        dnsUdp.beginPacket(clientIP, clientPort);
        dnsUdp.write(reply, replyLen);
        dnsUdp.endPacket();
      }
      return;
    }
    delay(1);
  }
}

void handleStatus() {
  String ssid = WiFi.status() == WL_CONNECTED ? WiFi.SSID() : "";
  bool wifiConnected = (WiFi.status() == WL_CONNECTED);
  String json = "{\"ap\":\"" + String(AP_SSID) + "\",\"ssid\":\"" +
                jsonEscape(ssid) + "\",\"wifiConnected\":" +
                String(wifiConnected ? "true" : "false") + ",\"internet\":" +
                String(internetOK ? "true" : "false") + ",\"count\":" +
                String(WiFi.softAPgetStationNum()) + ",\"napt\":" +
                String(naptEnabled ? "true" : "false") + "}";
  sendJson(json);
}

void handleScan() {
  // Run an active scan on the 2.4 GHz radio. If a scan is already running,
  // collect its results rather than starting another overlapping scan.
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) {
    unsigned long started = millis();
    while (WiFi.scanComplete() == WIFI_SCAN_RUNNING && millis() - started < 12000) {
      delay(20);
    }
    n = WiFi.scanComplete();
  } else {
    WiFi.scanDelete();
    WiFi.scanNetworks(true, true); // asynchronous scan, include hidden networks
    unsigned long started = millis();
    while (WiFi.scanComplete() == WIFI_SCAN_RUNNING && millis() - started < 12000) {
      delay(20);
    }
    n = WiFi.scanComplete();
  }

  if (n < 0) {
    WiFi.scanDelete();
    server.send(503, "application/json", "[]");
    return;
  }

  String json = "[";
  for (int i = 0; i < n; i++) {
    String found = WiFi.SSID(i);
    if (!found.length()) continue;
    if (json.length() > 1) json += ",";
    bool secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    json += "{\"ssid\":\"" + jsonEscape(found) + "\",\"rssi\":" +
            String(WiFi.RSSI(i)) + ",\"secure\":" +
            String(secure ? "true" : "false") + "}";
  }
  json += "]";
  WiFi.scanDelete();
  sendJson(json);
}

void handleConnect() {
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  ssid.trim();
  if (!ssid.length()) {
    server.send(400, "application/json", "{\"message\":\"Wi-Fi name is required.\"}");
    return;
  }
  prefs.putString("up_ssid", ssid);
  prefs.putString("up_pass", pass);
  upstreamSSID = ssid;
  upstreamPASS = pass;
  internetOK = false;
  WiFi.disconnect(false, false);
  delay(250);
  WiFi.begin(upstreamSSID.c_str(), upstreamPASS.c_str());
  server.send(200, "application/json", "{\"message\":\"Saved. Connecting to selected Wi-Fi; allow up to 20 seconds.\"}");
}

void handleClients() {
  wifi_sta_list_t list;
  memset(&list, 0, sizeof(list));
  esp_err_t err = esp_wifi_ap_get_sta_list(&list);
  if (err != ESP_OK) {
    sendJson("[]");
    return;
  }
  String json = "[";
  for (int i = 0; i < list.num; i++) {
    wifi_sta_info_t st = list.sta[i];
    rememberDevice(st.mac);
    if (i) json += ",";
    String key = macKey(st.mac);
    String name = deviceName(st.mac);
    json += "{\"mac\":\"" + macText(st.mac) + "\",\"name\":\"" +
            jsonEscape(name) + "\",\"blocked\":" +
            String(isBlocked(st.mac) ? "true" : "false") + "}";
  }
  json += "]";
  sendJson(json);
}

bool parseMac(String text, uint8_t mac[6]) {
  text.replace("-", ":");
  if (text.length() != 17) return false;
  for (int i = 0; i < 6; i++) {
    String part = text.substring(i * 3, i * 3 + 2);
    char* endptr = nullptr;
    long v = strtol(part.c_str(), &endptr, 16);
    if (endptr == part.c_str() || *endptr != '\0' || v < 0 || v > 255) return false;
    mac[i] = (uint8_t)v;
  }
  return true;
}

void handleName() {
  uint8_t mac[6];
  if (!parseMac(server.arg("mac"), mac)) {
    server.send(400, "text/plain", "Invalid MAC address");
    return;
  }
  String name = server.arg("name");
  name.trim();
  if (name.length() > 28) name = name.substring(0, 28);
  prefs.putString(("n" + macKey(mac)).c_str(), name);
  server.send(200, "text/plain", "OK");
}

void handleBlock(bool block) {
  uint8_t mac[6];
  if (!parseMac(server.arg("mac"), mac)) {
    server.send(400, "text/plain", "Invalid MAC address");
    return;
  }
  prefs.putBool(("b" + macKey(mac)).c_str(), block);
  if (block) rememberDevice(mac);
  // When allowed, the saved block flag is cleared; the device may reconnect.
  server.send(200, "text/plain", "OK");
}

void handleBlocked() {
  String known = prefs.getString("known", "|");
  String json = "[";
  int pos = 0;
  bool first = true;
  while (true) {
    int a = known.indexOf('|', pos);
    if (a < 0) break;
    int b = known.indexOf('|', a + 1);
    if (b < 0) break;
    String key = known.substring(a + 1, b);
    pos = b + 1;
    uint8_t mac[6];
    if (!keyToMac(key, mac) || !isBlocked(mac)) continue;
    if (!first) json += ",";
    first = false;
    json += "{\"mac\":\"" + macText(mac) + "\",\"name\":\"" +
            jsonEscape(deviceName(mac)) + "\"}";
  }
  json += "]";
  sendJson(json);
}

void enforceBlockList() {
  wifi_sta_list_t list;
  memset(&list, 0, sizeof(list));
  if (esp_wifi_ap_get_sta_list(&list) != ESP_OK) return;
  for (int i = 0; i < list.num; i++) {
    if (isBlocked(list.sta[i].mac)) {
      // ESP32 Arduino Core 3.x: retrieve the station AID by MAC.
      // wifi_sta_info_t does not contain an "aid" member.
      uint16_t aid = 0;
      if (esp_wifi_ap_get_sta_aid(list.sta[i].mac, &aid) == ESP_OK && aid != 0) {
        esp_wifi_deauth_sta(aid);
      }
    }
  }
}

void checkInternet() {
  if (WiFi.status() != WL_CONNECTED) {
    internetOK = false;
    return;
  }
  HTTPClient http;
  http.setTimeout(3500);
  http.begin("http://connectivitycheck.gstatic.com/generate_204");
  int code = http.GET();
  http.end();
  internetOK = (code == 204 || (code >= 200 && code < 400));
}

// Make every previously known phone/device allowed after installing this NAT build.
// This migration runs only once; future manual BLOCK choices remain saved.
void allowAllKnownDevicesOnce() {
  if (prefs.getBool("allowall_v1", false)) return;
  String known = prefs.getString("known", "|");
  int pos = 0;
  while (true) {
    int a = known.indexOf('|', pos);
    if (a < 0) break;
    int b = known.indexOf('|', a + 1);
    if (b < 0) break;
    String key = known.substring(a + 1, b);
    pos = b + 1;
    uint8_t mac[6];
    if (keyToMac(key, mac)) prefs.putBool(("b" + key).c_str(), false);
  }
  prefs.putBool("allowall_v1", true);
}

void updateNapt() {
  if (WiFi.status() != WL_CONNECTED) {
    naptEnabled = false;
    return;
  }
  // Arduino-ESP32 3.x WiFi AP API enables NAPT on the SoftAP interface.
  naptEnabled = WiFi.AP.enableNAPT(true);
  Serial.printf("NAPT enable: %s\n", naptEnabled ? "SUCCESS" : "FAILED");
}

void setup() {
  Serial.begin(115200);
  delay(500);

  prefs.begin("jawelwifi", false);
  upstreamSSID = prefs.getString("up_ssid", "");
  upstreamPASS = prefs.getString("up_pass", "");
  allowAllKnownDevicesOnce();

  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);

  bool apOK = WiFi.softAP(AP_SSID, AP_PASS, 1, false, 8);
  Serial.println(apOK ? "JAWEL hotspot started" : "Hotspot start failed");
  Serial.print("Admin URL: http://");
  Serial.println(WiFi.softAPIP());
  if (WiFi.status() == WL_CONNECTED) updateNapt();

  server.on("/", HTTP_GET, []() { server.send(200, "text/html", htmlPage()); });
  server.on("/devices", HTTP_GET, []() { server.send(200, "text/html", htmlPage()); });
  server.on("/websites", HTTP_GET, []() { server.send(200, "text/html", htmlPage()); });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/scan", HTTP_GET, handleScan);
  server.on("/api/clients", HTTP_GET, handleClients);
  server.on("/api/blocked", HTTP_GET, handleBlocked);
  server.on("/api/domains", HTTP_GET, handleDomains);
  server.on("/api/domain/add", HTTP_POST, handleDomainAdd);
  server.on("/api/domain/remove", HTTP_POST, handleDomainRemove);
  server.on("/api/connect", HTTP_POST, handleConnect);
  server.on("/api/name", HTTP_POST, handleName);
  server.on("/api/block", HTTP_POST, []() { handleBlock(true); });
  server.on("/api/allow", HTTP_POST, []() { handleBlock(false); });
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
  server.begin();
  dnsUdp.begin(53);
  dnsForwardUdp.begin(0);
  Serial.println("DNS filter listening on UDP/53");

  if (upstreamSSID.length()) {
    WiFi.begin(upstreamSSID.c_str(), upstreamPASS.c_str());
  }
  checkInternet();
}

void loop() {
  server.handleClient();
  processDnsRequests();

  if (millis() - lastBlockCheck > 1500) {
    lastBlockCheck = millis();
    enforceBlockList();
  }

  if (millis() - lastNaptCheck > 5000) {
    lastNaptCheck = millis();
    if (WiFi.status() == WL_CONNECTED && !naptEnabled) updateNapt();
    if (WiFi.status() != WL_CONNECTED) naptEnabled = false;
  }

  if (millis() - lastInternetCheck > 30000) {
    lastInternetCheck = millis();
    checkInternet();
  }

  delay(2);
}