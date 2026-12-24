#include "mqtt_bridge.h"
#ifdef ESP32
#include <ESPmDNS.h>
#include <mbedtls/base64.h>
#include <Preferences.h>
#include "logbuf.h"

// Derived class to access WiFiClientSecure's protected sslclient member
struct UpstreamClient : public WiFiClientSecure {
  mbedtls_ssl_context *sslCtx() { return &sslclient->ssl_ctx; }
};
#endif

static char reportTopic[64];
static char requestTopic[64];
static char localReportTopic[64];
static char localRequestTopic[64];

// Map a downstream subscription/publish topic to the printer-side topic.
static String upstreamTopicFor(const String &topic, const GatewayConfig *cfg) {
  if (!cfg || strcmp(cfg->gatewaySerial, cfg->printerSerial) == 0) return topic;
  String pfx = String("device/") + cfg->gatewaySerial;
  if (topic.startsWith(pfx)) {
    return String("device/") + cfg->printerSerial + topic.substring(pfx.length());
  }
  return topic;
}

// DER to PEM conversion using mbedTLS base64
static void derToPem(const uint8_t *der, size_t derLen, char *pem, size_t pemSize) {
  size_t olen = 0;
  mbedtls_base64_encode(NULL, 0, &olen, der, derLen);
  size_t b64Len = (olen / 64) * 65 + olen + 128;
  if (b64Len > pemSize) { pem[0] = 0; return; }
  size_t outLen;
  mbedtls_base64_encode((unsigned char *)pem, pemSize, &outLen, der, derLen);
  // Re-wrap with 64-char lines and PEM headers
  char tmp[3072];
  size_t pos = 0;
  pos += snprintf(tmp + pos, sizeof(tmp) - pos, "-----BEGIN CERTIFICATE-----\n");
  for (size_t off = 0; off < outLen; off += 64) {
    size_t chunk = (outLen - off > 64) ? 64 : (outLen - off);
    memcpy(tmp + pos, pem + off, chunk); pos += chunk;
    tmp[pos++] = '\n';
  }
  pos += snprintf(tmp + pos, sizeof(tmp) - pos, "-----END CERTIFICATE-----\n");
  tmp[pos] = 0;
  memcpy(pem, tmp, pos + 1);
}

MqttBridge::MqttBridge()
  : _localServer(MQTT_LOCAL_PORT),
    _tlsServer(MQTT_PRINTER_PORT),
    _lastReconnect(0), _reconnectDelay(5000), _cfg(nullptr) {
  for (int i = 0; i < MAX_MQTT_CLIENTS; i++) {
    _clients[i].active = false;
    _clients[i].isTls = false;
    _clients[i].client = nullptr;
    _clients[i].subCount = 0;
    _clients[i].lastPid = 0;
    _clients[i].lastActivity = 0;
    _clients[i].remoteIp = IPAddress(0, 0, 0, 0);
    _clients[i].remotePort = 0;
    _clients[i].connectedAt = 0;
  }

  snprintf(reportTopic, sizeof(reportTopic), MQTT_REPORT_TOPIC, PRINTER_SERIAL_DFLT);
  snprintf(requestTopic, sizeof(requestTopic), MQTT_REQUEST_TOPIC, PRINTER_SERIAL_DFLT);
  snprintf(localReportTopic, sizeof(localReportTopic), MQTT_REPORT_TOPIC, PRINTER_SERIAL_DFLT);
  snprintf(localRequestTopic, sizeof(localRequestTopic), MQTT_REQUEST_TOPIC, PRINTER_SERIAL_DFLT);

  _pubsub.setClient(*_upTcp);
  _pubsub.setBufferSize(MQTT_BUFFER_SIZE);
  _pubsub.setCallback([this](char *t, uint8_t *p, unsigned int l) {
    onUpstreamMessage(t, p, l);
  });
}

void MqttBridge::rebind() {
  _localServer.close();
  _localServer.begin();
  _localServer.setNoDelay(true);
  _plainPaused = false;
  WiFiClient drain = _localServer.accept();
  _tlsServer.close();
  _tlsServer.begin();
  _tlsServer.setNoDelay(true);
  WiFiClient drainTls = _tlsServer.accept();
  Serial.println("MQTT: servers rebound (drained)");
}

void MqttBridge::pausePlainServer() {
  if (_plainPaused) return;
  _plainPaused = true;
  _localServer.close();
  _tlsServer.close();
  Serial.println("MQTT: MQTT listeners paused (FTPS data transfer)");
}

void MqttBridge::resumePlainServer() {
  if (!_plainPaused) return;
  _plainPaused = false;
  _localServer.begin();
  _localServer.setNoDelay(true);
  _tlsServer.begin();
  _tlsServer.setNoDelay(true);
  Serial.println("MQTT: MQTT listeners resumed");
}

