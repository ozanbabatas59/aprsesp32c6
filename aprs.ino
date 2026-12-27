#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include "web_ui.h"

// =====================================
// VARSAYILAN AYARLAR (ILK KURULUM)
// =====================================
static const char* DEF_WIFI_SSID = "Wifi Adı";
static const char* DEF_WIFI_PASS = "Wifi Sifresi";
static const char* DEF_SERVER    = "87.192.37.56";
static const uint16_t DEF_PORT   = 14580;
static const char* DEF_CALLSIGN  = "Cagri İsareti";
static const char* DEF_SSID      = "-6";
static const char* DEF_APRS_PASS = "22011";
static const char* DEF_LAT       = "4109.64N";
static const char* DEF_LON       = "02748.06E";
static const char* DEF_COMMENT   = "https://www.qrz.com/db/ta1xxx";
static const char  DEF_SYM_PRI   = '/';
static const char  DEF_SYM_SEC   = '-';
static const uint32_t DEF_DELAY  = 600;

struct Config {
  String wifiSsid;
  String wifiPass;
  String server;
  uint16_t port;
  String callsign;
  String ssid;
  String aprsPass;
  String lat;
  String lon;
  String comment;
  char symPri;
  char symSec;
  uint32_t delaySec;
};

struct MsgEntry {
  String dir;   // "IN" veya "OUT"
  String from;
  String to;
  String text;
  unsigned long ageSec;
};

static const int MAX_MSG_LOG = 30;
MsgEntry msgLog[MAX_MSG_LOG];
int msgLogCount = 0;

Config cfg;
Preferences prefs;
WebServer server(80);

volatile unsigned long lastBeaconMs = 0;
volatile bool firstBeaconDone = false;
volatile bool beaconInProgress = false;
String lastStatus = "Hazir";
String lastServerResp = "-";
String lastSentPacket = "-";
unsigned long msgCounter = 1;

String jsonEscape(const String& s) {
  String out;
  out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '\\') out += "\\\\";
    else if (c == '"') out += "\\\"";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else out += c;
  }
  return out;
}

String buildStation() {
  String st = cfg.callsign;
  st.trim();
  st.toUpperCase();
  String ss = cfg.ssid;
  ss.trim();
  ss.toUpperCase();
  return st + ss;
}

bool isValidCallsign(const String& s) {
  if (s.length() < 3 || s.length() > 9) return false;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c == '-');
    if (!ok) return false;
  }
  return true;
}

bool isValidAprsCoord(const String& s, bool isLat) {
  size_t expectedLen = isLat ? 8 : 9;
  if (s.length() != expectedLen) return false;
  char hemi = s[expectedLen - 1];
  if (isLat && hemi != 'N' && hemi != 'S') return false;
  if (!isLat && hemi != 'E' && hemi != 'W') return false;
  size_t dotPos = isLat ? 4 : 5;
  if (s[dotPos] != '.') return false;
  for (size_t i = 0; i < expectedLen - 1; i++) {
    if (i == dotPos) continue;
    if (s[i] < '0' || s[i] > '9') return false;
  }
  return true;
}

String sanitizeComment(String s) {
  s.replace("\r", " ");
  s.replace("\n", " ");
  s.trim();
  if (s.length() > 80) s = s.substring(0, 80);
  return s;
}

String extractJsonField(const String& body, const String& key) {
  String pat = "\"" + key + "\"";
  int p = body.indexOf(pat);
  if (p < 0) return "";
  int colon = body.indexOf(':', p + pat.length());
  if (colon < 0) return "";
  int q1 = body.indexOf('"', colon + 1);
  int nextComma = body.indexOf(',', colon + 1);
  int nextBrace = body.indexOf('}', colon + 1);
  int limit = body.length();
  if (nextComma >= 0 && nextComma < limit) limit = nextComma;
  if (nextBrace >= 0 && nextBrace < limit) limit = nextBrace;

  if (q1 < 0 || q1 > limit) {
    int start = colon + 1;
    while (start < limit && (body[start] == ' ' || body[start] == '\t')) start++;
    int end = start;
    if (end < limit && body[end] == '-') end++;
    while (end < limit && isDigit(body[end])) end++;
    return body.substring(start, end);
  }

  String out;
  for (int i = q1 + 1; i < (int)body.length(); i++) {
    char c = body[i];
    if (c == '\\' && i + 1 < (int)body.length()) {
      out += body[++i];
    } else if (c == '"') {
      break;
    } else {
      out += c;
    }
  }
  return out;
}

