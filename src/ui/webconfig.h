#pragma once

#include <ArduinoJson.h>
#include <EEPROM.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <stdio.h>
#include <string.h>

#include "../config.h"
#include "../client_list.h"
#include "../client_names.h"
#include "../ftps_proxy.h"
#include "../logbuf.h"
#include "../mqtt_bridge.h"
#include "../camera_hub.h"
#include "../web_assets.h"

extern MqttBridge mqtt;
extern CameraHub camProxy;
extern FtpsProxy ftpsProxy;
extern char _displayName[];

#define EEPROM_SIZE 512
#define EEPROM_MAGIC 0x45

static GatewayConfig _cfg;
static WebServer _server(80);
static bool _webconfigActive = false;
static uint32_t _rebootAt = 0;

struct GwOtaState {
  bool active = false;
  bool completed = false;
  bool ok = false;
  bool failed = false;
  char error[96] = "";
  size_t written = 0;
  size_t total = 0;
};
static GwOtaState _otaUp;

inline bool webconfigOtaActive() { return _otaUp.active; }
inline uint8_t ledBrightnessFromConfig(const GatewayConfig &cfg) {
  return cfg.ledBrightness <= 100 ? cfg.ledBrightness : GATEWAY_LED_BRIGHTNESS_PCT;
}

// ── helpers ─────────────────────────────────────────────────────────────────

static void copyStr(char *dst, size_t dstLen, const char *src) {
  if (!dst || dstLen == 0) return;
  if (!src) src = "";
  strlcpy(dst, src, dstLen);
}

static String trimCopy(const String &s) {
  int a = 0, b = (int)s.length();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
  return s.substring(a, b);
}

static bool validHostname(const char *s) {
  if (!s) return false;
  size_t n = strlen(s);
  if (n < 3 || n > 32) return false;
  if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z'))) return false;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
    if (!ok) return false;
  }
  return true;
}

static bool validPrinterHost(const String &raw) {
  String host = trimCopy(raw);
  if (host.length() == 0 || host.length() > 63) return false;
  bool ipv4Like = true;
  int dots = 0;
  for (unsigned int i = 0; i < host.length(); i++) {
    char c = host[i];
    if (c == '.') dots++;
    else if (c < '0' || c > '9') { ipv4Like = false; break; }
    else if (c == ' ' || c == '/') return false;
  }
  if (ipv4Like) {
    if (dots != 3) return false;
    int seen = 0, val = 0;
    for (unsigned int i = 0; i <= host.length(); i++) {
      char c = (i < host.length()) ? host[i] : '.';
      if (c >= '0' && c <= '9') {
        val = val * 10 + (c - '0');
        if (val > 255) return false;
      } else if (c == '.') {
        if (i == 0 || host[i - 1] == '.') return false;
        seen++;
        val = 0;
      }
    }
    return seen == 4;
  }
  for (unsigned int i = 0; i < host.length(); i++) {
    char c = host[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.';
    if (!ok) return false;
  }
  return true;
}

static bool validSerial(const String &raw) {
  String s = trimCopy(raw);
  if (s.length() < 3 || s.length() > 31) return false;
  for (unsigned int i = 0; i < s.length(); i++) {
    char c = s[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    if (!ok) return false;
  }
  return true;
}

static bool validDiscoveryName(const char *s) {
  if (!s) return false;
  size_t n = strlen(s);
  if (n == 0 || n > 31) return false;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x20 || c > 0x7e) return false;
  }
  return true;
}

static bool isKnownModel(const String &model) {
  static const char *models[] = {"P1S", "P1P", "P2S", "X1C", "X1E", "A1", "A1 Mini", "A2L"};
  for (const char *m : models) {
    if (model == m) return true;
  }
  return false;
}

static void configSave() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.put(0, _cfg);
  EEPROM.commit();
  EEPROM.end();
}

