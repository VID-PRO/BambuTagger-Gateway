#include "ftps_proxy.h"

#ifdef ESP32
#include <ESPmDNS.h>
#include <WiFi.h>
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/error.h>
#include <mbedtls/ssl_ciphersuites.h>
#include <string.h>
#include "tls_client.h"
#include "logbuf.h"

#ifndef MBEDTLS_ERR_NET_SEND_FAILED
#define MBEDTLS_ERR_NET_SEND_FAILED (-0x004E)
#endif
#ifndef MBEDTLS_ERR_NET_RECV_FAILED
#define MBEDTLS_ERR_NET_RECV_FAILED (-0x004C)
#endif

// ---------------------------------------------------------------------------
// TLS client towards the printer (control + data channel).
// Needed because the data channel must resume the TLS session of the control
// connection (vsftpd requires TLS session reuse).  WiFiClientSecure does not
// expose mbedtls_ssl_session, so this uses mbedTLS directly on a WiFiClient.
// Large allocations are served from PSRAM by the global mbedTLS allocator
// installed in setup().
// ---------------------------------------------------------------------------
class FtpsTlsClient {
public:
  FtpsTlsClient() {}
  ~FtpsTlsClient() { stop(); }

  bool connect(const char *host, uint16_t port, mbedtls_ssl_session *session, uint32_t timeoutMs) {
    if (!beginConnect(host, port, session)) return false;
    for (;;) {
      int r = stepHandshake(timeoutMs);
      if (r > 0) return true;
      if (r < 0) return false;
      delay(2);
    }
  }

  // Start TCP connect + TLS setup without driving the handshake.  The caller
  // then polls stepHandshake() from the main loop so FTP control commands
  // (notably RETR) keep flowing while the data TLS handshake is in progress.
  bool beginConnect(const char *host, uint16_t port, mbedtls_ssl_session *session) {
    stop();
    _tcp.setConnectionTimeout(4000);
    if (!_tcp.connect(host, port)) {
      Serial.printf("FTPS: TCP connect to %s:%u failed\n", host, (unsigned)port);
      return false;
    }

    mbedtls_ssl_init(&_ssl);
    mbedtls_ssl_config_init(&_conf);
    mbedtls_entropy_init(&_entropy);
    mbedtls_ctr_drbg_init(&_drbg);
    _tlsInit = true;

    static const char pers[] = "bambutagger_ftps";
    int ret = mbedtls_ctr_drbg_seed(&_drbg, mbedtls_entropy_func, &_entropy,
                                    (const unsigned char *)pers, sizeof(pers) - 1);
    if (ret != 0) { fail("drbg_seed", ret); return false; }

    ret = mbedtls_ssl_config_defaults(&_conf, MBEDTLS_SSL_IS_CLIENT,
                                      MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT);
    if (ret != 0) { fail("config_defaults", ret); return false; }

    mbedtls_ssl_conf_authmode(&_conf, MBEDTLS_SSL_VERIFY_NONE);
    mbedtls_ssl_conf_rng(&_conf, mbedtls_ctr_drbg_random, &_drbg);

    // Explicit groups (mbedTLS 3.x API; old conf_curves is removed/deprecated)
    static const uint16_t groups[] = {
      MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1,
      MBEDTLS_SSL_IANA_TLS_GROUP_SECP384R1,
      MBEDTLS_SSL_IANA_TLS_GROUP_SECP521R1,
      MBEDTLS_SSL_IANA_TLS_GROUP_X25519,
      0
    };
    mbedtls_ssl_conf_groups(&_conf, groups);

    static const int ciphers[] = {
      MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
      MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
      MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
      0
    };
    mbedtls_ssl_conf_ciphersuites(&_conf, ciphers);

    ret = mbedtls_ssl_setup(&_ssl, &_conf);
    if (ret != 0) { fail("ssl_setup", ret); return false; }

    if (host && host[0]) {
      int hr = mbedtls_ssl_set_hostname(&_ssl, host);
      if (hr != 0) Serial.printf("FTPS: ssl_set_hostname -> -0x%x\n", -hr);
    }
    mbedtls_ssl_set_bio(&_ssl, this, bioSend, bioRecv, nullptr);

    if (session) {
      ret = mbedtls_ssl_set_session(&_ssl, session);
      if (ret != 0) {
        Serial.printf("FTPS: session resume rejected by mbedTLS (-0x%x), using full handshake\n", -ret);
        logAdd('W', "FTPS: session resume rejected by mbedTLS (-0x%x)", -ret);
      }
    }

    _hsStart = millis();
    return true;
  }