void MqttBridge::begin(GatewayConfig *cfg) {
  _cfg = cfg;

  // update topic buffers from runtime config
  snprintf(reportTopic, sizeof(reportTopic), MQTT_REPORT_TOPIC, _cfg->printerSerial);
  snprintf(requestTopic, sizeof(requestTopic), MQTT_REQUEST_TOPIC, _cfg->printerSerial);
  snprintf(localReportTopic, sizeof(localReportTopic), MQTT_REPORT_TOPIC, _cfg->gatewaySerial);
  snprintf(localRequestTopic, sizeof(localRequestTopic), MQTT_REQUEST_TOPIC, _cfg->gatewaySerial);

  Serial.printf("MQTT: topics report='%s' request='%s' localReport='%s' localRequest='%s'\n",
                reportTopic, requestTopic, localReportTopic, localRequestTopic);

  _localServer.begin();
  _localServer.setNoDelay(true);

  _tlsServer.begin();
  _tlsServer.setNoDelay(true);

  // Generate or load self-signed device cert for TLS server (CA=FALSE, EKU+SAN)
#ifdef ESP32
  {
    // Free up old NVS namespaces
    // Clear legacy NVS namespaces — intentionally excludes "mqttg40" (current)
    for (const char *ns : {"mqttgate", "mqttg2", "mqttg3", "mqttg4", "mqttg5", "mqttg6", "mqttg7", "mqttg8", "mqttg9", "mqttg10", "mqttg11", "mqttg12", "mqttg13", "mqttg14", "mqttg15", "mqttg16", "mqttg17", "mqttg18", "mqttg19", "mqttg20", "mqttg21", "mqttg22", "mqttg23", "mqttg24", "mqttg25", "mqttg26", "mqttg27", "mqttg28", "mqttg29", "mqttg30", "mqttg31", "mqttg32", "mqttg33", "mqttg34", "mqttg35", "mqttg36", "mqttg37", "mqttg38", "mqttg39"}) {
      Preferences oldPrefs;
      oldPrefs.begin(ns, false);
      oldPrefs.clear();
      oldPrefs.end();
    }

    Preferences prefs;
            prefs.begin("mqttg40", false);
    _certLen = prefs.getBytes("certDer", _certDer, sizeof(_certDer));
    _keyLen = prefs.getBytes("keyDer", _keyDer, sizeof(_keyDer));
    _caLen = prefs.getBytes("caDer", _caDer, sizeof(_caDer));
    bool loaded = (_certLen > 0 && _keyLen > 0 && _caLen > 0);
    prefs.end();

    if (!loaded) {
      // Wait for STA IP if station mode is configured
      if (strlen(_cfg->stationSsid) > 0) {
        unsigned long start = millis();
        while (!WiFi.isConnected() && millis() - start < 15000) delay(100);
      }
      IPAddress localIP = WiFi.isConnected() ? WiFi.localIP() : WiFi.softAPIP();
      Serial.printf("MQTT: generating cert with IP %s\n", localIP.toString().c_str());
      uint8_t ipBytes[4] = { localIP[0], localIP[1], localIP[2], localIP[3] };
      if (!generateCertChain(_cfg->gatewaySerial, _certDer, &_certLen,
                              _keyDer, &_keyLen,
                              _caDer, &_caLen,
                              ipBytes)) {
        Serial.println("MQTT: cert generation failed!");
      } else {
        prefs.begin("mqttg40", false);
        prefs.putBytes("certDer", _certDer, _certLen);
        prefs.putBytes("keyDer", _keyDer, _keyLen);
        prefs.putBytes("caDer", _caDer, _caLen);
        prefs.end();
    Serial.printf("MQTT: generated & saved cert chain (%d bytes) + CA (%d bytes) SN=%s\n",
                  _certLen, _caLen, _cfg->gatewaySerial);
      }
    } else {
      Serial.printf("MQTT: loaded cert chain from flash (%d bytes) + CA (%d bytes) SN=%s\n",
                    _certLen, _caLen, _cfg->gatewaySerial);
    }
    derToPem(_certDer, _certLen, _certPem, sizeof(_certPem));
    derToPem(_caDer, _caLen, _caPem, sizeof(_caPem));
    Serial.printf("MQTT: CA PEM follows\n%s\nMQTT: CA PEM END\n", _caPem);
    Serial.printf("MQTT: Server cert PEM follows\n%s\nMQTT: Server cert PEM END\n", _certPem);
  }
#endif

  Serial.println("MQTT: local server ready on port 1883");
}

const char *MqttBridge::getTlsCert() {
#ifdef ESP32
  if (_caPem[0]) return _caPem;
#endif
  return "-----BEGIN CERTIFICATE-----\n"
         "-----END CERTIFICATE-----\n";
}