void pushMsgLog(const String& dir, const String& from, const String& to, const String& text) {
  for (int i = MAX_MSG_LOG - 1; i > 0; i--) {
    msgLog[i] = msgLog[i - 1];
  }
  msgLog[0] = {dir, from, to, text, millis() / 1000UL};
  if (msgLogCount < MAX_MSG_LOG) msgLogCount++;
}

void parseIncomingAprsLine(const String& line) {
  if (line.length() == 0 || line.startsWith("#")) return;
  int gt = line.indexOf('>');
  int dcolon = line.indexOf("::");
  if (gt <= 0 || dcolon <= gt) return;

  String src = line.substring(0, gt);
  src.trim();
  String after = line.substring(dcolon + 2);
  int colon2 = after.indexOf(':');
  if (colon2 < 0) return;

  String target = after.substring(0, colon2);
  target.trim();
  target.toUpperCase();

  String myStation = buildStation();
  if (target != myStation) return;

  String payload = after.substring(colon2 + 1);
  payload.trim();
  int brace = payload.lastIndexOf('{');
  if (brace > 0) {
    payload = payload.substring(0, brace);
    payload.trim();
  }
  if (payload.length() > 0) {
    pushMsgLog("IN", src, target, payload);
  }
}

void loadConfig() {
  prefs.begin("aprs_cfg", true);
  cfg.wifiSsid = prefs.getString("w_ssid", DEF_WIFI_SSID);
  cfg.wifiPass = prefs.getString("w_pass", DEF_WIFI_PASS);
  cfg.server   = prefs.getString("srv", DEF_SERVER);
  cfg.port     = prefs.getUShort("port", DEF_PORT);
  cfg.callsign = prefs.getString("call", DEF_CALLSIGN);
  cfg.ssid     = prefs.getString("ssid", DEF_SSID);
  cfg.aprsPass = prefs.getString("a_pass", DEF_APRS_PASS);
  cfg.lat      = prefs.getString("lat", DEF_LAT);
  cfg.lon      = prefs.getString("lon", DEF_LON);
  cfg.comment  = prefs.getString("cmt", DEF_COMMENT);
  cfg.symPri   = (char)prefs.getUChar("sp", (uint8_t)DEF_SYM_PRI);
  cfg.symSec   = (char)prefs.getUChar("ss", (uint8_t)DEF_SYM_SEC);
  cfg.delaySec = prefs.getUInt("dly", DEF_DELAY);
  prefs.end();
}

void saveConfig() {
  prefs.begin("aprs_cfg", false);
  prefs.putString("w_ssid", cfg.wifiSsid);
  prefs.putString("w_pass", cfg.wifiPass);
  prefs.putString("srv", cfg.server);
  prefs.putUShort("port", cfg.port);
  prefs.putString("call", cfg.callsign);
  prefs.putString("ssid", cfg.ssid);
  prefs.putString("a_pass", cfg.aprsPass);
  prefs.putString("lat", cfg.lat);
  prefs.putString("lon", cfg.lon);
  prefs.putString("cmt", cfg.comment);
  prefs.putUChar("sp", (uint8_t)cfg.symPri);
  prefs.putUChar("ss", (uint8_t)cfg.symSec);
  prefs.putUInt("dly", cfg.delaySec);
  prefs.end();
}

void ensureWiFi(uint32_t timeoutMs = 15000) {
  if (WiFi.status() == WL_CONNECTED) return;

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeoutMs) {
    server.handleClient();
    delay(100);
  }
}