  // 1 = handshake done, 0 = still waiting for peer data, -1 = failed/timeout.
  int stepHandshake(uint32_t timeoutMs) {
    if (!_tlsInit) return -1;
    if (_connected) return 1;
    int ret = mbedtls_ssl_handshake(&_ssl);
    if (ret == 0) {
      _connected = true;
      return 1;
    }
    if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE) {
      if ((uint32_t)(millis() - _hsStart) > timeoutMs) {
        Serial.printf("FTPS: TLS handshake timeout (%u ms)\n", (unsigned)timeoutMs);
        logAdd('W', "FTPS: upstream TLS handshake timeout");
        cleanup();
        return -1;
      }
      return 0;
    }
    fail("handshake", ret);
    return -1;
  }

  bool saveSession(mbedtls_ssl_session *out) {
    if (!_tlsInit || !_connected || !out) return false;
    return mbedtls_ssl_get_session(&_ssl, out) == 0;
  }

  bool connected() const { return _connected; }

  int available() {
    if (!_tlsInit) return 0;
    int pending = (int)mbedtls_ssl_get_bytes_avail(&_ssl);
    if (pending > 0) return pending;
    if (_connected && _tcp.available() > 0) return 1;
    return 0;
  }

  int read(uint8_t *buf, size_t len) {
    if (!_tlsInit || len == 0) return 0;
    int r = mbedtls_ssl_read(&_ssl, buf, len);
    if (r > 0) return r;
    if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) return 0;
    if (r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || r == MBEDTLS_ERR_NET_RECV_FAILED || r == 0) {
      _connected = false;
      return 0;
    }
    char err[64];
    mbedtls_strerror(r, err, sizeof(err));
    Serial.printf("FTPS: upstream read error -0x%x (%s) state=%d\n", -r, err, _ssl.state);
    logAdd('W', "FTPS: upstream read error -0x%x (%s)", -r, err);
    _connected = false;
    return 0;
  }

  size_t writeAll(const uint8_t *buf, size_t len, uint32_t timeoutMs) {
    if (!_tlsInit || !_connected) return 0;
    size_t off = 0;
    uint32_t start = millis();
    while (off < len) {
      int r = mbedtls_ssl_write(&_ssl, buf + off, len - off);
      if (r > 0) {
        off += (size_t)r;
        start = millis();
      } else if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {
        if (millis() - start > timeoutMs) {
          Serial.printf("FTPS: upstream write timeout\n");
          logAdd('W', "FTPS: upstream write timeout");
          _connected = false;
          break;
        }
        delay(1);
      } else {
        char err[64];
        mbedtls_strerror(r, err, sizeof(err));
        Serial.printf("FTPS: upstream write error -0x%x (%s)\n", -r, err);
        logAdd('W', "FTPS: upstream write error -0x%x (%s)", -r, err);
        _connected = false;
        break;
      }
    }
    return off;
  }

  void stop() {
    if (_tlsInit) {
      if (_connected && _tcp.connected()) mbedtls_ssl_close_notify(&_ssl);
      cleanup();
    }
    _tcp.stop();
    _connected = false;
  }

