/*
  ESP32-C6 SuperMini - APRS-IS istasyonu
  AP/STA gorunurluk, NVS kayit, gecikmeli Wi-Fi/AP uygulama,
  parcali HTML gonderimi ve beacon yorumu (+ / - / ozel isaret) duzeltmeleri.

  Gerekenler:
    - ESP32 Arduino Core (ESP32-C6 destekli guncel surum)
    - Preferences, WiFi, WebServer, DNSServer, nvs_flash

  Guvenlik notu:
    Web sunucusu HTTP kullanir; HTTPS/TLS yoktur. Yalnizca guvendiginiz
    yerel agda veya WPA2 korumali hotspot'ta kullanin.
    APRS passcode ve Wi-Fi parolasi NVS'de duz metin saklanir.
    Bu yazilim RF verici degildir; yalnizca APRS-IS kullanir.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <WiFiClient.h>
#include <Preferences.h>
#include <DNSServer.h>
#include <esp_system.h>
#include <nvs_flash.h>
#include <math.h>
#include <algorithm>

static const char* AP_PREFIX = "APRS-C6-KURULUM";
static const char* APRS_HOST = "euro.aprs2.net";
static const uint16_t APRS_PORT = 14580;
static const uint32_t BEACON_INTERVAL_MS = 7UL * 60UL * 1000UL;
static const uint32_t WIFI_RETRY_MS = 15000;
static const uint32_t APRS_RETRY_MS = 15000;
static const size_t MAX_LOG_CHARS = 3500;

WebServer server(80);
WiFiClient aprsClient;
Preferences prefs;
DNSServer dnsServer;

struct Settings {
  String ssid;
  String wifiPassword;
  String callsign;
  String passcode;
  String comment;
  String adminPassword;
  String apPassword;
  String operatorName;
  String replyText;
  double lat = 41.15920;
  double lon = 27.80000;
  bool beaconEnabled = true;
  bool autoReplyEnabled = false;
  bool hotspotEnabled = true;
};

Settings cfg;
bool configured = false;
bool aprsConnected = false;
bool dnsRunning = false;
bool pendingWifiApply = false;
bool pendingFactoryReset = false;
uint32_t pendingWifiApplyMs = 0;
uint32_t pendingFactoryResetMs = 0;
String lastStatus = "Ilk kurulum bekleniyor";
String lastPacket;
String lastMessage;
String lastMessageFrom;
String messageLog;
String rxLine;
uint32_t lastBeaconMs = 0;
uint32_t lastWifiAttemptMs = 0;
uint32_t lastAprsAttemptMs = 0;
uint32_t lastDiagPrintMs = 0;

String htmlEscape(const String& in) {
  String out = in;
  out.replace("&", "&amp;");
  out.replace("<", "&lt;");
  out.replace(">", "&gt;");
  out.replace("\"", "&quot;");
  out.replace("'", "&#39;");
  return out;
}

String urlDecode(const String& in) {
  String out;
  out.reserve(in.length());
  for (size_t i = 0; i < in.length(); ++i) {
    if (in[i] == '+') out += ' ';
    else if (in[i] == '%' && i + 2 < in.length()) {
      char hex[3] = { in[i + 1], in[i + 2], 0 };
      char* end = nullptr;
      long v = strtol(hex, &end, 16);
      if (end && *end == '\0') { out += (char)v; i += 2; }
      else out += in[i];
    } else out += in[i];
  }
  return out;
}

String argValue(const char* key, const String& fallback = "") {
  return server.hasArg(key) ? urlDecode(server.arg(key)) : fallback;
}

bool validCallsign(const String& s) {
  if (s.length() < 3 || s.length() > 9) return false;
  int dash = 0;
  for (size_t i = 0; i < s.length(); ++i) {
    char c = s[i];
    if (c == '-') { if (++dash > 1 || i == 0 || i == s.length() - 1) return false; }
    else if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               (c >= '0' && c <= '9'))) return false;
  }
  return true;
}

bool validPasscode(const String& s) {
  if (s.length() != 5) return false;
  for (size_t i = 0; i < s.length(); ++i)
    if (!isDigit(s[i])) return false;
  return true;
}

bool validText(const String& s, size_t maxLen) {
  if (s.length() > maxLen) return false;
  for (size_t i = 0; i < s.length(); ++i) {
    uint8_t c = (uint8_t)s[i];
    if (c < 32 || c == 127) return false;
  }
  return true;
}

String makeApPassword() {
  return String("c1234567");
}

void addSecurityHeaders() {
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.sendHeader("X-Frame-Options", "DENY");
  server.sendHeader("Referrer-Policy", "no-referrer");
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Content-Security-Policy",
    "default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; base-uri 'none'; frame-ancestors 'none'");
}

void streamHeader(const String& title) {
  addSecurityHeaders();
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html; charset=utf-8", "");
  server.sendContent(
    "<!doctype html><html lang='tr'><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<meta name='theme-color' content='#101827'><title>" + htmlEscape(title) +
    "</title><style>"
    "*{box-sizing:border-box}body{margin:0;background:#0b1220;color:#e8eef7;"
    "font:15px system-ui,Arial,sans-serif;padding:16px}.wrap{max-width:900px;margin:auto}"
    "header{padding:10px 0 16px}h1{font-size:22px;margin:0}h2{font-size:18px;margin:0 0 12px}"
    ".muted{color:#9aabc0;font-size:13px}.card{background:#152235;border:1px solid #263a54;"
    "border-radius:14px;padding:16px;margin:12px 0;overflow-wrap:anywhere}"
    ".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(220px,1fr));gap:12px}"
    "label{display:block;margin:10px 0 4px;color:#cbd7e6}input,textarea,select{width:100%;"
    "padding:11px;border:1px solid #3a506d;border-radius:9px;background:#0d1828;color:#fff;"
    "font:inherit}input[type=checkbox]{width:auto;transform:scale(1.15);margin-right:8px}"
    "button,.btn{display:inline-block;border:0;border-radius:9px;padding:10px 14px;"
    "background:#1687d4;color:#fff;text-decoration:none;font:inherit;cursor:pointer;margin:4px 4px 4px 0}"
    ".secondary{background:#34465d}.danger{background:#a83242}.stat{font-size:19px;font-weight:650}"
    "pre{white-space:pre-wrap;overflow-wrap:anywhere;background:#0d1828;padding:12px;border-radius:8px}"
    ".notice{padding:12px;border-radius:9px;background:#20364c;color:#d9edff}"
    "</style></head><body><div class='wrap'><header><h1>ESP32-C6 APRS-IS</h1>"
    "<div class='muted'>Turkce arayuz · APRS-IS</div></header>");
}

void streamFooter() {
  server.sendContent("<footer class='muted' style='padding:14px 2px'>ESP32-C6 SuperMini</footer></div></body></html>");
  server.sendContent("");
}

void sendSimplePage(int code, const String& title, const String& body) {
  addSecurityHeaders();
  String html = "<!doctype html><html lang='tr'><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'><title>" +
    htmlEscape(title) + "</title><style>"
    "body{margin:0;background:#0b1220;color:#e8eef7;font:15px system-ui,Arial,sans-serif;padding:18px}"
    ".card{max-width:720px;margin:auto;background:#152235;border:1px solid #263a54;border-radius:14px;padding:18px}"
    ".btn{display:inline-block;margin-top:12px;padding:10px 14px;border-radius:9px;background:#1687d4;color:#fff;text-decoration:none}"
    "</style></head><body><div class='card'>" + body + "</div></body></html>";
  server.send(code, "text/html; charset=utf-8", html);
}

bool requireAuth() {
  if (!configured || cfg.adminPassword.length() == 0) return true;
  if (server.authenticate("admin", cfg.adminPassword.c_str())) return true;
  server.requestAuthentication(BASIC_AUTH, "APRS-C6", "Yonetici girisi gerekli");
  return false;
}

void appendLog(const String& line) {
  messageLog += line + "\n";
  if (messageLog.length() > MAX_LOG_CHARS)
    messageLog.remove(0, messageLog.length() - MAX_LOG_CHARS);
  prefs.begin("aprs", false);
  prefs.putString("msglog", messageLog);
  prefs.end();
}

void loadSettings() {
  prefs.begin("aprs", true);
  configured = prefs.getBool("configured", false);
  cfg.ssid = prefs.getString("ssid", "");
  cfg.wifiPassword = prefs.getString("wpass", "");
  cfg.callsign = prefs.getString("call", "");
  cfg.passcode = prefs.getString("pass", "");
  cfg.comment = prefs.getString("comment", "ESP32-C6 APRS-IS istasyonu");
  cfg.adminPassword = prefs.getString("admin", "");
  cfg.apPassword = prefs.getString("appass", "");
  cfg.operatorName = prefs.getString("operator", "");
  cfg.replyText = prefs.getString("reply", "Mesajiniz alindi, tesekkurler.");
  cfg.lat = prefs.getDouble("lat", 41.15920);
  cfg.lon = prefs.getDouble("lon", 27.80000);
  cfg.beaconEnabled = prefs.getBool("beacon", true);
  cfg.autoReplyEnabled = prefs.getBool("autoreply", false);
  cfg.hotspotEnabled = prefs.getBool("hotspot", true);
  messageLog = prefs.getString("msglog", "");
  bool hotspotDefaultApplied = prefs.getBool("apdef5", false);
  prefs.end();

  if (!hotspotDefaultApplied || cfg.apPassword.length() < 8) {
    cfg.apPassword = makeApPassword();
    prefs.begin("aprs", false);
    prefs.putString("appass", cfg.apPassword);
    prefs.putBool("apdef5", true);
    prefs.end();
  }
}

bool saveSettings() {
  prefs.begin("aprs", false);
  prefs.putString("ssid", cfg.ssid);
  prefs.putString("wpass", cfg.wifiPassword);
  prefs.putString("call", cfg.callsign);
  prefs.putString("pass", cfg.passcode);
  prefs.putString("comment", cfg.comment);
  prefs.putString("admin", cfg.adminPassword);
  prefs.putString("appass", cfg.apPassword);
  prefs.putString("operator", cfg.operatorName);
  prefs.putString("reply", cfg.replyText);
  prefs.putDouble("lat", cfg.lat);
  prefs.putDouble("lon", cfg.lon);
  prefs.putBool("beacon", cfg.beaconEnabled);
  prefs.putBool("autoreply", cfg.autoReplyEnabled);
  prefs.putBool("hotspot", cfg.hotspotEnabled);
  size_t w = prefs.putBool("configured", configured);
  prefs.end();
  return w > 0;
}

String aprsLatitude(double lat) {
  char b[16];
  double a = fabs(lat);
  int deg = (int)a;
  double mins = (a - deg) * 60.0;
  if (mins >= 59.9995) { deg++; mins = 0; }
  snprintf(b, sizeof(b), "%02d%05.2f%c", deg, mins, lat >= 0 ? 'N' : 'S');
  return String(b);
}

String aprsLongitude(double lon) {
  char b[16];
  double a = fabs(lon);
  int deg = (int)a;
  double mins = (a - deg) * 60.0;
  if (mins >= 59.9995) { deg++; mins = 0; }
  snprintf(b, sizeof(b), "%03d%05.2f%c", deg, mins, lon >= 0 ? 'E' : 'W');
  return String(b);
}

String cleanPacketText(String s, size_t maxLen) {
  String out;
  out.reserve(std::min(s.length(), maxLen));
  for (size_t i = 0; i < s.length() && out.length() < maxLen; ++i) {
    char c = s[i];
    if (c == '\r' || c == '\n' || c == '|') c = '/';
    if ((uint8_t)c >= 32 && (uint8_t)c != 127) out += c;
  }
  return out;
}

bool connectAprs() {
  if (WiFi.status() != WL_CONNECTED || !configured) return false;
  if (aprsClient.connected()) return true;
  aprsClient.stop();
  aprsClient.setTimeout(1500);
  lastAprsAttemptMs = millis();
  if (!aprsClient.connect(APRS_HOST, APRS_PORT)) {
    aprsConnected = false;
    lastStatus = "APRS-IS sunucusuna baglanilamadi";
    return false;
  }
  String login = "user " + cfg.callsign + " pass " + cfg.passcode +
                 " vers ESP32C6-APRS 2.4\r\n";
  if (aprsClient.print(login) != login.length()) {
    aprsClient.stop();
    lastStatus = "APRS giris bilgisi gonderilemedi";
    return false;
  }
  uint32_t start = millis();
  String response;
  while (millis() - start < 1800) {
    while (aprsClient.available()) {
      char c = (char)aprsClient.read();
      if (c == '\n') {
        response.trim();
        if (response.indexOf("# logresp ") >= 0) {
          if (response.indexOf(" verified") >= 0) {
            aprsConnected = true;
            lastStatus = "APRS-IS girisi dogrulandi";
            return true;
          }
          if (response.indexOf(" unverified") >= 0) {
            aprsClient.stop();
            aprsConnected = false;
            lastStatus = "APRS passcode dogrulanmadi";
            return false;
          }
        }
        response = "";
      } else if (c != '\r' && response.length() < 250) response += c;
    }
    delay(5);
  }
  aprsClient.stop();
  aprsConnected = false;
  lastStatus = "APRS sunucusundan giris yaniti alinmadi";
  return false;
}

bool sendAprsLine(const String& line) {
  if (line.length() > 250 || line.indexOf('\r') >= 0 || line.indexOf('\n') >= 0)
    return false;
  if (!connectAprs()) return false;
  size_t expected = line.length() + 2;
  size_t written = aprsClient.print(line + "\r\n");
  if (written != expected) {
    aprsClient.stop();
    aprsConnected = false;
    lastStatus = "APRS paket gonderimi tamamlanamadi";
    return false;
  }
  lastPacket = line;
  lastStatus = "Paket APRS-IS TCP baglantisina yazildi";
  Serial.println("APRS TX: " + line);
  return true;
}

bool sendBeacon() {
  if (!cfg.beaconEnabled || !configured) return false;
  if (!isfinite(cfg.lat) || !isfinite(cfg.lon) ||
      cfg.lat < -90 || cfg.lat > 90 || cfg.lon < -180 || cfg.lon > 180) {
    lastStatus = "Koordinatlar gecersiz";
    return false;
  }
  String packet = cfg.callsign + ">APESP,TCPIP*:" + "=" +
    aprsLatitude(cfg.lat) + "/" + aprsLongitude(cfg.lon) + "&" +
    cleanPacketText(cfg.comment, 60);
  bool ok = sendAprsLine(packet);
  if (ok) lastBeaconMs = millis();
  return ok;
}

bool sendAprsMessage(const String& toRaw, const String& textRaw) {
  String to = toRaw;
  to.trim();
  to.toUpperCase();
  if (!validCallsign(to) || textRaw.length() == 0 || textRaw.length() > 67) return false;
  String body = cleanPacketText(textRaw, 67);
  String padded = to;
  while (padded.length() < 9) padded += " ";
  String packet = cfg.callsign + ">APESP,TCPIP*::" + padded + ":" + body;
  return sendAprsLine(packet);
}

void handleAprsLine(String line) {
  line.trim();
  int marker = line.indexOf("::");
  int gt = line.indexOf('>');
  if (marker < 0 || gt <= 0 || gt > marker) return;
  int colon = line.indexOf(':', marker + 2);
  if (colon < 0) return;
  String to = line.substring(marker + 2, colon);
  to.trim();
  String baseCall = cfg.callsign;
  int dash = baseCall.indexOf('-');
  if (dash >= 0) baseCall = baseCall.substring(0, dash);
  if (to != cfg.callsign && to != baseCall) return;
  String from = line.substring(0, gt);
  String body = line.substring(colon + 1);
  if (body.length() > 100) body = body.substring(0, 100);
  lastMessageFrom = from;
  lastMessage = body;
  appendLog(from + " -> " + to + ": " + body);
  if (cfg.autoReplyEnabled && from != cfg.callsign)
    sendAprsMessage(from, cfg.replyText);
}

void pollAprs() {
  if (!aprsClient.connected()) {
    aprsConnected = false;
    if (WiFi.status() == WL_CONNECTED &&
        millis() - lastAprsAttemptMs > APRS_RETRY_MS) connectAprs();
    return;
  }
  while (aprsClient.available()) {
    char c = (char)aprsClient.read();
    if (c == '\n') {
      handleAprsLine(rxLine);
      rxLine = "";
    } else if (c != '\r') {
      if (rxLine.length() < 500) rxLine += c;
      else rxLine = "";
    }
  }
}

void startHotspot() {
  if (cfg.apPassword.length() < 8) cfg.apPassword = makeApPassword();
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  WiFi.softAPdisconnect(false);
  bool apOk = WiFi.softAP(AP_PREFIX, cfg.apPassword.c_str(), 1, 0, 4);
  delay(150);
  IPAddress ip = WiFi.softAPIP();
  if (!apOk || ip == IPAddress(0, 0, 0, 0)) {
    lastStatus = "Hotspot baslatilamadi (parola/RF kontrol)";
    Serial.println("AP ERROR: softAP basarisiz");
    return;
  }
  if (dnsRunning) dnsServer.stop();
  dnsServer.start(53, "*", ip);
  dnsRunning = true;
  lastStatus = "Kurulum hotspotu etkin: " + ip.toString();
  Serial.printf("AP OK: %s IP=%s CH=%d\n", AP_PREFIX, ip.toString().c_str(), WiFi.channel());
}

void stopHotspot() {
  if (dnsRunning) { dnsServer.stop(); dnsRunning = false; }
  WiFi.softAPdisconnect(true);
  WiFi.mode(WiFi.status() == WL_CONNECTED ? WIFI_STA : WIFI_OFF);
}

void connectWifi() {
  if (cfg.ssid.length() == 0) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(cfg.ssid.c_str(), cfg.wifiPassword.c_str());
  lastWifiAttemptMs = millis();
  if (cfg.hotspotEnabled) startHotspot();
}

void streamSetupPage() {
  streamHeader("Ilk Kurulum");
  server.sendContent(
    "<section class='card'><h2>Ilk Kurulum</h2>"
    "<p class='notice'>Cihaz henuz yapilandirilmadi. Istasyon ve guvenlik ayarlarini tamamlayin.</p>"
    "<form method='POST' action='/setup'><div class='grid'>"
    "<div><label>Wi-Fi SSID</label><input name='ssid' maxlength='32' required></div>"
    "<div><label>Wi-Fi parolasi</label><input name='wpass' type='password' maxlength='63'></div>"
    "<div><label>Cagri isareti</label><input name='call' maxlength='9' placeholder='TA1ABC-1' required></div>"
    "<div><label>APRS-IS passcode</label><input name='pass' inputmode='numeric' maxlength='5' required></div>"
    "<div><label>Yonetici parolasi (en az 12 karakter)</label><input name='admin' type='password' minlength='12' required></div>"
    "<div><label>Beacon yorumu (+, -, / serbest)</label><input name='comment' maxlength='60' value='ESP32-C6 APRS-IS istasyonu'></div>"
    "<div><label>Enlem</label><input name='lat' type='number' step='0.000001' value='41.159200' required></div>"
    "<div><label>Boylam</label><input name='lon' type='number' step='0.000001' value='27.800000' required></div>"
    "</div><button type='submit'>Kurulumu tamamla</button></form></section>");
  streamFooter();
}

void handleRoot() {
  if (!configured) { streamSetupPage(); return; }
  if (!requireAuth()) return;
  streamHeader("Ana Sayfa");
  server.sendContent(
    "<section class='card'><h2>Istasyon Durumu</h2><div class='grid'>"
    "<div><div class='muted'>Wi-Fi</div><div class='stat'>" +
    String(WiFi.status() == WL_CONNECTED ? "Bagli" : "Bagli degil") +
    "</div><div class='muted'>STA: " + htmlEscape(WiFi.localIP().toString()) +
    " · AP: " + htmlEscape(WiFi.softAPIP().toString()) + "</div></div>"
    "<div><div class='muted'>APRS-IS</div><div class='stat'>" +
    String(aprsClient.connected() ? "TCP bagli" : "Bagli degil") + "</div></div>"
    "<div><div class='muted'>Cagri isareti</div><div class='stat'>" + htmlEscape(cfg.callsign) +
    "</div></div></div><p class='notice'>" + htmlEscape(lastStatus) + "</p>"
    "<p><b>Son paket:</b><br><code>" + htmlEscape(lastPacket) + "</code></p>"
    "<p><b>Son mesaj:</b> " + htmlEscape(lastMessageFrom) + " — " + htmlEscape(lastMessage) +
    "</p></section><section class='card'><h2>Hizli Islemler</h2>"
    "<form method='POST' action='/beacon'><button>Simdi beacon gonder</button></form>"
    "<a class='btn secondary' href='/messages'>Mesajlar</a>"
    "<a class='btn secondary' href='/settings'>Kullanici ayarlari</a></section>");
  streamFooter();
}

void handleSetupPost() {
  if (configured) { server.send(403, "text/plain", "Kurulum tamamlanmis"); return; }
  Settings n;
  n.ssid = argValue("ssid");
  n.wifiPassword = argValue("wpass");
  n.callsign = argValue("call"); n.callsign.toUpperCase();
  n.passcode = argValue("pass");
  n.adminPassword = argValue("admin");
  n.comment = argValue("comment", "ESP32-C6 APRS-IS istasyonu");
  n.lat = argValue("lat").toDouble();
  n.lon = argValue("lon").toDouble();
  n.apPassword = cfg.apPassword;
  n.hotspotEnabled = true;
  if (n.ssid.length() < 1 || n.ssid.length() > 32 ||
      n.wifiPassword.length() > 63 || !validCallsign(n.callsign) ||
      !validPasscode(n.passcode) || n.adminPassword.length() < 12 ||
      n.adminPassword.length() > 64 || !validText(n.comment, 60) ||
      !isfinite(n.lat) || !isfinite(n.lon) ||
      n.lat < -90 || n.lat > 90 || n.lon < -180 || n.lon > 180) {
    sendSimplePage(400, "Hata", "<h2>Hata</h2><p>Girilen bilgiler gecersiz.</p><a class='btn' href='/'>Geri</a>");
    return;
  }
  cfg = n;
  configured = true;
  if (!saveSettings()) {
    configured = false;
    sendSimplePage(500, "Hata", "<h2>Hata</h2><p>Ayarlar kaydedilemedi.</p><a class='btn' href='/'>Geri</a>");
    return;
  }
  pendingWifiApply = true;
  pendingWifiApplyMs = millis() + 800;
  sendSimplePage(200, "Kurulum Tamamlandi",
    "<h2>Kurulum kaydedildi</h2><p>Wi-Fi baglantisi 1 saniye icinde guncellenecek.</p><a class='btn' href='/'>Devam et</a>");
}

void handleSettingsGet() {
  if (!requireAuth()) return;
  streamHeader("Kullanici Ayarlari");
  server.sendContent(
    "<section class='card'><h2>Kullanici Ayarlari</h2><form method='POST' action='/settings'><div class='grid'>"
    "<div><label>Wi-Fi SSID</label><input name='ssid' maxlength='32' value='" + htmlEscape(cfg.ssid) + "' required></div>"
    "<div><label>Wi-Fi parolasi (bos = koru)</label><input name='wpass' type='password' maxlength='63'></div>"
    "<div><label>Cagri isareti</label><input name='call' maxlength='9' value='" + htmlEscape(cfg.callsign) + "' required></div>"
    "<div><label>Yeni APRS passcode (bos = koru)</label><input name='pass' type='password' inputmode='numeric' maxlength='5'></div>"
    "<div><label>Yeni yonetici parolasi (bos = koru)</label><input name='admin' type='password' minlength='12' maxlength='64'></div>"
    "<div><label>Hotspot parolasi (en az 8 karakter)</label><input name='appass' type='password' minlength='8' maxlength='63'></div>"
    "<div><label>Operator</label><input name='operator' maxlength='40' value='" + htmlEscape(cfg.operatorName) + "'></div>"
    "<div><label>Beacon yorumu (+, -, / serbest)</label><input name='comment' maxlength='60' value='" + htmlEscape(cfg.comment) + "'></div>"
    "<div><label>Enlem</label><input name='lat' type='number' step='0.000001' value='" + String(cfg.lat, 6) + "' required></div>"
    "<div><label>Boylam</label><input name='lon' type='number' step='0.000001' value='" + String(cfg.lon, 6) + "' required></div>"
    "<div><label>Otomatik yanit</label><input name='reply' maxlength='67' value='" + htmlEscape(cfg.replyText) + "'></div></div>");
  server.sendContent(
    "<p><label><input type='checkbox' name='beacon' value='1' " + String(cfg.beaconEnabled ? "checked" : "") + "> Beacon etkin</label>"
    "<label><input type='checkbox' name='autoreply' value='1' " + String(cfg.autoReplyEnabled ? "checked" : "") + "> Otomatik yanit etkin</label>"
    "<label><input type='checkbox' name='hotspot' value='1' " + String(cfg.hotspotEnabled ? "checked" : "") + "> Wi-Fi hotspot etkin</label></p>"
    "<button type='submit'>Ayarlari kaydet</button></form></section>"
    "<section class='card'><h2>Fabrika Ayarlari</h2><form method='POST' action='/factory'>"
    "<label>Onay icin FABRIKA yazin</label><input name='confirm' required maxlength='7'>"
    "<button class='danger' type='submit'>Fabrika ayarlarina don</button></form></section>"
    "<a class='btn secondary' href='/'>Ana sayfa</a>");
  streamFooter();
}

void handleSettingsPost() {
  if (!requireAuth()) return;
  String ssid = argValue("ssid", cfg.ssid);
  String wpass = argValue("wpass");
  String call = argValue("call", cfg.callsign); call.toUpperCase();
  String pass = argValue("pass");
  String admin = argValue("admin");
  String appass = argValue("appass");
  String comment = argValue("comment", cfg.comment);
  String reply = argValue("reply", cfg.replyText);
  String op = argValue("operator", cfg.operatorName);
  double lat = argValue("lat").toDouble();
  double lon = argValue("lon").toDouble();

  if (ssid.length() < 1 || ssid.length() > 32 || wpass.length() > 63 ||
      !validCallsign(call) || (pass.length() != 0 && !validPasscode(pass)) ||
      (admin.length() != 0 && (admin.length() < 12 || admin.length() > 64)) ||
      (appass.length() != 0 && (appass.length() < 8 || appass.length() > 63)) ||
      !validText(comment, 60) || !validText(reply, 67) || !validText(op, 40) ||
      !isfinite(lat) || !isfinite(lon) || lat < -90 || lat > 90 || lon < -180 || lon > 180) {
    sendSimplePage(400, "Hata", "<h2>Gecersiz alan</h2><p>Degisiklikler kaydedilmedi.</p><a class='btn' href='/settings'>Geri</a>");
    return;
  }

  cfg.ssid = ssid;
  if (wpass.length() != 0) cfg.wifiPassword = wpass;
  cfg.callsign = call;
  if (pass.length() != 0) cfg.passcode = pass;
  if (admin.length() != 0) cfg.adminPassword = admin;
  if (appass.length() != 0) cfg.apPassword = appass;
  cfg.comment = comment;
  cfg.replyText = reply;
  cfg.operatorName = op;
  cfg.lat = lat;
  cfg.lon = lon;
  cfg.beaconEnabled = server.hasArg("beacon");
  cfg.autoReplyEnabled = server.hasArg("autoreply");
  cfg.hotspotEnabled = server.hasArg("hotspot");

  if (!saveSettings()) {
    sendSimplePage(500, "Hata", "<h2>Hata</h2><p>Ayarlar NVS'e kaydedilemedi.</p><a class='btn' href='/settings'>Geri</a>");
    return;
  }

  pendingWifiApply = true;
  pendingWifiApplyMs = millis() + 800;
  sendSimplePage(200, "Kaydedildi",
    "<h2>Ayarlar kaydedildi</h2><p>Baglanti 1 saniye icinde guncellenecek.</p><a class='btn' href='/'>Ana sayfa</a>");
}

void handleFactoryReset() {
  if (!requireAuth()) return;
  if (argValue("confirm") != "FABRIKA") {
    sendSimplePage(400, "Iptal", "<h2>Iptal</h2><p>Onay metni hatali.</p><a class='btn' href='/settings'>Geri</a>");
    return;
  }
  pendingFactoryReset = true;
  pendingFactoryResetMs = millis() + 600;
  sendSimplePage(200, "Sifirlaniyor", "<h2>Fabrika ayarlarina donuluyor</h2><p>Cihaz yeniden baslatilacak.</p>");
}

void handleBeacon() {
  if (!requireAuth()) return;
  bool ok = sendBeacon();
  sendSimplePage(ok ? 200 : 503, "Beacon",
    "<h2>" + String(ok ? "Beacon gonderildi." : "Beacon gonderilemedi.") + "</h2><p>" +
    htmlEscape(lastStatus) + "</p><a class='btn' href='/'>Geri</a>");
}

void handleMessages() {
  if (!requireAuth()) return;
  streamHeader("Mesajlar");
  server.sendContent(
    "<section class='card'><h2>APRS Mesaji Gonder</h2><form method='POST' action='/send'>"
    "<label>Alici cagri isareti</label><input name='to' maxlength='9' placeholder='TA2ABC-7' required>"
    "<label>Mesaj (en fazla 67 karakter)</label><textarea name='msg' maxlength='67' required></textarea>"
    "<button type='submit'>Mesaji gonder</button></form></section>"
    "<section class='card'><h2>Mesaj Gecmisi</h2><pre>" + htmlEscape(messageLog) + "</pre></section>"
    "<a class='btn secondary' href='/'>Ana sayfa</a>");
  streamFooter();
}

void handleSendMessage() {
  if (!requireAuth()) return;
  bool ok = sendAprsMessage(argValue("to"), argValue("msg"));
  sendSimplePage(ok ? 200 : 400, "Mesaj Durumu",
    "<h2>" + String(ok ? "Mesaj gonderildi." : "Mesaj gonderilemedi.") + "</h2><a class='btn' href='/messages'>Geri</a>");
}

void handleNotFound() {
  if (dnsRunning && !configured) {
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.send(302, "text/plain", "");
    return;
  }
  sendSimplePage(404, "Bulunamadi", "<h2>404</h2><p>Istenen sayfa bulunamadi.</p>");
}

void setupRoutes() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/setup", HTTP_POST, handleSetupPost);
  server.on("/settings", HTTP_GET, handleSettingsGet);
  server.on("/settings", HTTP_POST, handleSettingsPost);
  server.on("/factory", HTTP_POST, handleFactoryReset);
  server.on("/beacon", HTTP_POST, handleBeacon);
  server.on("/messages", HTTP_GET, handleMessages);
  server.on("/send", HTTP_POST, handleSendMessage);
  server.onNotFound(handleNotFound);
  server.begin();
}

void setup() {
  Serial.begin(115200);
  delay(300);
  esp_err_t nvsErr = nvs_flash_init();
  if (nvsErr == ESP_ERR_NVS_NO_FREE_PAGES || nvsErr == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    nvs_flash_init();
  }
  WiFi.persistent(false);
  WiFi.setSleep(false);
  loadSettings();

  if (!configured) {
    startHotspot();
    lastStatus = "Ilk kurulum hotspotu hazir";
    Serial.println("AP: APRS-C6-KURULUM / PASS: " + cfg.apPassword + " / http://192.168.4.1");
  } else {
    connectWifi();
    Serial.printf("CFG=%d AP=%d STA_IP=%s AP_IP=%s\n",
                  configured, cfg.hotspotEnabled,
                  WiFi.localIP().toString().c_str(),
                  WiFi.softAPIP().toString().c_str());
  }

  setupRoutes();
}

void loop() {
  server.handleClient();
  if (dnsRunning) dnsServer.processNextRequest();

  if (pendingWifiApply && (int32_t)(millis() - pendingWifiApplyMs) >= 0) {
    pendingWifiApply = false;
    aprsClient.stop();
    aprsConnected = false;
    connectWifi();
    if (cfg.hotspotEnabled) startHotspot();
    else stopHotspot();
  }

  if (pendingFactoryReset && (int32_t)(millis() - pendingFactoryResetMs) >= 0) {
    pendingFactoryReset = false;
    aprsClient.stop();
    if (dnsRunning) dnsServer.stop();
    nvs_flash_erase();
    nvs_flash_init();
    ESP.restart();
  }

  if (configured && WiFi.status() != WL_CONNECTED &&
      millis() - lastWifiAttemptMs >= WIFI_RETRY_MS) {
    lastWifiAttemptMs = millis();
    WiFi.disconnect();
    WiFi.begin(cfg.ssid.c_str(), cfg.wifiPassword.c_str());
  }

  if (millis() - lastDiagPrintMs >= 10000) {
    lastDiagPrintMs = millis();
    Serial.printf("DIAG status=%d STA_IP=%s AP_IP=%s RSSI=%d heap=%u\n",
                  WiFi.status(), WiFi.localIP().toString().c_str(),
                  WiFi.softAPIP().toString().c_str(), WiFi.RSSI(),
                  (unsigned)ESP.getFreeHeap());
  }

  if (configured && WiFi.status() == WL_CONNECTED) {
    pollAprs();
    if (cfg.beaconEnabled && millis() - lastBeaconMs >= BEACON_INTERVAL_MS)
      sendBeacon();
  }

  delay(2);
}