static void configLoad() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(0, _cfg);
  bool dirty = false;
  if (_cfg.magic != EEPROM_MAGIC) {
    memset(&_cfg, 0, sizeof(_cfg));
    _cfg.magic = EEPROM_MAGIC;
    copyStr(_cfg.printerHost, sizeof(_cfg.printerHost), PRINTER_HOST_DFLT);
    copyStr(_cfg.printerCode, sizeof(_cfg.printerCode), PRINTER_CODE_DFLT);
    copyStr(_cfg.printerSerial, sizeof(_cfg.printerSerial), PRINTER_SERIAL_DFLT);
    copyStr(_cfg.printerModel, sizeof(_cfg.printerModel), PRINTER_MODEL_DFLT);
#if defined(ESP32)
    uint64_t mac = ESP.getEfuseMac();
    uint32_t chipId = (uint32_t)(mac >> 24);
#else
    uint32_t chipId = ESP.getChipId();
#endif
    char gwSerial[32];
    snprintf(gwSerial, sizeof(gwSerial), "22E8BJ5B%07X", (unsigned)(chipId & 0xFFFFFF));
    copyStr(_cfg.gatewaySerial, sizeof(_cfg.gatewaySerial), gwSerial);
    _cfg.stationSsid[0] = '\0';
    _cfg.stationPass[0] = '\0';
    _cfg.hostname[0] = '\0';
    _cfg.ledBrightness = GATEWAY_LED_BRIGHTNESS_PCT;
    copyStr(_cfg.discoveryName, sizeof(_cfg.discoveryName), GATEWAY_DISCOVERY_NAME_DFLT);
    _cfg.discoveryNameTag = GATEWAY_DISCOVERY_NAME_TAG;
    dirty = true;
  }
  EEPROM.end();

  // Sanitize, also migrating configs written before the hostname field existed.
  _cfg.printerHost[sizeof(_cfg.printerHost) - 1] = '\0';
  _cfg.printerCode[sizeof(_cfg.printerCode) - 1] = '\0';
  _cfg.printerSerial[sizeof(_cfg.printerSerial) - 1] = '\0';
  _cfg.gatewaySerial[sizeof(_cfg.gatewaySerial) - 1] = '\0';
  _cfg.printerModel[sizeof(_cfg.printerModel) - 1] = '\0';
  _cfg.stationSsid[sizeof(_cfg.stationSsid) - 1] = '\0';
  _cfg.stationPass[sizeof(_cfg.stationPass) - 1] = '\0';
  _cfg.hostname[sizeof(_cfg.hostname) - 1] = '\0';
  _cfg.discoveryName[sizeof(_cfg.discoveryName) - 1] = '\0';
  if (_cfg.discoveryNameTag != GATEWAY_DISCOVERY_NAME_TAG) {
    _cfg.discoveryNameTag = GATEWAY_DISCOVERY_NAME_TAG;
    copyStr(_cfg.discoveryName, sizeof(_cfg.discoveryName), GATEWAY_DISCOVERY_NAME_DFLT);
    dirty = true;
  } else if (!validDiscoveryName(_cfg.discoveryName)) {
    copyStr(_cfg.discoveryName, sizeof(_cfg.discoveryName), GATEWAY_DISCOVERY_NAME_DFLT);
    dirty = true;
  }

  if (_cfg.gatewaySerial[0] == '\0') {
#if defined(ESP32)
    uint64_t mac = ESP.getEfuseMac();
    uint32_t chipId = (uint32_t)(mac >> 24);
#else
    uint32_t chipId = ESP.getChipId();
#endif
    char gwSerial[32];
    snprintf(gwSerial, sizeof(gwSerial), "22E8BJ5B%07X", (unsigned)(chipId & 0xFFFFFF));
    copyStr(_cfg.gatewaySerial, sizeof(_cfg.gatewaySerial), gwSerial);
    dirty = true;
  }
  if (!isKnownModel(String(_cfg.printerModel))) {
    copyStr(_cfg.printerModel, sizeof(_cfg.printerModel), PRINTER_MODEL_DFLT);
    dirty = true;
  }
  if (!validHostname(_cfg.hostname)) {
    copyStr(_cfg.hostname, sizeof(_cfg.hostname), GATEWAY_HOSTNAME_DFLT);
    dirty = true;
  } else {
    for (char *p = _cfg.hostname; *p; p++) {
      if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
    }
    if (strcmp(_cfg.hostname, "bambutagger-gateway") == 0) {
      copyStr(_cfg.hostname, sizeof(_cfg.hostname), GATEWAY_HOSTNAME_DFLT);
      dirty = true;
    }
  }
  if (_cfg.ledBrightness > 100) {
    _cfg.ledBrightness = GATEWAY_LED_BRIGHTNESS_PCT;
    dirty = true;
  }
  if (dirty) configSave();
}

static void configReset() {
  EEPROM.begin(EEPROM_SIZE);
  for (int i = 0; i < EEPROM_SIZE; i++) EEPROM.write(i, 0);
  EEPROM.commit();
  EEPROM.end();
}

// ── HTTP helpers ────────────────────────────────────────────────────────────