private:
  WiFiClient _tcp;
  mbedtls_ssl_context _ssl;
  mbedtls_ssl_config _conf;
  mbedtls_entropy_context _entropy;
  mbedtls_ctr_drbg_context _drbg;
  bool _tlsInit = false;
  bool _connected = false;
  unsigned long _hsStart = 0;

  void fail(const char *where, int r) {
    char err[64];
    mbedtls_strerror(r, err, sizeof(err));
    Serial.printf("FTPS: %s failed -0x%x (%s)\n", where, -r, err);
    logAdd('W', "FTPS: upstream %s failed -0x%x (%s)", where, -r, err);
    cleanup();
  }

  void cleanup() {
    if (_tlsInit) {
      mbedtls_ssl_free(&_ssl);
      mbedtls_ssl_config_free(&_conf);
      mbedtls_entropy_free(&_entropy);
      mbedtls_ctr_drbg_free(&_drbg);
      _tlsInit = false;
    }
    _connected = false;
  }

  static int bioSend(void *ctx, const unsigned char *buf, size_t len) {
    FtpsTlsClient *c = static_cast<FtpsTlsClient *>(ctx);
    if (!c->_tcp.connected()) return MBEDTLS_ERR_NET_SEND_FAILED;
    size_t r = c->_tcp.write(buf, len);
    return (r > 0) ? (int)r : MBEDTLS_ERR_NET_SEND_FAILED;
  }

  static int bioRecv(void *ctx, unsigned char *buf, size_t len) {
    FtpsTlsClient *c = static_cast<FtpsTlsClient *>(ctx);
    if (!c->_tcp.connected()) return MBEDTLS_ERR_NET_RECV_FAILED;
    if (c->_tcp.available() == 0) return MBEDTLS_ERR_SSL_WANT_READ;
    int r = c->_tcp.read(buf, len);
    if (r > 0) return r;
    if (!c->_tcp.connected()) return MBEDTLS_ERR_NET_RECV_FAILED;
    return MBEDTLS_ERR_SSL_WANT_READ;
  }
};

struct FtpsProxy::ControlSession {
  TlsWiFiClient *cli = nullptr;
  FtpsTlsClient *up = nullptr;
  IPAddress cliIp;
  uint16_t cliPort = 0;
  IPAddress localIp;
  unsigned long startedMs = 0;
  unsigned long lastActivity = 0;
  mbedtls_ssl_session upSession;
  bool hasSession = false;
  char lineBuf[768];
  size_t lineLen = 0;
  bool waitingData = false;
  unsigned long dataWaitDeadline = 0;
  char dataHost[48] = {};
  uint16_t dataPort = 0;
  char printerIp[48] = {};

  ControlSession() { memset(&upSession, 0, sizeof(upSession)); }
};

struct FtpsProxy::DataSession {
  TlsWiFiClient *cli = nullptr;
  FtpsTlsClient *up = nullptr;
  IPAddress cliIp;
  uint16_t cliPort = 0;
  unsigned long startedMs = 0;
  unsigned long lastActivity = 0;
  char targetHost[48] = {};
  uint16_t targetPort = 0;
  uint32_t upBytes = 0;
  uint32_t downBytes = 0;
};

FtpsProxy::FtpsProxy()
  : _server(FTPS_LOCAL_PORT) {}

void FtpsProxy::begin(const uint8_t *certDer, size_t certLen,
                      const uint8_t *keyDer, size_t keyLen,
                      const char *printerHost) {
  _certDer = certDer;
  _certLen = certLen;
  _keyDer = keyDer;
  _keyLen = keyLen;
  if (printerHost) strlcpy(_printerHost, printerHost, sizeof(_printerHost));
  _server.begin();
  _server.setNoDelay(true);
  Serial.printf("FTPS: TLS-aware proxy ready on port %d (printer '%s')\n",
                FTPS_LOCAL_PORT, _printerHost);
}

void FtpsProxy::setPauseCallbacks(void (*pauseFn)(), void (*resumeFn)()) {
  _pauseFn = pauseFn;
  _resumeFn = resumeFn;
}

void FtpsProxy::pausePlain() {
  if (_plainPaused) return;
  _plainPaused = true;
  if (_pauseFn) _pauseFn();
}

void FtpsProxy::resumePlain() {
  if (!_plainPaused) return;
  _plainPaused = false;
  if (_resumeFn) _resumeFn();
}

int FtpsProxy::activeClients() const {
  int n = 0;
  if (_ctrl) n++;
  if (_data) n++;
  return n;
}