void MqttBridge::loop() {
  if (!_upTcp || !_pubsub.connected()) {
    // Attempt upstream MQTT connection (only if printer is configured and WiFi is up)
    if (WiFi.isConnected() && _cfg && strlen(_cfg->printerHost) > 0) {
      unsigned long now = millis();
      if (now - _lastReconnect >= _reconnectDelay) {
        _lastReconnect = now;
        if (connectUpstream()) {
          _reconnectDelay = 5000;
          _lastConnectFailed = false;
          char sn[64];
          strncpy(sn, _cfg->printerSerial, sizeof(sn) - 1);
          sn[sizeof(sn) - 1] = 0;
          const char *extraTopics[] = {
            "device/%s/report",
            "device/%s/status",
            "device/%s/info",
            "device/%s/telemetry",
            "device/%s/push",
            "%s/report",
            "report/%s",
          };
          for (auto *fmt : extraTopics) {
            char topic[64];
            snprintf(topic, sizeof(topic), fmt, sn);
            _pubsub.subscribe(topic, 0);
          }
          for (int i = 0; i < MAX_MQTT_CLIENTS; i++) {
            if (_clients[i].active) {
              for (uint8_t s = 0; s < _clients[i].subCount; s++) {
                String upTopic = upstreamTopicFor(_clients[i].subs[s].topic, _cfg);
                _pubsub.subscribe(upTopic.c_str(),
                                  _clients[i].subs[s].qos);
              }
            }
          }
        } else {
          _lastConnectFailed = true;
          unsigned long nextDelay = (_reconnectDelay < 15000) ? _reconnectDelay * 2 : 30000;
          if (nextDelay > 30000) nextDelay = 30000;
          Serial.printf("MQTT: upstream connect failed (retry in %lu ms)\n", nextDelay);
          _reconnectDelay = nextDelay;
        }
      }
    }
  } else {
    _reconnectDelay = 5000;
    _pubsub.loop();
  }

  int ac;
  while ((ac = acceptClient()) >= 0) {}
  if (ac < -1) Serial.printf("MQTT: acceptClient returned %d\n", ac);

  for (int i = 0; i < MAX_MQTT_CLIENTS; i++) {
    if (!_clients[i].active) continue;

    // Continue TLS handshake for pending clients
    if (_clients[i].isTls) {
      TlsWiFiClient *tls = (TlsWiFiClient *)_clients[i].client;
      if (!tls->handshakeDone()) {
        int hs = tls->continueHandshake();
        if (hs == 0) continue;   // still handshaking
        if (hs < 0) {            // handshake failed
          Serial.printf("MQTT: TLS handshake failed for client %d\n", i);
          logAdd('W', "MQTT TLS handshake failed (client %d)", i);
          disconnectClient(i);
          continue;
        }
        Serial.printf("MQTT: TLS handshake done for client %d\n", i);
        logAdd('I', "MQTT TLS handshake OK (client %d)", i);
        // Fall through to handle MQTT once handshake completes
      }
    }

    if (!_clients[i].client->connected()) {
      disconnectClient(i);
      continue;
    }
    handleClient(i);
  }
}

bool MqttBridge::isConnected() {
  return _upTcp && _pubsub.connected();
}

int MqttBridge::activeClients() const {
  int n = 0;
  for (int i = 0; i < MAX_MQTT_CLIENTS; i++) {
    if (_clients[i].active) n++;
  }
  return n;
}

int MqttBridge::getClients(GatewayClientSnapshot *out, int max) const {
  if (!out || max <= 0) return 0;
  int n = 0;
  for (int i = 0; i < MAX_MQTT_CLIENTS && n < max; i++) {
    if (!_clients[i].active) continue;
    GatewayClientSnapshot &g = out[n++];
    snprintf(g.ip, sizeof(g.ip), "%s", _clients[i].remoteIp.toString().c_str());
    g.port = _clients[i].remotePort;
    g.tls = _clients[i].isTls;
    snprintf(g.name, sizeof(g.name), "%s", _clients[i].clientId.c_str());
    g.connectedAt = _clients[i].connectedAt;
    g.lastActivity = _clients[i].lastActivity;
    g.subs = _clients[i].subCount;
  }
  return n;
}

MqttStatus MqttBridge::getStatus() {
  if (_upTcp && _pubsub.connected()) return MQTT_UP;
  // Printer is on LAN — unreachable when station WiFi is down
  if (!WiFi.isConnected()) return MQTT_IDLE;
  if (_cfg && strlen(_cfg->printerHost) > 0) {
    return MQTT_TRYING;
  }
  return MQTT_IDLE;
}