bool aprsConnectAndLogin(WiFiClient& c, String& respOut, const String& filterCall = "") {
  c.setTimeout(3000);
  if (!c.connect(cfg.server.c_str(), cfg.port)) {
    respOut = "TCP baglanti hatasi";
    return false;
  }

  String station = buildStation();
  String login = "user " + station + " pass " + cfg.aprsPass + " vers ESP32C6-APRS 1.4";
  if (filterCall.length() > 0) {
    login += " filter m/" + filterCall;
  }
  login += "\r\n";
  c.print(login);

  unsigned long start = millis();
  respOut = "";
  while (millis() - start < 2500) {
    while (c.available()) {
      String line = c.readStringUntil('\n');
      line.trim();
      if (line.length() > 0) {
        if (respOut.length() > 0) respOut += " | ";
        respOut += line;
        parseIncomingAprsLine(line);
      }
    }
    server.handleClient();
    delay(10);
  }
  return c.connected();
}

bool sendAprsBeacon() {
  if (WiFi.status() != WL_CONNECTED) {
    ensureWiFi(8000);
    if (WiFi.status() != WL_CONNECTED) {
      lastStatus = "WiFi baglantisi yok";
      return false;
    }
  }

  beaconInProgress = true;
  WiFiClient c;
  String loginResp;
  String station = buildStation();

  if (!aprsConnectAndLogin(c, loginResp, station)) {
    c.stop();
    lastServerResp = loginResp;
    lastStatus = "APRS baglanti basarisiz";
    beaconInProgress = false;
    return false;
  }

  String packet = station + ">APRS,TCPIP*:=" + cfg.lat + cfg.symPri + cfg.lon + cfg.symSec + sanitizeComment(cfg.comment);
  c.print(packet + "\r\n");
  lastSentPacket = packet;

  unsigned long start = millis();
  String tailResp;
  while (millis() - start < 1800) {
    while (c.available()) {
      String line = c.readStringUntil('\n');
      line.trim();
      if (line.length() > 0) {
        if (tailResp.length() > 0) tailResp += " | ";
        tailResp += line;
        parseIncomingAprsLine(line);
      }
    }
    server.handleClient();
    delay(10);
  }
  c.stop();

  lastServerResp = tailResp.length() > 0 ? tailResp : loginResp;
  lastStatus = (loginResp.indexOf("verified") >= 0) ? "Dogrulandi ve gonderildi" : "Gonderildi (dogrulama kontrol edin)";
  lastBeaconMs = millis();
  firstBeaconDone = true;
  beaconInProgress = false;
  return true;
}

bool sendAprsMessage(const String& targetRaw, const String& textRaw, String& statusMsg) {
  String target = targetRaw;
  target.trim();
  target.toUpperCase();
  if (!isValidCallsign(target)) {
    statusMsg = "Gecersiz hedef cagri isareti";
    return false;
  }

  String text = textRaw;
  text.replace("\r", " ");
  text.replace("\n", " ");
  text.trim();
  if (text.length() == 0 || text.length() > 67) {
    statusMsg = "Mesaj 1-67 karakter olmali";
    return false;
  }

  if (WiFi.status() != WL_CONNECTED) {
    ensureWiFi(8000);
    if (WiFi.status() != WL_CONNECTED) {
      statusMsg = "WiFi baglantisi yok";
      return false;
    }
  }

  char paddedTarget[10];
  snprintf(paddedTarget, sizeof(paddedTarget), "%-9s", target.c_str());

  String station = buildStation();
  String idStr = String(msgCounter++);
  String packet = station + ">APRS,TCPIP*::" + String(paddedTarget) + ":" + text + "{" + idStr;

  WiFiClient c;
  String loginResp;
  if (!aprsConnectAndLogin(c, loginResp, station)) {
    c.stop();
    statusMsg = "APRS baglanti hatasi: " + loginResp;
    return false;
  }

  c.print(packet + "\r\n");
  lastSentPacket = packet;

  unsigned long start = millis();
  String resp;
  while (millis() - start < 1800) {
    while (c.available()) {
      String line = c.readStringUntil('\n');
      line.trim();
      if (line.length() > 0) {
        resp += line + " ";
        parseIncomingAprsLine(line);
      }
    }
    server.handleClient();
    delay(10);
  }
  c.stop();

  pushMsgLog("OUT", station, target, text);
  lastServerResp = resp.length() > 0 ? resp : loginResp;
  statusMsg = "Mesaj APRS-IS uzerinden gonderildi (#" + idStr + ")";
  return true;
}