int FtpsProxy::getClients(GatewayClientSnapshot *out, int max) const {
  if (!out || max <= 0) return 0;
  int n = 0;
  if (_ctrl && n < max) {
    GatewayClientSnapshot &g = out[n++];
    snprintf(g.ip, sizeof(g.ip), "%s", _ctrl->cliIp.toString().c_str());
    g.port = _ctrl->cliPort;
    g.tls = true;
    snprintf(g.name, sizeof(g.name), "Control");
    g.connectedAt = _ctrl->startedMs;
    g.lastActivity = _ctrl->lastActivity;
    g.subs = 0;
  }
  if (_data && n < max) {
    GatewayClientSnapshot &g = out[n++];
    snprintf(g.ip, sizeof(g.ip), "%s", _data->cliIp.toString().c_str());
    g.port = _data->cliPort;
    g.tls = true;
    snprintf(g.name, sizeof(g.name), "Data");
    g.connectedAt = _data->startedMs;
    g.lastActivity = _data->lastActivity;
    g.subs = 0;
  }
  return n;
}

bool FtpsProxy::connectUpstreamHost(char *out, size_t outLen) {
  if (_printerHost[0] == '\0') return false;
  strlcpy(out, _printerHost, outLen);
  size_t hl = strlen(out);
  if (hl > 6 && strcmp(out + hl - 6, ".local") == 0 && WiFi.isConnected()) {
    char name[56];
    size_t nl = hl - 6;
    if (nl >= sizeof(name)) nl = sizeof(name) - 1;
    memcpy(name, out, nl);
    name[nl] = '\0';
    IPAddress ip = MDNS.queryHost(name, 3000);
    if (ip != IPAddress(0, 0, 0, 0)) {
      snprintf(out, outLen, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
      Serial.printf("FTPS: resolved %s.local -> %s\n", name, out);
    }
  }
  return out[0] != '\0';
}

void FtpsProxy::handleAccept() {
  WiFiClient raw = _server.accept();
  if (!raw) return;
  if (!raw.connected()) { raw.stop(); return; }

  IPAddress remote = raw.remoteIP();
  uint16_t remotePort = raw.remotePort();
  IPAddress local = raw.localIP();
  bool isData = false;
  if (_ctrl && _ctrl->waitingData && !_data && remote == _ctrl->cliIp) {
    isData = true;
  } else if (_ctrl || _data) {
    Serial.printf("FTPS: busy, closing connection from %s\n", remote.toString().c_str());
    raw.stop();
    return;
  }

  // Give clients a brief moment to send their TLS ClientHello. If it arrives
  // later (Knomi/ESP32 or slow WiFi can take >100 ms after TCP connect), do
  // NOT drop the socket: mbedTLS returns WANT_READ and the main loop keeps
  // polling until the ClientHello arrives (same handling as MQTT TLS clients).
  int peeked = -1;
  for (int w = 0; w < 20; w++) {
    if (!raw.connected()) break;
    if (raw.available() > 0) { peeked = raw.read(); break; }
    delay(5);
  }
  if (!raw.connected()) { raw.stop(); return; }

  WiFiClient *tcp = new WiFiClient(raw);
  TlsWiFiClient *tls = new TlsWiFiClient();
  tls->setLabel(isData ? "FD" : "FC");
  if (!tls->beginDer(tcp, _certDer, _certLen, _keyDer, _keyLen)) {
    Serial.println("FTPS: TLS begin failed");
    logAdd('E', "FTPS: TLS begin failed");
    // beginDer keeps the tcp pointer in tls; its destructor stops/deletes it.
    delete tls;
    return;
  }
  // Feed a peeked first byte back through the TLS client.
  if (peeked >= 0) tls->feedData((uint8_t)peeked);

  if (isData) {
    _data = new DataSession();
    _data->cli = tls;
    _data->cliIp = remote;
    _data->cliPort = remotePort;
    _data->startedMs = millis();
    _data->lastActivity = _data->startedMs;
    Serial.printf("FTPS: data connection from %s\n", remote.toString().c_str());
  } else {
    _ctrl = new ControlSession();
    _ctrl->cli = tls;
    _ctrl->cliIp = remote;
    _ctrl->cliPort = remotePort;
    _ctrl->localIp = (local != IPAddress(0, 0, 0, 0)) ? local : WiFi.localIP();
    _ctrl->startedMs = millis();
    _ctrl->lastActivity = _ctrl->startedMs;
    Serial.printf("FTPS: control connection from %s\n", remote.toString().c_str());
  }
}

void FtpsProxy::startUpstreamControl() {
  if (!_ctrl) return;
  char host[64];
  if (!connectUpstreamHost(host, sizeof(host))) {
    Serial.println("FTPS: no printer host configured");
    finishControl();
    return;
  }
  strlcpy(_ctrl->printerIp, host, sizeof(_ctrl->printerIp));

  FtpsTlsClient *up = new FtpsTlsClient();
  if (!up->connect(host, FTPS_PRINTER_PORT, nullptr, 4000)) {
    Serial.printf("FTPS: upstream control connect to %s:%u failed\n", host, (unsigned)FTPS_PRINTER_PORT);
    logAdd('E', "FTPS: upstream control %s:%u failed", host, (unsigned)FTPS_PRINTER_PORT);
    delete up;
    finishControl();
    return;
  }
  _ctrl->up = up;
  mbedtls_ssl_session_free(&_ctrl->upSession);
  memset(&_ctrl->upSession, 0, sizeof(_ctrl->upSession));
  _ctrl->hasSession = up->saveSession(&_ctrl->upSession);
  Serial.printf("FTPS: upstream control connected to %s (TLS session %s)\n",
                host, _ctrl->hasSession ? "saved" : "not saved");
  logAdd('I', "FTPS: upstream control %s (session %s)", host,
         _ctrl->hasSession ? "saved" : "not saved");
}

void FtpsProxy::startDataUpstream() {
  if (!_ctrl || !_data) { finishData(); return; }
  if (_ctrl->dataPort == 0 || _ctrl->dataHost[0] == '\0') {
    Serial.println("FTPS: no PASV target available");
    finishData();
    return;
  }
  snprintf(_data->targetHost, sizeof(_data->targetHost), "%s", _ctrl->dataHost);
  _data->targetPort = _ctrl->dataPort;
  FtpsTlsClient *up = new FtpsTlsClient();
  Serial.printf("FTPS: connecting upstream data to %s:%u\n",
                _data->targetHost, (unsigned)_data->targetPort);
  if (!up->beginConnect(_data->targetHost, _data->targetPort,
                        _ctrl->hasSession ? &_ctrl->upSession : nullptr)) {
    Serial.println("FTPS: upstream data connect failed");
    logAdd('W', "FTPS: data TCP %s:%u failed", _data->targetHost, (unsigned)_data->targetPort);
    delete up;
    finishData();
    return;
  }
  // Handshake is driven non-blocking from loop() so the control channel can
  // keep relaying RETR while the printer is still starting its data TLS side.
  _data->up = up;
  logAdd('I', "FTPS: data connect %s:%u", _data->targetHost, (unsigned)_data->targetPort);
}

void FtpsProxy::finishData() {
  if (_data) {
    uint32_t up = _data->upBytes;
    uint32_t down = _data->downBytes;
    bool hadTarget = _data->targetPort != 0;
    if (_data->cli) {
      _data->cli->stop();
      delete _data->cli;
      _data->cli = nullptr;
    }
    if (_data->up) {
      delete _data->up;
      _data->up = nullptr;
    }
    delete _data;
    _data = nullptr;
    Serial.println("FTPS: data connection closed");
    if (hadTarget) {
      logAdd('I', "FTPS: data closed (up=%u down=%u)", (unsigned)up, (unsigned)down);
    }
  }
  if (_ctrl) {
    _ctrl->waitingData = false;
    _ctrl->dataWaitDeadline = 0;
  }
  resumePlain();
}

void FtpsProxy::finishControl() {
  if (_data) finishData();
  if (_ctrl) {
    if (_ctrl->cli) {
      _ctrl->cli->stop();
      delete _ctrl->cli;
      _ctrl->cli = nullptr;
    }
    if (_ctrl->up) {
      delete _ctrl->up;
      _ctrl->up = nullptr;
    }
    if (_ctrl->hasSession) {
      mbedtls_ssl_session_free(&_ctrl->upSession);
      memset(&_ctrl->upSession, 0, sizeof(_ctrl->upSession));
      _ctrl->hasSession = false;
    }
    delete _ctrl;
    _ctrl = nullptr;
    Serial.println("FTPS: control connection closed");
  }
  resumePlain();
}

bool FtpsProxy::processServerLine(const char *line, size_t len) {
  if (!_ctrl || !_ctrl->cli || len == 0) return false;

  if (len >= 4 && strncmp(line, "227", 3) == 0) {
    const char *p = strchr(line, '(');
    int h1, h2, h3, h4, p1, p2;
    if (p && sscanf(p + 1, "%d,%d,%d,%d,%d,%d", &h1, &h2, &h3, &h4, &p1, &p2) == 6 &&
        p1 >= 0 && p1 <= 255 && p2 >= 0 && p2 <= 255) {
      // A new PASV reply supersedes any previous data attempt that has not
      // finished tearing down yet (e.g. client aborted after a late 550).
      if (_data) finishData();
      if (_ctrl) { _ctrl->waitingData = false; _ctrl->dataWaitDeadline = 0; }
      // Bambu printers return 0,0,0,0 in PASV (RFC-invalid but common).
      // Connect the upstream data channel to the already-reachable printer
      // control host instead of 0.0.0.0, like standard FTP clients do.
      if (h1 == 0) {
        snprintf(_ctrl->dataHost, sizeof(_ctrl->dataHost), "%s", _ctrl->printerIp);
      } else {
        snprintf(_ctrl->dataHost, sizeof(_ctrl->dataHost), "%d.%d.%d.%d", h1, h2, h3, h4);
      }
      _ctrl->dataPort = (uint16_t)((p1 << 8) | p2);
      IPAddress ip = _ctrl->localIp;
      char out[160];
      int n = snprintf(out, sizeof(out),
                       "227 Entering Passive Mode (%u,%u,%u,%u,%d,%d).\r\n",
                       (unsigned)ip[0], (unsigned)ip[1], (unsigned)ip[2], (unsigned)ip[3],
                       FTPS_LOCAL_PORT / 256, FTPS_LOCAL_PORT % 256);
      pausePlain();
      _ctrl->waitingData = true;
      _ctrl->dataWaitDeadline = millis() + 15000;
      Serial.printf("FTPS: PASV %d,%d,%d,%d -> upstream %s:%u -> %s:%d\n", h1, h2, h3, h4,
                    _ctrl->dataHost, (unsigned)_ctrl->dataPort, ip.toString().c_str(), FTPS_LOCAL_PORT);
      return _ctrl->cli->write((const uint8_t *)out, (size_t)n) == (size_t)n;
    }
  }

  if (len >= 4 && strncmp(line, "229", 3) == 0) {
    const char *p = strstr(line, "|||");
    if (p) {
      unsigned port = 0;
      if (sscanf(p + 3, "%u", &port) == 1 && port > 0 && port <= 65535) {
        if (_data) finishData();
        if (_ctrl) { _ctrl->waitingData = false; _ctrl->dataWaitDeadline = 0; }
        snprintf(_ctrl->dataHost, sizeof(_ctrl->dataHost), "%s", _ctrl->printerIp);
        _ctrl->dataPort = (uint16_t)port;
        char out[128];
        int n = snprintf(out, sizeof(out),
                         "229 Entering Extended Passive Mode (|||%d|)\r\n", FTPS_LOCAL_PORT);
        pausePlain();
        _ctrl->waitingData = true;
        _ctrl->dataWaitDeadline = millis() + 15000;
        Serial.printf("FTPS: EPSV %s:%u -> %s:%d\n", _ctrl->dataHost,
                      (unsigned)_ctrl->dataPort, _ctrl->localIp.toString().c_str(), FTPS_LOCAL_PORT);
        return _ctrl->cli->write((const uint8_t *)out, (size_t)n) == (size_t)n;
      }
    }
  }

  // A 4xx/5xx reply rejects the current command (typically RETR/CWD after a
  // PASV). Tear down a pending data channel immediately so the next PASV's
  // data connection is not rejected as "busy" while this one is still open.
  if (_ctrl && (line[0] == '4' || line[0] == '5')) {
    if (_data) finishData();
    if (_ctrl && _ctrl->waitingData) {
      _ctrl->waitingData = false;
      _ctrl->dataWaitDeadline = 0;
      resumePlain();
    }
  }
  if (!_ctrl || !_ctrl->cli) return false;
  return _ctrl->cli->write((const uint8_t *)line, len) == len;
}

void FtpsProxy::relayControl() {
  if (!_ctrl || !_ctrl->cli || !_ctrl->up) return;
  if (!_ctrl->cli->handshakeDone() || !_ctrl->up->connected()) return;

  uint8_t buf[512];

  // Client commands -> printer
  while (_ctrl && _ctrl->cli && _ctrl->cli->available() > 0) {
    int r = _ctrl->cli->read(buf, sizeof(buf));
    if (r > 0) {
      size_t w = _ctrl->up->writeAll(buf, (size_t)r, 1500);
      if (w != (size_t)r) { finishControl(); return; }
    } else {
      break;
    }
  }
  if (!_ctrl) return;
  if (!_ctrl->cli->connected() && _ctrl->cli->available() == 0) {
    finishControl();
    return;
  }

  // Printer replies -> client, line buffered so 227/229 can be rewritten.
  while (_ctrl && _ctrl->up && _ctrl->up->available() > 0) {
    int r = _ctrl->up->read(buf, sizeof(buf));
    if (r > 0) {
      for (int i = 0; i < r; i++) {
        char ch = (char)buf[i];
        if (_ctrl->lineLen + 1 < sizeof(_ctrl->lineBuf)) {
          _ctrl->lineBuf[_ctrl->lineLen++] = ch;
        }
        if (ch == '\n' || _ctrl->lineLen + 1 >= sizeof(_ctrl->lineBuf)) {
          _ctrl->lineBuf[_ctrl->lineLen] = '\0';
          bool ok = processServerLine(_ctrl->lineBuf, _ctrl->lineLen);
          if (!_ctrl) return;
          _ctrl->lineLen = 0;
          if (!ok) { finishControl(); return; }
        }
      }
    } else {
      break;
    }
  }
  if (!_ctrl) return;

  if (!_ctrl->up->connected() && _ctrl->up->available() == 0) {
    if (_ctrl->lineLen > 0) {
      _ctrl->lineBuf[_ctrl->lineLen] = '\0';
      if (!processServerLine(_ctrl->lineBuf, _ctrl->lineLen)) { /* closing anyway */ }
      _ctrl->lineLen = 0;
    }
    finishControl();
    return;
  }

  if (_ctrl->waitingData && !_data && _ctrl->dataWaitDeadline &&
      (long)(millis() - _ctrl->dataWaitDeadline) >= 0) {
    Serial.println("FTPS: PASV data connection timed out");
    logAdd('W', "FTPS: PASV data connection timed out");
    _ctrl->waitingData = false;
    _ctrl->dataWaitDeadline = 0;
    resumePlain();
  }
}

static bool writeClientAll(TlsWiFiClient *cli, const uint8_t *buf, size_t len,
                           uint32_t timeoutMs) {
  size_t off = 0;
  uint32_t start = millis();
  while (off < len) {
    size_t w = cli->write(buf + off, len - off);
    if (w > 0) {
      off += w;
      start = millis();
    } else {
      if (!cli->isOk() || !cli->connected()) return false;
      if ((uint32_t)(millis() - start) > timeoutMs) return false;
      delay(1);
    }
  }
  return true;
}

void FtpsProxy::relayData() {
  if (!_data || !_data->cli || !_data->up) return;
  if (!_data->cli->handshakeDone() || !_data->up->connected()) return;

  uint8_t buf[4096];
  // Pump a couple of chunks per direction per loop so bulk transfers do not
  // starve the MQTT/camera services while keeping each loop iteration short.
  for (int n = 0; n < 2; n++) {
    if (!_data) return;
    if (_data->cli->available() <= 0) break;
    int r = _data->cli->read(buf, sizeof(buf));
    if (r <= 0) break;
    size_t w = _data->up->writeAll(buf, (size_t)r, 1500);
    if (w != (size_t)r) {
      logAdd('W', "FTPS: data client->printer write failed (%u/%u)", (unsigned)w, (unsigned)r);
      finishData();
      return;
    }
    _data->upBytes += (uint32_t)w;
  }
  if (!_data) return;
  if (!_data->cli->connected() && _data->cli->available() == 0) {
    finishData();
    return;
  }

  for (int n = 0; n < 2; n++) {
    if (!_data) return;
    if (_data->up->available() <= 0) break;
    int r = _data->up->read(buf, sizeof(buf));
    if (r <= 0) break;
    if (!writeClientAll(_data->cli, buf, (size_t)r, 1500)) {
      logAdd('W', "FTPS: data printer->client write failed (%u B)", (unsigned)r);
      finishData();
      return;
    }
    _data->downBytes += (uint32_t)r;
  }
  if (!_data) return;
  if (!_data->up->connected() && _data->up->available() == 0) {
    finishData();
    return;
  }
}

void FtpsProxy::loop() {
  handleAccept();

  if (_ctrl) {
    if (!_ctrl->cli || !_ctrl->cli->handshakeDone()) {
      if (_ctrl && _ctrl->cli) {
        int hs = _ctrl->cli->continueHandshake();
        if (hs < 0) {
          finishControl();
        } else if (hs > 0) {
          Serial.println("FTPS: client control TLS ready");
          startUpstreamControl();
        }
      }
    }
  }

  if (_ctrl && _ctrl->cli && _ctrl->cli->handshakeDone() && _ctrl->up) {
    relayControl();
  }

  if (_data) {
    if (!_data->cli) {
      finishData();
    } else if (!_data->cli->handshakeDone()) {
      int hs = _data->cli->continueHandshake();
      if (hs < 0) {
        finishData();
      } else if (hs > 0) {
        Serial.println("FTPS: client data TLS ready");
        startDataUpstream();
      }
      if (_data && millis() - _data->startedMs > 12000) {
        Serial.println("FTPS: data handshake timeout");
        finishData();
      }
    }
  }

  if (_data && _data->cli && _data->cli->handshakeDone() && _data->up && !_data->up->connected()) {
    int hs = _data->up->stepHandshake(8000);
    if (hs < 0) {
      Serial.println("FTPS: upstream data handshake failed");
      if (_data) {
        logAdd('W', "FTPS: data %s:%u handshake failed", _data->targetHost, (unsigned)_data->targetPort);
      }
      finishData();
    } else if (hs > 0) {
      Serial.println("FTPS: data channel established");
      if (_data) {
        logAdd('I', "FTPS: data %s:%u established", _data->targetHost, (unsigned)_data->targetPort);
      }
    }
  }

  if (_data && _data->cli && _data->cli->handshakeDone() && _data->up && _data->up->connected()) {
    relayData();
  }
}

#else  // !ESP32

FtpsProxy::FtpsProxy() : _server(FTPS_LOCAL_PORT) {}
void FtpsProxy::begin(const uint8_t *, size_t, const uint8_t *, size_t, const char *) {}
void FtpsProxy::setPauseCallbacks(void (*)(), void (*)()) {}
void FtpsProxy::loop() {}
int FtpsProxy::activeClients() const { return 0; }
int FtpsProxy::getClients(GatewayClientSnapshot *, int) const { return 0; }
void FtpsProxy::pausePlain() {}
void FtpsProxy::resumePlain() {}
bool FtpsProxy::connectUpstreamHost(char *, size_t) { return false; }
void FtpsProxy::startUpstreamControl() {}
void FtpsProxy::finishControl() {}
void FtpsProxy::startDataUpstream() {}
void FtpsProxy::finishData() {}
void FtpsProxy::relayControl() {}
void FtpsProxy::relayData() {}
bool FtpsProxy::processServerLine(const char *, size_t) { return false; }

#endif