// ------------------------------------------------------------------
// upstream
// ------------------------------------------------------------------
bool MqttBridge::connectUpstream() {
  if (!_cfg) return false;
  delete _upTcp;
#ifdef ESP32
  _upTcp = new UpstreamClient();
  _upSslCtx = nullptr;
#else
  _upTcp = new WiFiClientSecure();
#endif
  _upTcp->setInsecure();
  // Keep upstream attempts short so a dead printer cannot stall the whole
  // gateway (web UI, downstream MQTT clients, camera and FTPS).
  // NetworkClientSecure timeout is in milliseconds; handshake timeout in seconds.
  _upTcp->setConnectionTimeout(3000);
  _upTcp->setHandshakeTimeout(3);
  _pubsub.setSocketTimeout(4);

  const char *host = _cfg->printerHost;
  char resolved[64];
#ifdef ESP32
  size_t hl = strlen(host);
  if (hl > 6 && strcmp(host + hl - 6, ".local") == 0 && WiFi.isConnected()) {
    char name[64];
    size_t nl = hl - 6;
    memcpy(name, host, nl);
    name[nl] = '\0';
    IPAddress ip = MDNS.queryHost(name, 3000);
    if (ip != IPAddress(0, 0, 0, 0)) {
      snprintf(resolved, sizeof(resolved), "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
      host = resolved;
      Serial.printf("mqtt: resolved %s.local -> %s\n", name, host);
    }
  }
#endif
  if (!_upTcp->connect(host, MQTT_PRINTER_PORT)) {
#ifdef ESP32
    delete _upTcp; _upTcp = nullptr; _upSslCtx = nullptr;
#else
    delete _upTcp; _upTcp = nullptr;
#endif
    return false;
  }
#ifdef ESP32
  _upSslCtx = static_cast<UpstreamClient*>(_upTcp)->sslCtx();
  const char *upCs = mbedtls_ssl_get_ciphersuite(_upSslCtx);
  Serial.printf("TLS: upstream cipher=%s\n", upCs ? upCs : "?");
#endif
  _pubsub.setClient(*_upTcp);

  char willTopic[64];
  snprintf(willTopic, sizeof(willTopic), "device/%s/status", _cfg->printerSerial);

  char clientId[48];
  snprintf(clientId, sizeof(clientId), "BambuTagger-%s", _cfg->printerSerial);

  bool ok = _pubsub.connect(clientId, "bblp", _cfg->printerCode,
                            willTopic, 1, true, "offline");
  if (ok) {
    _pubsub.publish(willTopic, "online", true);
    Serial.printf("MQTT: upstream connected to %s\n", host);
  } else {
    Serial.printf("MQTT: upstream CONNECT failed (state=%d)\n", (int)_pubsub.state());
#ifdef ESP32
    delete _upTcp; _upTcp = nullptr; _upSslCtx = nullptr;
#else
    delete _upTcp; _upTcp = nullptr;
#endif
  }
  return ok;
}

static bool topicMatchesSub(const String &topic, const String &sub) {
  int ti = 0, si = 0;
  int tl = topic.length(), sl = sub.length();

  while (ti < tl && si < sl) {
    if (sub[si] == '#') return true;
    if (sub[si] == '+') {
      // skip this level in topic
      while (ti < tl && topic[ti] != '/') ti++;
      si++;
      // skip '/' delimiter in both
      if (ti < tl && topic[ti] == '/') ti++;
      if (si < sl && sub[si] == '/') si++;
      continue;
    }
    if (topic[ti] != sub[si]) return false;
    ti++;
    si++;
  }

  // both exhausted
  if (ti == tl && si == sl) return true;
  // sub has trailing "/#"  (e.g. "device/#")
  if (si <= sl - 2 && sub.substring(si) == "/#") return true;
  // sub has bare "#" at current position
  if (si < sl && sub[si] == '#') return true;

  return false;
}

void MqttBridge::onUpstreamMessage(char *topic, uint8_t *payload, unsigned int len) {
  String orig = topic;
  String local = orig;
  if (_cfg && strcmp(_cfg->printerSerial, _cfg->gatewaySerial) != 0) {
    String prefix = String("device/") + _cfg->printerSerial;
    if (local.startsWith(prefix)) {
      local = String("device/") + _cfg->gatewaySerial + local.substring(prefix.length());
    }
  }
  // Downstream clients may be configured with either the gateway serial
  // (discovered as a virtual printer) or the real printer serial (legacy
  // configuration pointed at the gateway host). Match subscriptions against
  // both topic variants and deliver using the serial the client subscribed to.
  for (int i = 0; i < MAX_MQTT_CLIENTS; i++) {
    if (!_clients[i].active) continue;
    for (uint8_t s = 0; s < _clients[i].subCount; s++) {
      const String &sub = _clients[i].subs[s].topic;
      if (topicMatchesSub(local, sub)) {
        sendPublish(*_clients[i].client, local, payload, len, 0);
        _forwarded++;
        break;
      }
      if (local != orig && topicMatchesSub(orig, sub)) {
        sendPublish(*_clients[i].client, orig, payload, len, 0);
        _forwarded++;
        break;
      }
    }
  }
}

// ------------------------------------------------------------------
// downstream client management
// ------------------------------------------------------------------
int MqttBridge::acceptClient() {
  // Try TLS server (port 8883)
  {
    WiFiClient raw = _tlsServer.accept();
    if (raw) {
      if (!raw.connected()) { raw.stop(); return -1; }
      IPAddress remoteIp = raw.remoteIP();
      uint16_t remotePort = raw.remotePort();
      int slot = -1;
      for (int i = 0; i < MAX_MQTT_CLIENTS; i++) {
        if (!_clients[i].active) { slot = i; break; }
      }
      if (slot < 0) {
        Serial.printf("MQTT: TLS client from %s rejected (all %d slots in use)\n",
                      raw.remoteIP().toString().c_str(), MAX_MQTT_CLIENTS);
        raw.stop();
        return -2;
      }
      if (ESP.getFreeHeap() < TLS_MIN_FREE_HEAP) {
        Serial.printf("MQTT: TLS client from %s rejected (low heap %u)\n",
                      raw.remoteIP().toString().c_str(), (unsigned)ESP.getFreeHeap());
        raw.stop();
        return -1;
      }
      raw.setNoDelay(true);
      Serial.printf("MQTT: accept from %s:%d -> %s:%d\n",
                    raw.remoteIP().toString().c_str(), raw.remotePort(),
                    raw.localIP().toString().c_str(), raw.localPort());
      logAdd('I', "MQTT TLS client from %s", raw.remoteIP().toString().c_str());

      // Give clients a brief moment to send their TLS ClientHello. If it
      // arrives later (some Windows/OpenSSL clients pause after TCP connect),
      // do NOT drop the socket: mbedTLS will simply return WANT_READ and the
      // main loop keeps polling until the ClientHello arrives.
      int peeked = -1;
      for (int w = 0; w < 20; w++) {
        if (!raw.connected()) break;
        if (raw.available() > 0) {
          peeked = raw.read();
          break;
        }
        delay(5);
      }
      if (peeked >= 0) {
        Serial.printf("MQTT: TLS first byte after %d ms\n", 0);
      } else {
        Serial.printf("MQTT: TLS no ClientHello within 100 ms - waiting\n");
        logAdd('I', "MQTT TLS waiting for ClientHello from %s", raw.remoteIP().toString().c_str());
      }

      // Client sent data - restore the byte and do TLS; otherwise start the
      // non-blocking handshake and wait for data in the main loop.
      WiFiClient *rawTcp = new WiFiClient(raw);
      TlsWiFiClient *tls = new TlsWiFiClient();
      if (!tls->beginDer(rawTcp, _certDer, _certLen, _keyDer, _keyLen)) {
        Serial.println("MQTT: TLS beginDer failed");
        logAdd('E', "MQTT TLS beginDer failed for %s", raw.remoteIP().toString().c_str());
        delete tls;
        return -1;
      }

      // Feed the peeked byte back through the TLS client
      if (peeked >= 0) tls->feedData((uint8_t)peeked);

      _clients[slot].client = tls;
      _clients[slot].active = true;
      _clients[slot].isTls = true;
      _clients[slot].subCount = 0;
      _clients[slot].lastPid = 0;
      _clients[slot].remoteIp = remoteIp;
      _clients[slot].remotePort = remotePort;
      _clients[slot].connectedAt = millis();
      _clients[slot].lastActivity = _clients[slot].connectedAt;
      _clients[slot].clientId = "";
      char lbl[6];
      snprintf(lbl, sizeof(lbl), "T%d", slot);
      tls->setLabel(lbl);
      Serial.printf("MQTT: TLS client %d from %s\n", slot, raw.remoteIP().toString().c_str());
      return slot;
    }
  }

  // Try plain server (port 1883)
  {
    WiFiClient plain = _localServer.accept();
    if (!plain) return -1;

    int slot = -1;
    for (int i = 0; i < MAX_MQTT_CLIENTS; i++) {
      if (!_clients[i].active) { slot = i; break; }
    }
    if (slot < 0) {
      Serial.printf("MQTT: plain client from %s rejected (all %d slots in use)\n",
                    plain.remoteIP().toString().c_str(), MAX_MQTT_CLIENTS);
      plain.stop();
      return -2;
    }

    IPAddress remoteIp = plain.remoteIP();
    uint16_t remotePort = plain.remotePort();
    WiFiClient *c = new WiFiClient(plain);
    if (!c || !c->connected()) {
      delete c;
      return -1;
    }
    c->setNoDelay(true);
    Serial.printf("MQTT: plain client from %s\n", c->remoteIP().toString().c_str());
    logAdd('I', "MQTT plain client from %s", c->remoteIP().toString().c_str());

    _clients[slot].client = c;
    _clients[slot].active = true;
    _clients[slot].isTls = false;
    _clients[slot].subCount = 0;
    _clients[slot].lastPid = 0;
    _clients[slot].remoteIp = remoteIp;
    _clients[slot].remotePort = remotePort;
    _clients[slot].connectedAt = millis();
    _clients[slot].lastActivity = _clients[slot].connectedAt;
    _clients[slot].clientId = "";
    return slot;
  }
}

void MqttBridge::disconnectClient(int idx) {
  if (!_clients[idx].active) return;
  _clients[idx].subCount = 0;
  if (_clients[idx].client) {
    if (_clients[idx].isTls) {
      TlsWiFiClient *tls = static_cast<TlsWiFiClient *>(_clients[idx].client);
      if (!tls->handshakeDone()) {
        logAdd('W', "MQTT TLS client %d closed before handshake", idx);
      }
      tls->stop();
      delete tls;
    } else {
      _clients[idx].client->stop();
      delete _clients[idx].client;
    }
    _clients[idx].client = nullptr;
  }
  _clients[idx].active = false;
  _clients[idx].isTls = false;
  _clients[idx].clientId = "";
  _clients[idx].remoteIp = IPAddress(0, 0, 0, 0);
  _clients[idx].remotePort = 0;
  _clients[idx].connectedAt = 0;
}

// ------------------------------------------------------------------
// downstream MQTT packet handling
// ------------------------------------------------------------------
void MqttBridge::handleClient(int idx) {
  MqttClientCtx &cl = _clients[idx];
  WiFiClient &c = *cl.client;

  uint8_t header;
  int headerRead = c.read();
  if (headerRead < 0) { return; }
  header = (uint8_t)headerRead;
  cl.lastActivity = millis();

  uint8_t type = (header >> 4) & 0x0F;
  uint32_t remaining = 0;
  if (!readRemainingLength(c, remaining)) return;
  if (remaining > MQTT_BUFFER_SIZE) {
    // A packet larger than our upstream buffer cannot be forwarded or
    // processed safely; drop the connection instead of desynchronising.
    Serial.printf("MQTT: client %d packet too large (%u)\n", idx, (unsigned)remaining);
    disconnectClient(idx);
    return;
  }

  switch (type) {
    case 1: { // CONNECT
      // Dump CONNECT variable header + payload
      uint8_t *connBuf = new uint8_t[remaining + 1];
      size_t connPos = 0;
      while (remaining > 0) {
        uint32_t chunk = (remaining > 32) ? 32 : remaining;
        if (!readBytes(c, connBuf + connPos, chunk)) { delete[] connBuf; return; }
        connPos += chunk;
        remaining -= chunk;
      }
      connBuf[connPos] = 0;

      // Parse CONNECT fields
      if (connPos >= 6) {
        int off = 0;
        uint16_t pnLen = (connBuf[off] << 8) | connBuf[off+1]; off += 2;
        String protoName = String((char *)(connBuf + off), pnLen); off += pnLen;
        uint8_t level = connBuf[off++];
        uint8_t flags = connBuf[off++];  // bit 0: reserved, 1: clean, 2: will, 3: willQos1, 4: willQos2, 5: willRetain, 6: pwd, 7: user
        uint16_t keepalive = (connBuf[off] << 8) | connBuf[off+1]; off += 2;
        // Client ID
        uint16_t cidLen = connPos > off + 1 ? (connBuf[off] << 8) | connBuf[off+1] : 0; off += 2;
        String clientId;
        if (cidLen > 0 && off + cidLen <= connPos) {
          clientId = String((char *)(connBuf + off), cidLen); off += cidLen;
        }
        cl.clientId = clientId;
        Serial.printf("MQTT: CONNECT '%s' proto=%s level=%u keepalive=%u\n",
                      clientId.c_str(), protoName.c_str(), level, keepalive);
        logAdd('I', "MQTT CONNECT '%s' (client %d)", clientId.c_str(), idx);
      }
      delete[] connBuf;

      sendConnAck(c, false, 0);
      // Pre-read: fetch any data the client pipelined right after CONNECT so
      // it is not lost while the next loop iteration handles the client.
      if (cl.isTls) {
        TlsWiFiClient *tls = (TlsWiFiClient *)&c;
        delay(10);
        uint8_t preBuf[512];
        int preR = c.read(preBuf, sizeof(preBuf));
        if (preR > 0) tls->bufferReadData(preBuf, preR);
      }
      break;
    }

    case 3: { // PUBLISH
      uint8_t tlenBuf[2];
      if (!readBytes(c, tlenBuf, 2)) return;
      uint16_t tlen = (tlenBuf[0] << 8) | tlenBuf[1];
      char topic[128];
      uint16_t rlen = (tlen < sizeof(topic) - 1) ? tlen : sizeof(topic) - 1;
      for (uint16_t i = 0; i < rlen; i++) {
        uint8_t ch;
        if (!readByte(c, ch)) return;
        topic[i] = (char)ch;
      }
      topic[rlen] = 0;
      for (uint16_t i = rlen; i < tlen; i++) {
        uint8_t ch;
        if (!readByte(c, ch)) return;
      }

      uint8_t qos = (header >> 1) & 0x03;
      uint16_t pid = 0;
      if (qos > 0) {
        uint8_t pidBuf[2];
        if (!readBytes(c, pidBuf, 2)) return;
        pid = (pidBuf[0] << 8) | pidBuf[1];
      }

      uint32_t payloadLen = remaining - 2 - tlen - (qos > 0 ? 2 : 0);
      uint32_t toRead = (payloadLen > MQTT_BUFFER_SIZE) ? MQTT_BUFFER_SIZE : payloadLen;
      uint8_t *payload = new uint8_t[toRead + 1];
      if (toRead > 0 && !readBytes(c, payload, toRead)) { delete[] payload; return; }
      payload[toRead] = 0;
      // Drain any excess payload bytes we could not buffer.
      uint32_t excess = payloadLen - toRead;
      while (excess > 0) {
        uint8_t ch;
        if (!readByte(c, ch)) { delete[] payload; return; }
        excess--;
      }

      logAdd('I', "MQTT PUB %s (%u B)", topic, (unsigned)payloadLen);
      // Fake printer responses when no real printer is connected.
      if (!_pubsub.connected()) {
        int tlen = strlen(topic);
        static const char reqSuffix[] = "/request";
        static const int slen = sizeof(reqSuffix) - 1;
        if (tlen > slen && strcmp(topic + tlen - slen, reqSuffix) == 0) {
          char respTopic[128];
          memcpy(respTopic, topic, tlen - slen);
          memcpy(respTopic + tlen - slen, "/report", 7);
          respTopic[tlen - slen + 7] = '\0';

          if (strstr((const char *)payload, "\"get_version\"")) {
            char seq[16] = "0";
            const char *s = strstr((const char *)payload, "\"sequence_id\"");
            if (s) {
              s = strchr(s, ':');
              if (s) {
                s++;
                while (*s == ' ' || *s == '\"') s++;
                const char *e = s;
                while (*e && *e != '\"' && *e != ' ' && *e != ',' && *e != '}') e++;
                size_t slen = e - s;
                if (slen > 0 && slen < sizeof(seq)) {
                  memcpy(seq, s, slen);
                  seq[slen] = 0;
                }
              }
            }

            char resp[384];
            const char *model = _cfg ? _cfg->printerModel : PRINTER_MODEL_DFLT;
            const char *serial = _cfg ? _cfg->printerSerial : PRINTER_SERIAL_DFLT;
            int rlen2 = snprintf(resp, sizeof(resp),
              "{\"info\":{\"command\":\"get_version\",\"sequence_id\":\"%s\","
              "\"version\":\"" VERSION "\",\"module\":\"%s\",\"model\":\"%s\","
              "\"serial\":\"%s\",\"online\":\"true\"}}",
              seq, model, model, serial);
            sendPublish(c, respTopic, (uint8_t *)resp, rlen2, 0);
          }

          if (strstr((const char *)payload, "\"pushall\"")) {
            char resp[512];
            const char *serial = _cfg ? _cfg->printerSerial : PRINTER_SERIAL_DFLT;
            int rlen2 = snprintf(resp, sizeof(resp),
              "{\"print\":{\"command\":\"pushall\",\"sequence_id\":\"0\","
              "\"serial\":\"%s\","
              "\"gcode_state\":\"IDLE\",\"subtask_name\":\"\",\"project_id\":\"\","
              "\"gcode_file\":\"\",\"mc_percent\":0,\"mc_remaining_time\":0,"
              "\"layer_num\":0,\"total_layer_num\":0,"
              "\"nozzle_temper\":25.1,\"nozzle_target_temper\":0,"
              "\"bed_temper\":25.2,\"bed_target_temper\":0,"
              "\"chamber_temper\":25.0,\"spd_mag\":100,"
              "\"wifi_signal\":\"-50dBm\",\"sdcard\":true}}",
              serial);
            sendPublish(c, respTopic, (uint8_t *)resp, rlen2, 0);
          }
        }
      }

      bool upConn = _pubsub.connected();
      bool pubOk = _pubsub.publish(requestTopic, payload, toRead, false);
      if (upConn && !pubOk) {
        Serial.printf("MQTT: upstream publish failed (len=%u state=%d)\n",
                      (unsigned)toRead, (int)_pubsub.state());
      }

      if (qos == 1) {
        uint8_t ackBuf[2] = {(uint8_t)(pid >> 8), (uint8_t)(pid & 0xFF)};
        c.write((uint8_t)0x40);
        writeRemainingLength(c, 2);
        c.write(ackBuf, 2);
      }
      delete[] payload;
      break;
    }

    case 8: { // SUBSCRIBE
      uint8_t pidBuf[2];
      if (!readBytes(c, pidBuf, 2)) return;
      uint16_t pid = (pidBuf[0] << 8) | pidBuf[1];

      uint8_t topicCount = 0;
      uint32_t rp = remaining - 2;
      while (rp > 0) {
        uint8_t tlenBuf[2];
        if (!readBytes(c, tlenBuf, 2)) return;
        uint16_t tlen = (tlenBuf[0] << 8) | tlenBuf[1];
        String subTopic;
        subTopic.reserve(tlen + 1);
        for (uint16_t i = 0; i < tlen; i++) {
          uint8_t ch;
          if (!readByte(c, ch)) return;
          subTopic += (char)ch;
        }
        uint8_t subOpts;
        if (!readByte(c, subOpts)) return;
        rp -= 3 + tlen;
        topicCount++;

        if (cl.subCount < MAX_MQTT_CLIENTS) {
          cl.subs[cl.subCount].topic = subTopic;
          cl.subs[cl.subCount].qos = subOpts & 0x03;
          cl.subCount++;
        }
        // Translate gateway serial to printer serial in the subscription topic
        String upTopic = upstreamTopicFor(subTopic, _cfg);
        logAdd('I', "MQTT SUB %s (client %d)", subTopic.c_str(), idx);
        bool subOk = _pubsub.subscribe(upTopic.c_str(), subOpts & 0x03);
        if (_pubsub.connected() && !subOk) {
          Serial.printf("MQTT: upstream subscribe failed for '%s'\n", upTopic.c_str());
        }
      }

      sendSubAck(c, pid, topicCount);

      // In fake printer mode (upstream disconnected), send printer identity
      // immediately after subscribe so Bambu Studio auto-detects serial/model.
      if (!_pubsub.connected() && _cfg) {
        static const char reportPrefix[] = "device/";
        String r1 = String(reportPrefix) + _cfg->gatewaySerial + "/report";
        String r2 = String(reportPrefix) + _cfg->printerSerial + "/report";
        for (uint8_t s = 0; s < cl.subCount; s++) {
          String rt;
          if (topicMatchesSub(r1, cl.subs[s].topic))
            rt = r1;
          else if (topicMatchesSub(r2, cl.subs[s].topic))
            rt = r2;
          if (rt.length() > 0) {
            char buf[384];
            int n = snprintf(buf, sizeof(buf),
              "{\"info\":{\"command\":\"get_version\",\"sequence_id\":\"0\","
              "\"version\":\"" VERSION "\",\"module\":\"%s\",\"model\":\"%s\","
              "\"serial\":\"%s\",\"online\":\"true\"}}",
              _cfg->printerModel, _cfg->printerModel, _cfg->printerSerial);
            sendPublish(c, rt, (uint8_t *)buf, n, 0);
            break;
          }
        }
      }

      break;
    }

    case 10: { // UNSUBSCRIBE
      uint8_t pidBuf[2];
      if (!readBytes(c, pidBuf, 2)) return;
      uint16_t pid = (pidBuf[0] << 8) | pidBuf[1];

      uint32_t rp = remaining - 2;
      while (rp > 0) {
        uint8_t tlenBuf[2];
        if (!readBytes(c, tlenBuf, 2)) return;
        uint16_t tlen = (tlenBuf[0] << 8) | tlenBuf[1];
        String unsubTopic;
        unsubTopic.reserve(tlen + 1);
        for (uint16_t i = 0; i < tlen; i++) {
          uint8_t ch;
          if (!readByte(c, ch)) return;
          unsubTopic += (char)ch;
        }
        rp -= 2 + tlen;

        for (uint8_t s = 0; s < cl.subCount; s++) {
          if (cl.subs[s].topic == unsubTopic) {
            for (uint8_t k = s; k < cl.subCount - 1; k++) cl.subs[k] = cl.subs[k + 1];
            cl.subCount--;
            break;
          }
        }

        String upTopic = upstreamTopicFor(unsubTopic, _cfg);
        bool stillWanted = false;
        for (int j = 0; j < MAX_MQTT_CLIENTS && !stillWanted; j++) {
          if (!_clients[j].active || j == idx) continue;
          for (uint8_t s = 0; s < _clients[j].subCount; s++) {
            if (upstreamTopicFor(_clients[j].subs[s].topic, _cfg) == upTopic) {
              stillWanted = true;
              break;
            }
          }
        }
        if (!stillWanted) {
          _pubsub.unsubscribe(upTopic.c_str());
        }
      }

      sendUnsubAck(c, pid);
      break;
    }

    case 12: // PINGREQ
      sendPingResp(c);
      break;

    case 14: // DISCONNECT
      disconnectClient(idx);
      break;

    default:
      uint8_t buf[32];
      while (remaining > 0) {
        uint32_t chunk = (remaining > sizeof(buf)) ? sizeof(buf) : remaining;
        if (!readBytes(c, buf, chunk)) return;
        remaining -= chunk;
      }
      break;
  }
}

// ------------------------------------------------------------------
// MQTT packet writers
// ------------------------------------------------------------------
size_t MqttBridge::sendConnAck(WiFiClient &c, bool sp, uint8_t rc) {
  uint8_t pkt[4] = {0x20, 0x02, (uint8_t)(sp ? 1 : 0), rc};
  return c.write(pkt, 4);
}

void MqttBridge::sendSubAck(WiFiClient &c, uint16_t pid, uint8_t count) {
  uint8_t pkt[4 + MAX_MQTT_CLIENTS];
  size_t n = 0;
  pkt[n++] = 0x90;
  uint8_t len = 2 + count;
  pkt[n++] = len;  // < 128, single-byte remaining length
  pkt[n++] = (uint8_t)(pid >> 8);
  pkt[n++] = (uint8_t)(pid & 0xFF);
  for (uint8_t i = 0; i < count && i < MAX_MQTT_CLIENTS; i++) pkt[n++] = 0x00;
  c.write(pkt, n);
}

void MqttBridge::sendUnsubAck(WiFiClient &c, uint16_t pid) {
  uint8_t pkt[4] = {0xB0, 0x02, (uint8_t)(pid >> 8), (uint8_t)(pid & 0xFF)};
  c.write(pkt, sizeof(pkt));
}

void MqttBridge::sendPingResp(WiFiClient &c) {
  uint8_t pkt[2] = {0xD0, 0x00};
  c.write(pkt, sizeof(pkt));
}

void MqttBridge::sendPublish(WiFiClient &c, const String &topic,
                             const uint8_t *payload, uint32_t len,
                             uint8_t qos) {
  uint16_t tlen = topic.length();
  uint32_t remaining = 2 + tlen + len + (qos > 0 ? 2 : 0);
  uint8_t remHdr[4];
  size_t remLen = 0;
  uint32_t v = remaining;
  do {
    uint8_t b = v % 128;
    v /= 128;
    if (v > 0) b |= 0x80;
    remHdr[remLen++] = b;
  } while (v > 0);

  size_t total = 1 + remLen + 2 + tlen + (qos > 0 ? 2 : 0) + len;
  uint8_t *pkt = (uint8_t *)malloc(total);
  if (!pkt) return;
  size_t n = 0;
  pkt[n++] = (uint8_t)((3 << 4) | (qos << 1));
  memcpy(pkt + n, remHdr, remLen);
  n += remLen;
  pkt[n++] = (uint8_t)(tlen >> 8);
  pkt[n++] = (uint8_t)(tlen & 0xFF);
  for (uint16_t i = 0; i < tlen; i++) pkt[n++] = (uint8_t)topic[i];
  if (qos > 0) {
    pkt[n++] = 0;
    pkt[n++] = 0;
  }
  if (len > 0) {
    memcpy(pkt + n, payload, len);
    n += len;
  }

  // Send header + payload in one contiguous buffer. For typical 7-8 KB
  // printer reports this is a single TLS record per client instead of
  // several tiny writes, which keeps the main loop responsive with up to
  // 8 concurrent TLS clients.
  constexpr size_t CHUNK = 8192;
  size_t off = 0;
  while (off < total) {
    size_t chunk = (total - off > CHUNK) ? CHUNK : (total - off);
    size_t w = c.write(pkt + off, chunk);
    if (w == 0) break;
    off += w;
  }
  free(pkt);
}

// ------------------------------------------------------------------
// wire-level helpers
// ------------------------------------------------------------------
bool MqttBridge::readByte(WiFiClient &c, uint8_t &b) {
  int v = c.read();
  if (v >= 0) { b = (uint8_t)v; return true; }
  // Retry with short delays — gives TLS data time to arrive and decrypt
  for (int i = 0; i < 10; i++) {
    delay(5);
    v = c.read();
    if (v >= 0) { b = (uint8_t)v; return true; }
    if (!c.connected()) break;
  }
  return false;
}

bool MqttBridge::readRemainingLength(WiFiClient &c, uint32_t &len) {
  len = 0;
  uint32_t multiplier = 1;
  for (int i = 0; i < 4; i++) {
    uint8_t b;
    if (!readByte(c, b)) return false;
    len += (b & 0x7F) * multiplier;
    multiplier *= 128;
    if (!(b & 0x80)) return true;
  }
  return false;
}

bool MqttBridge::readBytes(WiFiClient &c, uint8_t *buf, uint32_t len) {
  unsigned long start = millis();
  while (len > 0) {
    int got = c.read(buf, len);
    if (got > 0) {
      buf += got;
      len -= got;
      start = millis();
      continue;
    }
    if (!c.connected()) return false;
    if (millis() - start > 500) return false;
    delay(2);
  }
  return true;
}

void MqttBridge::writeRemainingLength(WiFiClient &c, uint32_t len) {
  do {
    uint8_t b = len % 128;
    len /= 128;
    if (len > 0) b |= 0x80;
    c.write(b);
  } while (len > 0);
}