static void addCommonHeaders() {
  _server.sendHeader("Access-Control-Allow-Origin", "*");
  _server.sendHeader("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
  _server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

static void sendJson(int code, const JsonDocument &doc) {
  String out;
  serializeJson(doc, out);
  addCommonHeaders();
  _server.sendHeader("Cache-Control", "no-store");
  _server.send(code, "application/json; charset=utf-8", out);
}

static void sendError(int code, const char *msg) {
  JsonDocument doc;
  doc["error"] = msg ? msg : "Fehler";
  sendJson(code, doc);
}

static bool readJsonBody(JsonDocument &doc, String &err) {
  if (!_server.hasArg("plain")) {
    err = "Leerer Request-Body";
    return false;
  }
  DeserializationError e = deserializeJson(doc, _server.arg("plain"));
  if (e) {
    err = "Ungültiges JSON";
    return false;
  }
  return true;
}

static void scheduleReboot(uint32_t delayMs) {
  _rebootAt = millis() + delayMs;
  if (_rebootAt == 0) _rebootAt = 1;
}

// ── JSON builders ───────────────────────────────────────────────────────────

static void addMetaJson(JsonObject o) {
  o["name"] = "BambuTagger-LinkBuddy";
  o["version"] = VERSION;
  o["build"] = String(__DATE__) + " " + __TIME__;
  o["chip"] = String(ESP.getChipModel()) + " rev " + String((int)ESP.getChipRevision());
  o["mac"] = WiFi.macAddress();
  o["uptimeSec"] = (uint32_t)(millis() / 1000UL);
  o["heapFree"] = (uint32_t)ESP.getFreeHeap();
  o["heapTotal"] = (uint32_t)ESP.getHeapSize();
  o["psramFree"] = (uint32_t)ESP.getFreePsram();
  o["psramTotal"] = (uint32_t)ESP.getPsramSize();
  o["flashUsed"] = (uint32_t)ESP.getSketchSize();
  o["flashTotal"] = (uint32_t)(ESP.getSketchSize() + ESP.getFreeSketchSpace());
}

static void fillConfigJson(const GatewayConfig &cfg, JsonDocument &doc) {
  JsonObject root = doc.to<JsonObject>();
  JsonObject p = root["printer"].to<JsonObject>();
  p["host"] = cfg.printerHost;
  p["serial"] = cfg.printerSerial;
  p["model"] = cfg.printerModel;
  p["discoveryName"] = cfg.discoveryName;
  p["accessCodeSet"] = cfg.printerCode[0] != '\0';

  JsonObject w = root["wifi"].to<JsonObject>();
  w["ssid"] = cfg.stationSsid;
  w["passSet"] = cfg.stationPass[0] != '\0';
  w["hostname"] = cfg.hostname;

  JsonObject l = root["led"].to<JsonObject>();
  l["brightness"] = ledBrightnessFromConfig(cfg);
}

static const char *wifiModeName(wifi_mode_t mode) {
  switch (mode) {
    case WIFI_STA: return "sta";
    case WIFI_AP: return "ap";
    case WIFI_AP_STA: return "ap_sta";
    default: return "offline";
  }
}

static const char *printerLinkName() {
  if (!WiFi.isConnected() || strlen(_cfg.printerHost) == 0) return "disconnected";
  switch (mqtt.getStatus()) {
    case MQTT_UP: return "connected";
    case MQTT_TRYING: return "connecting";
    default: return "disconnected";
  }
}

static void fillClientArrayJson(JsonArray arr, const GatewayClientSnapshot *list,
                                int count, bool withSubs) {
  uint32_t now = millis();
  for (int i = 0; i < count; i++) {
    JsonObject c = arr.add<JsonObject>();
    // Cast to const char* so ArduinoJson copies the stack buffers instead of
    // linking to them as string-literals (the array overload marks them static).
    c["ip"] = static_cast<const char *>(list[i].ip);
    c["port"] = list[i].port;
    c["tls"] = list[i].tls;
    if (list[i].name[0] != '\0') c["name"] = static_cast<const char *>(list[i].name);
    char host[80] = {};
    clientNames.lookup(list[i].ip, host, sizeof(host));
    if (host[0] != '\0') c["hostname"] = static_cast<const char *>(host);
    c["connectedSec"] = (now >= list[i].connectedAt)
                        ? (uint32_t)((now - list[i].connectedAt) / 1000UL) : 0;
    if (withSubs) c["subs"] = list[i].subs;
  }
}

static void fillStatusJson(JsonDocument &doc) {
  JsonObject root = doc.to<JsonObject>();
  JsonObject meta = root["meta"].to<JsonObject>();
  addMetaJson(meta);

  wifi_mode_t mode = WiFi.getMode();
  bool staUp = WiFi.isConnected();
  bool apActive = (mode == WIFI_AP || mode == WIFI_AP_STA);
  JsonObject net = root["network"].to<JsonObject>();
  net["mode"] = wifiModeName(mode);
  net["staConnected"] = staUp;
  net["ssid"] = staUp ? WiFi.SSID() : "";
  net["ip"] = staUp ? WiFi.localIP().toString() : "";
  net["rssi"] = staUp ? (int)WiFi.RSSI() : 0;
  net["hostname"] = _cfg.hostname;
  net["apActive"] = apActive;
  net["apSsid"] = GATEWAY_AP_SSID;
  net["apIp"] = apActive ? WiFi.softAPIP().toString() : "";
  net["apClients"] = apActive ? (int)WiFi.softAPgetStationNum() : 0;
  net["stationConfigured"] = strlen(_cfg.stationSsid) > 0;

  const char *link = printerLinkName();
  JsonObject gw = root["gateway"].to<JsonObject>();
  gw["printerLink"] = link;
  gw["printerConfigured"] = strlen(_cfg.printerHost) > 0;
  gw["gatewaySerial"] = _cfg.gatewaySerial;
  gw["displayName"] = _displayName;
  gw["printerModel"] = _cfg.printerModel;
  gw["fakePrinter"] = strcmp(link, "connected") != 0;
  gw["mqttClients"] = mqtt.activeClients();
  gw["mqttMessages"] = mqtt.forwardedMessages();
  gw["camClients"] = camProxy.activeClients();
  gw["ftpsClients"] = ftpsProxy.activeClients();
  gw["maxMqttClients"] = MAX_MQTT_CLIENTS;
  gw["maxTcpClients"] = MAX_TCP_CLIENTS;

  JsonObject clients = gw["clients"].to<JsonObject>();
  {
    GatewayClientSnapshot list[MAX_MQTT_CLIENTS];
    int n = mqtt.getClients(list, MAX_MQTT_CLIENTS);
    fillClientArrayJson(clients["mqtt"].to<JsonArray>(), list, n, true);
  }
  {
    GatewayClientSnapshot list[MAX_TCP_CLIENTS];
    int n = camProxy.getClients(list, MAX_TCP_CLIENTS);
    fillClientArrayJson(clients["cam"].to<JsonArray>(), list, n, false);
  }
  {
    GatewayClientSnapshot list[MAX_TCP_CLIENTS];
    int n = ftpsProxy.getClients(list, MAX_TCP_CLIENTS);
    fillClientArrayJson(clients["ftps"].to<JsonArray>(), list, n, false);
  }

  JsonObject ota = root["ota"].to<JsonObject>();
  ota["active"] = _otaUp.active;
  ota["progress"] = (_otaUp.active && _otaUp.total > 0) ? (int)(_otaUp.written * 100 / _otaUp.total) : 0;
  ota["error"] = _otaUp.error;
}

// ── API handlers ────────────────────────────────────────────────────────────

static void handleMeta() {
  JsonDocument doc;
  JsonObject o = doc.to<JsonObject>();
  addMetaJson(o);
  sendJson(200, doc);
}

static void handleStatus() {
  JsonDocument doc;
  fillStatusJson(doc);
  sendJson(200, doc);
}

static void handleGetConfig() {
  JsonDocument doc;
  fillConfigJson(_cfg, doc);
  sendJson(200, doc);
}

static void handleLogs() {
  LogRec recs[80];
  size_t n = logSnapshot(recs, 80);
  JsonDocument doc;
  // Build the JSON lines before the local records go out of scope.
  JsonArray lines = doc["lines"].to<JsonArray>();
  for (size_t i = 0; i < n; i++) {
    JsonObject l = lines.add<JsonObject>();
    l["t"] = (double)recs[i].ms / 1000.0;
    char lvl[2] = {recs[i].level, 0};
    l["level"] = lvl;
    l["msg"] = recs[i].msg;
  }
  sendJson(200, doc);
}

static void handlePutPrinter() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");

  String host = trimCopy(String(body["host"] | ""));
  String serial = trimCopy(String(body["serial"] | ""));
  String model = trimCopy(String(body["model"] | ""));
  String code = trimCopy(String(body["accessCode"] | ""));
  bool hasDiscoveryName = body["discoveryName"].is<const char *>();
  String discoveryName = hasDiscoveryName ? trimCopy(String(body["discoveryName"] | "")) : "";

  if (!validPrinterHost(host)) return sendError(400, "Ungültige Drucker-Adresse. Bitte IPv4 oder Hostname angeben.");
  if (!validSerial(serial)) return sendError(400, "Ungültige Seriennummer (3–31 Zeichen, nur Buchstaben und Ziffern).");
  if (!isKnownModel(model)) return sendError(400, "Unbekanntes Druckermodell.");
  if (code.length() > 31) return sendError(400, "Der Zugangscode ist zu lang.");
  if (hasDiscoveryName && discoveryName.length() == 0) discoveryName = GATEWAY_DISCOVERY_NAME_DFLT;
  if (hasDiscoveryName && !validDiscoveryName(discoveryName.c_str()))
    return sendError(400, "Ungültiger Druckername für Discovery (1–31 druckbare Zeichen).");

  bool changed = false;
  if (strcmp(_cfg.printerHost, host.c_str()) != 0) { copyStr(_cfg.printerHost, sizeof(_cfg.printerHost), host.c_str()); changed = true; }
  if (strcmp(_cfg.printerSerial, serial.c_str()) != 0) { copyStr(_cfg.printerSerial, sizeof(_cfg.printerSerial), serial.c_str()); changed = true; }
  if (strcmp(_cfg.printerModel, model.c_str()) != 0) { copyStr(_cfg.printerModel, sizeof(_cfg.printerModel), model.c_str()); changed = true; }
  if (code.length() > 0 && strcmp(_cfg.printerCode, code.c_str()) != 0) { copyStr(_cfg.printerCode, sizeof(_cfg.printerCode), code.c_str()); changed = true; }
  if (hasDiscoveryName && strcmp(_cfg.discoveryName, discoveryName.c_str()) != 0) {
    copyStr(_cfg.discoveryName, sizeof(_cfg.discoveryName), discoveryName.c_str());
    changed = true;
  }

  configSave();
  logAdd('I', "Druckerkonfiguration gespeichert (Host %s, Modell %s, Discovery-Name %s)",
         _cfg.printerHost, _cfg.printerModel, _cfg.discoveryName);
  if (changed) scheduleReboot(900);

  JsonDocument resp, cfgDoc;
  fillConfigJson(_cfg, cfgDoc);
  resp["config"] = cfgDoc;
  resp["rebootRequired"] = changed;
  sendJson(200, resp);
}

static void handlePutWifi() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body.is<JsonObject>()) return sendError(400, "Ungültiger Request");

  char newSsid[32];
  char newPass[64];
  char newHost[32];
  copyStr(newSsid, sizeof(newSsid), _cfg.stationSsid);
  copyStr(newPass, sizeof(newPass), _cfg.stationPass);
  copyStr(newHost, sizeof(newHost), _cfg.hostname);
  bool change = false;

  if (body["ssid"].is<const char *>()) {
    String ssid = String(body["ssid"].as<const char *>());
    if (ssid.length() > 32) return sendError(400, "Der WLAN-Name darf maximal 32 Zeichen lang sein.");
    if (strcmp(newSsid, ssid.c_str()) != 0) {
      copyStr(newSsid, sizeof(newSsid), ssid.c_str());
      change = true;
    }
  }
  if (body["pass"].is<const char *>()) {
    const char *pass = body["pass"].as<const char *>();
    if (pass[0] != '\0') {
      if (strlen(pass) > 64) return sendError(400, "Das WLAN-Passwort ist zu lang.");
      if (strcmp(newPass, pass) != 0) {
        copyStr(newPass, sizeof(newPass), pass);
        change = true;
      }
    }
  }
  if (body["hostname"].is<const char *>()) {
    String hn = trimCopy(String(body["hostname"].as<const char *>()));
    if (hn.length() == 0) return sendError(400, "Der Hostname darf nicht leer sein.");
    if (!validHostname(hn.c_str())) {
      return sendError(400, "Ungültiger Hostname: 3–32 Zeichen, nur Buchstaben, Ziffern und Bindestriche, Beginn mit einem Buchstaben.");
    }
    hn.toLowerCase();
    if (strcmp(newHost, hn.c_str()) != 0) {
      copyStr(newHost, sizeof(newHost), hn.c_str());
      change = true;
    }
  }

  if (!change) {
    JsonDocument resp, cfgDoc;
    fillConfigJson(_cfg, cfgDoc);
    resp["config"] = cfgDoc;
    resp["rebootRequired"] = false;
    return sendJson(200, resp);
  }

  copyStr(_cfg.stationSsid, sizeof(_cfg.stationSsid), newSsid);
  copyStr(_cfg.stationPass, sizeof(_cfg.stationPass), newPass);
  copyStr(_cfg.hostname, sizeof(_cfg.hostname), newHost);
  configSave();
  logAdd('I', "Netzwerkkonfiguration gespeichert (SSID=%s, Hostname=%s)", _cfg.stationSsid[0] ? _cfg.stationSsid : "nur Hotspot", _cfg.hostname);
  scheduleReboot(900);

  JsonDocument resp, cfgDoc;
  fillConfigJson(_cfg, cfgDoc);
  resp["config"] = cfgDoc;
  resp["rebootRequired"] = true;
  sendJson(200, resp);
}