void sendJson(int code, const String& body) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", body);
}

void handleRoot() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html; charset=utf-8", String(INDEX_HTML));
}

void handleGetConfig() {
  String json = "{";
  json += "\"callsign\":\"" + jsonEscape(cfg.callsign) + "\",";
  json += "\"ssid\":\"" + jsonEscape(cfg.ssid) + "\",";
  json += "\"server\":\"" + jsonEscape(cfg.server) + "\",";
  json += "\"port\":" + String(cfg.port) + ",";
  json += "\"lat\":\"" + jsonEscape(cfg.lat) + "\",";
  json += "\"lon\":\"" + jsonEscape(cfg.lon) + "\",";
  json += "\"comment\":\"" + jsonEscape(cfg.comment) + "\",";
  json += "\"symPri\":\"" + String(cfg.symPri) + "\",";
  json += "\"symSec\":\"" + String(cfg.symSec) + "\",";
  json += "\"delaySec\":" + String(cfg.delaySec) + ",";
  json += "\"wifiSsid\":\"" + jsonEscape(cfg.wifiSsid) + "\"";
  json += "}";
  sendJson(200, json);
}

void handlePostConfig() {
  String body = server.arg("plain");
  String call = extractJsonField(body, "callsign");
  call.trim();
  call.toUpperCase();
  String ss = extractJsonField(body, "ssid");
  ss.trim();
  ss.toUpperCase();
  String lat = extractJsonField(body, "lat");
  lat.trim();
  lat.toUpperCase();
  String lon = extractJsonField(body, "lon");
  lon.trim();
  lon.toUpperCase();

  if (!isValidCallsign(call)) {
    sendJson(400, "{\"message\":\"Gecersiz cagri isareti\"}");
    return;
  }
  if (!isValidAprsCoord(lat, true) || !isValidAprsCoord(lon, false)) {
    sendJson(400, "{\"message\":\"Koordinat formati DDMM.MMN / DDDMM.MME olmali\"}");
    return;
  }

  String srv = extractJsonField(body, "server");
  srv.trim();
  String portStr = extractJsonField(body, "port");
  portStr.trim();
  long portLong = portStr.toInt();
  uint32_t dly = (uint32_t)extractJsonField(body, "delaySec").toInt();

  if (srv.length() == 0 || portLong <= 0 || portLong > 65535) {
    sendJson(400, "{\"message\":\"Sunucu veya port gecersiz\"}");
    return;
  }
  uint16_t port = (uint16_t)portLong;
  if (dly < 60) dly = 60;
  if (dly > 86400) dly = 86400;

  String aprsPass = extractJsonField(body, "aprsPass");
  String wifiSsid = extractJsonField(body, "wifiSsid");
  String wifiPass = extractJsonField(body, "wifiPass");
  String comment  = sanitizeComment(extractJsonField(body, "comment"));
  String sp = extractJsonField(body, "symPri");
  String sc = extractJsonField(body, "symSec");

  bool wifiChanged = (wifiSsid.length() > 0 && wifiSsid != cfg.wifiSsid) || (wifiPass.length() > 0);

  cfg.callsign = call;
  cfg.ssid     = ss;
  if (aprsPass.length() > 0) cfg.aprsPass = aprsPass;
  cfg.server   = srv;
  cfg.port     = port;
  cfg.lat      = lat;
  cfg.lon      = lon;
  cfg.comment  = comment;
  if (sp.length() > 0) cfg.symPri = sp[0];
  if (sc.length() > 0) cfg.symSec = sc[0];
  cfg.delaySec = dly;
  if (wifiSsid.length() > 0) cfg.wifiSsid = wifiSsid;
  if (wifiPass.length() > 0) cfg.wifiPass = wifiPass;

  saveConfig();

  if (wifiChanged) {
    WiFi.disconnect();
    ensureWiFi(12000);
  }
  sendJson(200, "{\"message\":\"Ayarlar kaydedildi\"}");
}