static void handlePutLed() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  if (!body["brightness"].is<int>()) return sendError(400, "Ungültige Helligkeit");
  int brightness = body["brightness"].as<int>();
  if (brightness < 0 || brightness > 100) {
    return sendError(400, "Helligkeit muss zwischen 0 und 100 % liegen.");
  }
  bool changed = (_cfg.ledBrightness != (uint8_t)brightness);
  _cfg.ledBrightness = (uint8_t)brightness;
  if (changed) {
    configSave();
    logAdd('I', "LED-Helligkeit gespeichert: %d%%", brightness);
  }
  JsonDocument resp, cfgDoc;
  fillConfigJson(_cfg, cfgDoc);
  resp["config"] = cfgDoc;
  resp["rebootRequired"] = false;
  sendJson(200, resp);
}

struct WifiScanItem {
  char ssid[33];
  int rssi;
  int auth;
  int channel;
};

static void handleWifiScan() {
  JsonDocument doc;
  JsonArray arr = doc["networks"].to<JsonArray>();
  int n = WiFi.scanNetworks(false, true);
  WifiScanItem items[32];
  size_t count = 0;
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0 || ssid.length() > 32) continue;
    int rssi = WiFi.RSSI(i);
    int found = -1;
    for (size_t k = 0; k < count; k++) {
      if (strcmp(items[k].ssid, ssid.c_str()) == 0) { found = (int)k; break; }
    }
    if (found >= 0) {
      if (rssi > items[found].rssi) items[found].rssi = rssi;
      continue;
    }
    if (count >= 32) continue;
    WifiScanItem &it = items[count++];
    memset(&it, 0, sizeof(it));
    strlcpy(it.ssid, ssid.c_str(), sizeof(it.ssid));
    it.rssi = rssi;
    it.auth = (int)WiFi.encryptionType(i);
    it.channel = WiFi.channel(i);
  }
  WiFi.scanDelete();
  for (size_t i = 1; i < count; i++) {
    WifiScanItem key = items[i];
    int j = (int)i - 1;
    while (j >= 0 && items[j].rssi < key.rssi) { items[j + 1] = items[j]; j--; }
    items[j + 1] = key;
  }
  for (size_t i = 0; i < count; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = items[i].ssid;
    o["rssi"] = items[i].rssi;
    o["auth"] = items[i].auth;
    o["channel"] = items[i].channel;
  }
  sendJson(200, doc);
}

// ── OTA (upload) ────────────────────────────────────────────────────────────

static void failOta(const char *msg) {
  if (msg && msg[0]) strlcpy(_otaUp.error, msg, sizeof(_otaUp.error));
  else strlcpy(_otaUp.error, "Update fehlgeschlagen", sizeof(_otaUp.error));
  _otaUp.failed = true;
  _otaUp.ok = false;
  _otaUp.active = false;
  logAdd('E', "OTA fehlgeschlagen: %s", _otaUp.error);
}

static void handleOtaUpload() {
  HTTPUpload &up = _server.upload();
  switch (up.status) {
    case UPLOAD_FILE_START: {
      memset(&_otaUp, 0, sizeof(_otaUp));
      _otaUp.active = true;
      int contentLen = _server.clientContentLength();
      _otaUp.total = contentLen > 600 ? (size_t)contentLen - 400 : 0;
      if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
        failOta(Update.errorString());
        return;
      }
      logAdd('I', "OTA-Upload gestartet (%d Bytes)", contentLen);
      break;
    }
    case UPLOAD_FILE_WRITE: {
      if (!_otaUp.active || _otaUp.failed) return;
      size_t written = Update.write(up.buf, up.currentSize);
      if (written != up.currentSize) {
        Update.abort();
        failOta(Update.errorString());
        return;
      }
      _otaUp.written += written;
      break;
    }
    case UPLOAD_FILE_END: {
      _otaUp.completed = true;
      if (_otaUp.failed) { Update.abort(); _otaUp.active = false; return; }
      if (_otaUp.written == 0) { Update.abort(); failOta("Die Firmware-Datei ist leer."); return; }
      if (!Update.end(true)) { failOta(Update.errorString()); return; }
      _otaUp.active = false;
      _otaUp.ok = true;
      logAdd('I', "OTA-Abbild geprüft und geschrieben (%u Bytes)", (unsigned)_otaUp.written);
      break;
    }
    case UPLOAD_FILE_ABORTED: {
      _otaUp.completed = true;
      Update.abort();
      if (!_otaUp.failed) failOta("Upload wurde abgebrochen.");
      break;
    }
    default:
      break;
  }
}

static void handleOtaPost() {
  if (!_otaUp.completed) return sendError(400, "Keine Firmware-Datei empfangen.");
  bool ok = _otaUp.ok;
  char err[96];
  strlcpy(err, _otaUp.error, sizeof(err));
  _otaUp.completed = false;
  if (!ok) {
    if (err[0] == '\0') strlcpy(err, "Update fehlgeschlagen", sizeof(err));
    return sendError(400, err);
  }
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
  logAdd('I', "OTA erfolgreich – Neustart in 1,2 s");
  scheduleReboot(1200);
}

// ── GitHub release update ───────────────────────────────────────────────────