void handlePostBeacon() {
  bool ok = sendAprsBeacon();
  String json = String("{\"message\":\"") + jsonEscape(lastStatus) + "\"}";
  sendJson(ok ? 200 : 502, json);
}

void handlePostMessage() {
  String body = server.arg("plain");
  String target = extractJsonField(body, "target");
  String text   = extractJsonField(body, "text");
  String statusMsg;
  bool ok = sendAprsMessage(target, text, statusMsg);
  String json = String("{\"message\":\"") + jsonEscape(statusMsg) + "\"}";
  sendJson(ok ? 200 : 400, json);
}

void handleGetMessages() {
  String station = buildStation();
  unsigned long nowSec = millis() / 1000UL;
  String json = "{\"station\":\"" + jsonEscape(station) + "\",";
  json += "\"aprsFiUrl\":\"https://aprs.fi/?c=message&call=" + jsonEscape(station) + "\",";
  json += "\"items\":[";
  for (int i = 0; i < msgLogCount; i++) {
    if (i > 0) json += ",";
    unsigned long ago = (nowSec >= msgLog[i].ageSec) ? (nowSec - msgLog[i].ageSec) : 0;
    json += "{";
    json += "\"dir\":\"" + jsonEscape(msgLog[i].dir) + "\",";
    json += "\"from\":\"" + jsonEscape(msgLog[i].from) + "\",";
    json += "\"to\":\"" + jsonEscape(msgLog[i].to) + "\",";
    json += "\"text\":\"" + jsonEscape(msgLog[i].text) + "\",";
    json += "\"agoSec\":" + String(ago);
    json += "}";
  }
  json += "]}";
  sendJson(200, json);
}

void handleStatus() {
  unsigned long now = millis();
  unsigned long intervalMs = cfg.delaySec * 1000UL;
  unsigned long remSec = 0;
  if (firstBeaconDone && (now - lastBeaconMs) < intervalMs) {
    remSec = (intervalMs - (now - lastBeaconMs)) / 1000UL;
  }

  String json = "{";
  json += "\"status\":\"" + jsonEscape(beaconInProgress ? "Gonderiliyor..." : lastStatus) + "\",";
  json += "\"remainingSec\":" + String(remSec) + ",";
  json += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
  json += "\"lastPacket\":\"" + jsonEscape(lastSentPacket) + "\",";
  json += "\"lastResp\":\"" + jsonEscape(lastServerResp) + "\"";
  json += "}";
  sendJson(200, json);
}

void setup() {
  Serial.begin(115200);
  delay(500);

  loadConfig();
  ensureWiFi(20000);

  if (MDNS.begin("aprs")) {
    MDNS.addService("http", "tcp", 80);
  }

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/config", HTTP_GET, handleGetConfig);
  server.on("/api/config", HTTP_POST, handlePostConfig);
  server.on("/api/beacon", HTTP_POST, handlePostBeacon);
  server.on("/api/message", HTTP_POST, handlePostMessage);
  server.on("/api/messages", HTTP_GET, handleGetMessages);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.begin();

  if (WiFi.status() == WL_CONNECTED) {
    sendAprsBeacon();
  }
}

void loop() {
  server.handleClient();

  unsigned long now = millis();
  unsigned long intervalMs = cfg.delaySec * 1000UL;

  if (!beaconInProgress && (!firstBeaconDone || (now - lastBeaconMs) >= intervalMs)) {
    sendAprsBeacon();
  }
}