static int compareVersions(const String &a, const String &b) {
  int ma = 0, mi = 0, pa = 0;
  int mb = 0, ni = 0, pb = 0;
  String va = a, vb = b;
  if (va.length() > 0 && va[0] == 'v') va = va.substring(1);
  if (vb.length() > 0 && vb[0] == 'v') vb = vb.substring(1);
  sscanf(va.c_str(), "%d.%d.%d", &ma, &mi, &pa);
  sscanf(vb.c_str(), "%d.%d.%d", &mb, &ni, &pb);
  if (ma != mb) return ma < mb ? -1 : 1;
  if (mi != ni) return mi < ni ? -1 : 1;
  if (pa != pb) return pa < pb ? -1 : 1;
  return 0;
}

struct ReleaseCheck {
  String tag;
  String error;
};

static ReleaseCheck fetchLatestVersion() {
  ReleaseCheck out;
  WiFiClientSecure client;
  client.setInsecure();
  client.setConnectionTimeout(5000);
  HTTPClient http;
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  http.setTimeout(10000);
  http.setUserAgent(F("BambuTagger-LinkBuddy"));
  http.begin(client, F("https://api.github.com/repos/VID-PRO/BambuTagger-LinkBuddy/releases/latest"));
  int code = http.GET();
  if (code == 200) {
    String body = http.getString();
    const char *key = "\"tag_name\":\"";
    int start = body.indexOf(key);
    if (start >= 0) {
      start += strlen(key);
      int end = body.indexOf('"', start);
      if (end > start) out.tag = body.substring(start, end);
    }
    if (out.tag.length() == 0) out.error = "Tag nicht in GitHub-Antwort gefunden";
  } else {
    String detail = HTTPClient::errorToString(code);
    out.error = String("HTTP ") + code;
    if (detail.length() > 0) out.error += " (" + detail + ")";
  }
  http.end();
  return out;
}

static void handleApiRelease() {
  ReleaseCheck rc;
  bool canCheck = (strlen(_cfg.stationSsid) > 0) && WiFi.isConnected();
  if (canCheck) {
    rc = fetchLatestVersion();
  } else {
    rc.error = "WLAN nicht verbunden";
  }
  JsonDocument doc;
  if (rc.tag.length() == 0) {
    if (rc.error.length() == 0) rc.error = "GitHub nicht erreichbar";
    doc["tag"] = "?";
    doc["update"] = false;
    doc["error"] = rc.error;
    logAdd('W', "GitHub-Release-Abfrage fehlgeschlagen: %s", rc.error.c_str());
  } else {
    doc["tag"] = rc.tag;
    doc["update"] = compareVersions(rc.tag, VERSION) > 0;
  }
  sendJson(200, doc);
}

static void handleUpdateFromGithub() {
  bool canCheck = (strlen(_cfg.stationSsid) > 0) && WiFi.isConnected();
  if (!canCheck) return sendError(400, "WLAN nicht verbunden – GitHub-Update nicht möglich.");
  _otaUp.error[0] = '\0';
  ReleaseCheck rc = fetchLatestVersion();
  if (rc.tag.length() == 0) {
    String msg = String("GitHub-Release konnte nicht abgefragt werden: ") +
                 (rc.error.length() > 0 ? rc.error : String("unbekannter Fehler"));
    logAdd('E', "%s", msg.c_str());
    return sendError(502, msg.c_str());
  }
  String latest = rc.tag;
  if (compareVersions(latest, VERSION) <= 0) {
    char msg[96];
    snprintf(msg, sizeof(msg), "Bereits aktuell (v%s).", VERSION);
    return sendError(400, msg);
  }

  JsonDocument doc;
  doc["ok"] = true;
  doc["tag"] = latest.c_str();
  sendJson(200, doc);
  _server.client().flush();
  _server.client().stop();
  delay(100);

  logAdd('I', "GitHub-Update %s wird geladen", latest.c_str());
  WiFiClientSecure client;
  client.setInsecure();
  client.setConnectionTimeout(10000);
  client.setHandshakeTimeout(10);
  HTTPClient http;
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  http.setTimeout(30000);
  http.setUserAgent(F("BambuTagger-LinkBuddy"));
  http.begin(client, F("https://github.com/VID-PRO/BambuTagger-LinkBuddy/releases/latest/download/firmware.bin"));
  int code = http.GET();
  String failMsg;
  if (code != 200) {
    failMsg = String("GitHub-Download fehlgeschlagen (HTTP ") + String(code) + ")";
  } else {
    int len = http.getSize();
    if (len <= 0) {
      failMsg = "Release-Datei hat keine gültige Größe.";
    } else if (!Update.begin((size_t)len)) {
      failMsg = String("OTA konnte nicht gestartet werden: ") + Update.errorString();
    } else {
      WiFiClient *stream = http.getStreamPtr();
      size_t written = 0;
      uint8_t buf[256];
      unsigned long lastData = millis();
      while (written < (size_t)len) {
        int avail = stream->available();
        if (avail > 0) {
          int rd = stream->readBytes(buf, min(avail, (int)sizeof(buf)));
          size_t w = Update.write(buf, rd);
          if (w != (size_t)rd) {
            failMsg = String("Schreibfehler: ") + Update.errorString();
            break;
          }
          written += rd;
          lastData = millis();
        } else {
          if (millis() - lastData > 20000) {
            failMsg = "Zeitüberschreitung beim Download.";
            break;
          }
          delay(1);
        }
      }
      if (failMsg.length() == 0 && written != (size_t)len) failMsg = "Download unvollständig.";
      if (failMsg.length() == 0) {
        if (!Update.end(true)) failMsg = String("Update fehlgeschlagen: ") + Update.errorString();
      } else {
        Update.abort();
      }
    }
  }
  http.end();
  if (failMsg.length() == 0) {
    logAdd('I', "GitHub-Update erfolgreich – Neustart");
    delay(500);
    _rebootAt = millis() + 100;
    if (_rebootAt == 0) _rebootAt = 1;
  } else {
    strlcpy(_otaUp.error, failMsg.c_str(), sizeof(_otaUp.error));
    logAdd('E', "%s", failMsg.c_str());
  }
}

// ── System ──────────────────────────────────────────────────────────────────

static void handleReboot() {
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
  logAdd('I', "Neustart über Web-Oberfläche");
  scheduleReboot(700);
}

static void handleReset() {
  JsonDocument body;
  String err;
  if (!readJsonBody(body, err)) return sendError(400, err.c_str());
  const char *confirm = body["confirm"] | "";
  if (strcmp(confirm, "RESET") != 0) return sendError(400, "Bitte mit RESET bestätigen.");
  logAdd('W', "Werkseinstellungen wiederhergestellt");
  configReset();
  JsonDocument doc;
  doc["ok"] = true;
  sendJson(200, doc);
  scheduleReboot(900);
}

static void handleCaPem() {
  _server.send(200, "application/x-pem-file", mqtt.getTlsCert());
}

// Portable Windows installer for the gateway CA. The template is filled with
// the current gateway IP at download time so the user only has to run it.
static const char TRUST_PS1_TEMPLATE[] = R"PS1(param(
    [string]$LinkBuddyIp = "__GATEWAY_IP__",
    [switch]$NoElevate
)
$ErrorActionPreference = 'Stop'

function Test-Admin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    $p = [Security.Principal.WindowsPrincipal]$id
    return $p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

if (-not (Test-Admin) -and -not $NoElevate) {
    Write-Host 'Administratorrechte erforderlich - UAC-Abfrage oeffnen...'
    $argList = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ('"' + $PSCommandPath + '"'), '-LinkBuddyIp', $LinkBuddyIp, '-NoElevate')
    try {
        $p = Start-Process -FilePath 'powershell.exe' -Verb RunAs -ArgumentList $argList -PassThru -Wait
        exit $p.ExitCode
    } catch {
        Write-Host 'UAC wurde abgebrochen.'
        exit 1
    }
}

$url = "http://$LinkBuddyIp/ca.pem"
Write-Host "Lade Gateway-Zertifikat von $url ..."
$resp = Invoke-WebRequest -UseBasicParsing -Uri $url -TimeoutSec 8
$ca = if ($resp.Content -is [byte[]]) { [Text.Encoding]::ASCII.GetString($resp.Content) } else { [string]$resp.Content }
$ca = $ca.Trim()
if ($ca -notmatch '^-----BEGIN CERTIFICATE-----' -or $ca -notmatch '-----END CERTIFICATE-----$') {
    throw 'Ungueltige Zertifikatsantwort vom Gateway.'
}
$body = (($ca -split "`r?`n") | Where-Object { $_ -and $_ -notmatch '^-----' }) -join ''
$caCrlf = $ca -replace "`r?`n", "`r`n"

$dirs = @()
if ($env:ProgramFiles) { $dirs += $env:ProgramFiles }
if (${env:ProgramFiles(x86)}) { $dirs += ${env:ProgramFiles(x86)} }
if ($env:LOCALAPPDATA) { $dirs += $env:LOCALAPPDATA }
$found = @()
foreach ($root in ($dirs | Select-Object -Unique)) {
    $p = Join-Path $root 'Bambu Studio\resources\cert\printer.cer'
    if (Test-Path -LiteralPath $p) { $found += $p }
    $o = Join-Path $root 'OrcaSlicer\resources\cert\printer.cer'
    if (Test-Path -LiteralPath $o) { $found += $o }
}
$found = $found | Select-Object -Unique
if (-not $found -or $found.Count -eq 0) {
    throw 'Bambu Studio oder OrcaSlicer wurde nicht gefunden.'
}

$changed = 0
foreach ($cer in $found) {
    $existing = [IO.File]::ReadAllText($cer)
    $compact = $existing -replace "`r?`n", ''
    if ($compact.Contains($body)) {
        Write-Host "Zertifikat bereits vorhanden: $cer"
        continue
    }
    $bak = "$cer.before-gateway-" + (Get-Date -Format 'yyyyMMdd-HHmmss')
    Copy-Item -LiteralPath $cer -Destination $bak -Force
    $updated = $existing.TrimEnd() + "`r`n" + $caCrlf + "`r`n"
    [IO.File]::WriteAllText($cer, $updated, (New-Object System.Text.ASCIIEncoding))
    Write-Host "Zertifikat installiert: $cer"
    Write-Host "Backup: $bak"
    $changed++
}
if ($changed -gt 0) {
    Write-Host ''
    Write-Host 'Fertig. Bitte Bambu Studio / OrcaSlicer vollstaendig neu starten.'
} else {
    Write-Host ''
    Write-Host 'Keine Aenderung noetig - Zertifikat ist bereits vertrauenswuerdig.'
}
)PS1";

static const char TRUST_CMD_TEMPLATE[] = R"CMD(@echo off
setlocal
net session >nul 2>&1
if not "%errorlevel%"=="0" (
  powershell -NoProfile -ExecutionPolicy Bypass -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)
set "GW=__GATEWAY_IP__"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; try { $tmp=Join-Path $env:TEMP 'trust-linkbuddy.ps1'; Invoke-WebRequest -UseBasicParsing ('http://%GW%/trust-linkbuddy.ps1') -OutFile $tmp; & $tmp -LinkBuddyIp '%GW%' -NoElevate; exit $LASTEXITCODE } catch { Write-Host ('Fehler: ' + $_.Exception.Message); exit 1 }"
set "RC=%errorlevel%"
echo.
if "%RC%"=="0" (echo Fertig. Bitte Bambu Studio / OrcaSlicer neu starten.) else (echo Installation fehlgeschlagen oder abgebrochen.)
echo.
pause
)CMD";

static String gatewayIpString() {
  return WiFi.isConnected() ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
}

static void sendScriptDownload(const char *templateText, const char *filename, const char *contentType) {
  String body = templateText;
  body.replace("__GATEWAY_IP__", gatewayIpString());
  body.replace("\r", "");
  body.replace("\n", "\r\n");
  _server.sendHeader("Content-Disposition", String("attachment; filename=\"") + filename + "\"");
  _server.sendHeader("Cache-Control", "no-store");
  _server.send(200, contentType, body);
}

static void handleTrustPs1() {
  sendScriptDownload(TRUST_PS1_TEMPLATE, "trust-linkbuddy.ps1", "application/octet-stream");
}

static void handleTrustCmd() {
  sendScriptDownload(TRUST_CMD_TEMPLATE, "trust-linkbuddy.cmd", "application/octet-stream");
}

// ── static assets / SPA fallback / captive portal ───────────────────────────

static void serveAsset(const WebAsset *asset) {
  addCommonHeaders();
  _server.sendHeader("Content-Encoding", "gzip");
  _server.sendHeader("Vary", "Accept-Encoding");
  _server.sendHeader("Cache-Control", "no-cache");
  _server.send_P(200, asset->content_type, (const char *)asset->data, asset->length);
}

static bool isCaptiveProbe(const String &uri) {
  static const char *probes[] = {"/generate_204", "/gen_204", "/hotspot-detect.html", "/library/test/success.html",
                                 "/connecttest.txt", "/ncsi.txt", "/fwlink", "/redirect", "/canonical.html",
                                 "/success.txt", "/mobile/status.php"};
  for (const char *p : probes) {
    if (uri == p) return true;
  }
  return false;
}

static void handleNotFound() {
  String uri = _server.uri();
  if (_server.method() == HTTP_OPTIONS) {
    addCommonHeaders();
    _server.send(204, "text/plain", "");
    return;
  }
  if (uri.startsWith("/api/")) {
    sendError(404, "Unbekannter API-Endpunkt");
    return;
  }
  if (_server.method() != HTTP_GET && _server.method() != HTTP_HEAD) {
    addCommonHeaders();
    _server.send(405, "text/plain", "Method Not Allowed");
    return;
  }
  if (isCaptiveProbe(uri)) {
    wifi_mode_t mode = WiFi.getMode();
    bool apActive = (mode == WIFI_AP || mode == WIFI_AP_STA);
    if (apActive) {
      _server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
      _server.send(302, "text/plain", "");
    } else {
      _server.send(204, "text/plain", "");
    }
    return;
  }
  const WebAsset *asset = webAssetFind(uri.c_str());
  if (asset) {
    serveAsset(asset);
    return;
  }
  int slash = uri.lastIndexOf('/');
  String last = slash >= 0 ? uri.substring(slash + 1) : uri;
  if (last.indexOf('.') >= 0) {
    addCommonHeaders();
    _server.send(404, "text/plain", "Not found");
    return;
  }
  const WebAsset *index = webAssetFind("/");
  if (index) {
    serveAsset(index);
    return;
  }
  addCommonHeaders();
  _server.send(404, "text/plain", "Not found");
}

// ── Public API ──────────────────────────────────────────────────────────────

inline void webconfigInit() {
  configLoad();
}

inline void webconfigBegin() {
  _server.on("/api/meta", HTTP_GET, handleMeta);
  _server.on("/api/status", HTTP_GET, handleStatus);
  _server.on("/api/config", HTTP_GET, handleGetConfig);
  _server.on("/api/logs", HTTP_GET, handleLogs);
  _server.on("/api/release", HTTP_GET, handleApiRelease);

  _server.on("/api/config/printer", HTTP_PUT, handlePutPrinter);
  _server.on("/api/config/wifi", HTTP_PUT, handlePutWifi);
  _server.on("/api/config/led", HTTP_PUT, handlePutLed);
  _server.on("/api/wifi/scan", HTTP_POST, handleWifiScan);
  _server.on("/api/update/github", HTTP_POST, handleUpdateFromGithub);
  _server.on("/api/ota", HTTP_POST, handleOtaPost, handleOtaUpload);
  _server.on("/api/system/reboot", HTTP_POST, handleReboot);
  _server.on("/api/system/reset", HTTP_POST, handleReset);
  _server.on("/ca.pem", HTTP_GET, handleCaPem);
  _server.on("/trust-linkbuddy.ps1", HTTP_GET, handleTrustPs1);
  _server.on("/trust-linkbuddy.cmd", HTTP_GET, handleTrustCmd);

  // Old HTML routes → new SPA hash routes (bookmarks keep working).
  _server.on("/setup", HTTP_GET, []() {
    _server.sendHeader("Location", "/#/guide", true);
    _server.send(302, "text/plain", "");
  });
  _server.on("/config/settings", HTTP_GET, []() {
    _server.sendHeader("Location", "/#/printer", true);
    _server.send(302, "text/plain", "");
  });
  _server.on("/config/wifi", HTTP_GET, []() {
    _server.sendHeader("Location", "/#/network", true);
    _server.send(302, "text/plain", "");
  });
  _server.on("/config/ota", HTTP_GET, []() {
    _server.sendHeader("Location", "/#/firmware", true);
    _server.send(302, "text/plain", "");
  });
  _server.onNotFound(handleNotFound);

  _server.begin();
  _webconfigActive = true;
  logAdd('I', "Webserver gestartet (Web-Build %s)", WEB_BUILD_ID);
}

inline void webconfigLoop() {
  if (_webconfigActive) {
    _server.handleClient();
  }
  if (_rebootAt != 0 && (int32_t)(millis() - _rebootAt) >= 0) {
    _rebootAt = 0;
    delay(60);
    ESP.restart();
  }
}

inline GatewayConfig *webconfigGetConfig() {
  return &_cfg;
}
