#include "camera_hub.h"
#include "config.h"
#include "tls_client.h"

#ifdef ESP32
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <mbedtls/ssl.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/error.h>
#include <mbedtls/platform.h>
#include <stdio.h>
#include <string.h>

#ifndef MBEDTLS_ERR_NET_SEND_FAILED
#define MBEDTLS_ERR_NET_SEND_FAILED (-0x004E)
#endif
#ifndef MBEDTLS_ERR_NET_RECV_FAILED
#define MBEDTLS_ERR_NET_RECV_FAILED (-0x004C)
#endif

namespace {

constexpr uint32_t CAM_LOGIN      = 0x0101013Fu;
constexpr uint32_t CAM_LOGIN_ACK  = 0x0001013Fu;
constexpr uint32_t CAM_CTRL       = 0x0102013Fu;
constexpr uint32_t CAM_CTRL_ACK   = 0x0002013Fu;

constexpr uint32_t HUB_IDLE_TIMEOUT_MS = 30000;  // drop idle/stale camera clients

constexpr uint16_t CAM_PORT       = 6000;
constexpr int      HUB_MAX_CLIENTS = 4;
constexpr size_t   HUB_JPG_MAX     = 200 * 1024;
constexpr size_t   HUB_FRAME_MAX   = 32 * 1024;
constexpr size_t   HUB_CHUNK       = 20480;
constexpr size_t   HUB_TX_MAX      = HUB_CHUNK + 1024;
constexpr uint32_t HUB_FETCH_MS    = 700;
constexpr uint32_t HUB_IO_TIMEOUT  = 8000;

// Shared cached frame (written by hub task, read by protocol clients)
SemaphoreHandle_t s_cacheMtx = nullptr;
uint8_t          *s_cacheJpg = nullptr;
volatile uint32_t s_cacheLen = 0;
volatile uint32_t s_cacheRev = 0;
uint8_t          *s_fetchJpg = nullptr;
uint8_t          *s_frame    = nullptr;
uint8_t          *s_txBuf    = nullptr;
volatile int      s_clientCount = 0;

char s_printerHost[64] = {};
char s_printerCode[40] = {};
uint32_t g_upFrameSeq = 1;
uint32_t g_upCmdSeq = 1;

uint32_t rd32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// ---------------------------------------------------------------------------
// Upstream TLS client (gateway -> printer :6000)
// ---------------------------------------------------------------------------
struct CamTlsClient {
  WiFiClient tcp;
  mbedtls_ssl_context ssl;
  mbedtls_ssl_config conf;
  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context drbg;
  bool tlsInit = false;
  bool connected = false;

  CamTlsClient() {}
  ~CamTlsClient() { stop(); }

  void stop() {
    if (tlsInit) {
      if (connected) mbedtls_ssl_close_notify(&ssl);
      mbedtls_ssl_free(&ssl);
      mbedtls_ssl_config_free(&conf);
      mbedtls_entropy_free(&entropy);
      mbedtls_ctr_drbg_free(&drbg);
      tlsInit = false;
    }
    connected = false;
    tcp.stop();
  }

  static int bioSend(void *ctx, const unsigned char *buf, size_t len) {
    CamTlsClient *c = (CamTlsClient *)ctx;
    size_t off = 0;
    uint32_t t = millis();
    while (off < len) {
      if (!c->tcp.connected()) return MBEDTLS_ERR_NET_SEND_FAILED;
      size_t w = c->tcp.write(buf + off, len - off);
      if (w > 0) {
        off += w;
        t = millis();
      } else if (millis() - t > 2000) {
        return MBEDTLS_ERR_NET_SEND_FAILED;
      } else {
        delay(1);
      }
    }
    return (int)off;
  }

  static int bioRecv(void *ctx, unsigned char *buf, size_t len) {
    CamTlsClient *c = (CamTlsClient *)ctx;
    if (c->tcp.available() <= 0) {
      if (!c->tcp.connected()) return MBEDTLS_ERR_NET_RECV_FAILED;
      return MBEDTLS_ERR_SSL_WANT_READ;
    }
    int r = c->tcp.read(buf, len);
    if (r > 0) return r;
    if (!c->tcp.connected()) return MBEDTLS_ERR_NET_RECV_FAILED;
    return MBEDTLS_ERR_SSL_WANT_READ;
  }

  bool connect(const char *host, uint16_t port, uint32_t timeoutMs) {
    stop();
    tcp.setConnectionTimeout(4000);
    if (!tcp.connect(host, port)) return false;
    tcp.setNoDelay(true);

    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&conf);
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    tlsInit = true;

    static const char pers[] = "bambutagger_cam";
    int ret = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
                                    (const unsigned char *)pers, sizeof(pers) - 1);
    if (ret != 0) { stop(); return false; }

    ret = mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT,
                                      MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT);
    if (ret != 0) { stop(); return false; }

    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);

    static const uint16_t groups[] = {
      MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1,
      MBEDTLS_SSL_IANA_TLS_GROUP_SECP384R1,
      MBEDTLS_SSL_IANA_TLS_GROUP_SECP521R1,
      MBEDTLS_SSL_IANA_TLS_GROUP_X25519,
      0
    };
    mbedtls_ssl_conf_groups(&conf, groups);

    static const int ciphers[] = {
      MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
      MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
      MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
      0
    };
    mbedtls_ssl_conf_ciphersuites(&conf, ciphers);

    ret = mbedtls_ssl_setup(&ssl, &conf);
    if (ret != 0) { stop(); return false; }
    mbedtls_ssl_set_hostname(&ssl, host);
    mbedtls_ssl_set_bio(&ssl, this, bioSend, bioRecv, nullptr);

    uint32_t start = millis();
    while ((ret = mbedtls_ssl_handshake(&ssl)) != 0) {
      if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE) {
        stop();
        return false;
      }
      if (millis() - start > timeoutMs) { stop(); return false; }
      delay(2);
    }
    connected = true;
    return true;
  }

  int available() {
    if (!connected) return 0;
    int pending = (int)mbedtls_ssl_get_bytes_avail(&ssl);
    if (pending > 0) return pending;
    if (tcp.available() > 0) return 1;
    return 0;
  }

  int read(uint8_t *buf, size_t len) {
    if (!connected || len == 0) return 0;
    if (len > 4096) len = 4096;
    int r = mbedtls_ssl_read(&ssl, buf, len);
    if (r > 0) return r;
    if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) return 0;
    if (r == 0 || r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY ||
        r == MBEDTLS_ERR_NET_RECV_FAILED) {
      connected = false;
      tcp.stop();
    }
    return 0;
  }

  bool writeAll(const uint8_t *buf, size_t len, uint32_t timeoutMs) {
    if (!connected) return false;
    size_t off = 0;
    uint32_t start = millis();
    while (off < len) {
      size_t chunk = len - off;
      if (chunk > 4096) chunk = 4096;
      int r = mbedtls_ssl_write(&ssl, buf + off, chunk);
      if (r > 0) {
        off += (size_t)r;
        start = millis();
      } else if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {
        if (millis() - start > timeoutMs) { connected = false; return false; }
        delay(1);
      } else {
        connected = false;
        return false;
      }
    }
    return true;
  }
};

bool readExact(CamTlsClient &c, uint8_t *buf, size_t n, uint32_t timeoutMs) {
  size_t got = 0;
  uint32_t t = millis();
  while (got < n) {
    if (millis() - t > timeoutMs) return false;
    if (c.available() > 0) {
      int r = c.read(buf + got, n - got);
      if (r > 0) { got += (size_t)r; t = millis(); }
    } else {
      if (!c.tcp.connected()) return false;
      delay(1);
    }
  }
  return true;
}

bool sendUpFrame(CamTlsClient &c, uint32_t &frameSeq, uint32_t magic,
                 const uint8_t *payload, size_t len) {
  uint32_t vals[4] = {(uint32_t)len, magic, frameSeq++, 0};
  if (!c.writeAll((const uint8_t *)vals, sizeof(vals), 2000)) return false;
  if (len && !c.writeAll(payload, len, 2000)) return false;
  return true;
}

bool readUpFrame(CamTlsClient &c, uint32_t &payloadLen, uint32_t &magic,
                 uint32_t &seq, uint32_t timeoutMs = HUB_IO_TIMEOUT) {
  uint8_t hdr[16];
  if (!readExact(c, hdr, 16, timeoutMs)) return false;
  payloadLen = rd32(hdr);
  magic      = rd32(hdr + 4);
  seq        = rd32(hdr + 8);
  if (payloadLen > HUB_FRAME_MAX) return false;
  if (payloadLen && !readExact(c, s_frame, payloadLen, timeoutMs)) return false;
  s_frame[payloadLen] = 0;
  return true;
}

int jsonInt(const char *json, const char *key, int fallback) {
  const char *p = strstr(json, key);
  if (!p) return fallback;
  p += strlen(key);
  while (*p == ' ' || *p == '\t') p++;
  return atoi(p);
}

bool upStreamOpen(CamTlsClient &s, const char *host, const char *code) {
  g_upFrameSeq = 1;
  g_upCmdSeq = 1;
  if (!s.connect(host, CAM_PORT, 9000)) return false;

  uint8_t login[16] = {};
  memcpy(login, "bblp", 4);
  for (int i = 0; i < 8 && code[i]; i++) login[8 + i] = (uint8_t)code[i];
  if (!sendUpFrame(s, g_upFrameSeq, CAM_LOGIN, login, sizeof(login))) return false;
  uint32_t plen = 0, magic = 0, seq = 0;
  if (!readUpFrame(s, plen, magic, seq) || magic != CAM_LOGIN_ACK) return false;

  char setup[224];
  uint32_t pid = ((uint32_t)millis() * 2654435761u) ^ (uint32_t)ESP.getEfuseMac();
  snprintf(setup, sizeof(setup),
           "{\"sequence\":0,\"mtype\":12291,\"req\":{\"t_av\":1,\"mtype\":12289,\"peer_t\":3,"
           "\"pid\":\"%08x\",\"ver\":\"02.03.00.00\"}}",
           (unsigned)pid);
  if (!sendUpFrame(s, g_upFrameSeq, CAM_CTRL, (const uint8_t *)setup, strlen(setup))) return false;
  if (!readUpFrame(s, plen, magic, seq) || magic != CAM_CTRL_ACK) return false;
  char js[256];
  size_t jl = plen < sizeof(js) - 1 ? plen : sizeof(js) - 1;
  memcpy(js, s_frame, jl);
  js[jl] = 0;
  if (jsonInt(js, "\"result\":", -1) != 0) return false;
  return true;
}

size_t upFetch(CamTlsClient &s, uint8_t *out, size_t maxBytes) {
  char cmd[192];
  snprintf(cmd, sizeof(cmd),
           "{\"mtype\":12289,\"cmdtype\":4,\"sequence\":%u,\"req\":{\"path\":\"mem:/26\",\"offset\":0}}",
           (unsigned)g_upCmdSeq++);
  if (!sendUpFrame(s, g_upFrameSeq, CAM_CTRL, (const uint8_t *)cmd, strlen(cmd))) return 0;

  size_t got = 0;
  for (int guard = 0; guard < 80; guard++) {
    uint32_t plen = 0, magic = 0, seq = 0;
    if (!readUpFrame(s, plen, magic, seq)) return 0;
    if (magic != CAM_CTRL_ACK) continue;

    const char *text = (const char *)s_frame;
    int depth = 0, jend = -1;
    bool inStr = false;
    for (uint32_t i = 0; i < plen; i++) {
      char ch = text[i];
      if (ch == '"' && (i == 0 || text[i - 1] != '\\')) inStr = !inStr;
      else if (!inStr) {
        if (ch == '{') depth++;
        else if (ch == '}') {
          if (--depth == 0) { jend = (int)i + 1; break; }
        }
      }
    }
    if (jend <= 0) return 0;
    char js[384];
    size_t jl = (size_t)jend < sizeof(js) - 1 ? (size_t)jend : sizeof(js) - 1;
    memcpy(js, s_frame, jl);
    js[jl] = 0;

    size_t binOff = (size_t)jend;
    if (binOff + 1 < plen && s_frame[binOff] == '\n' && s_frame[binOff + 1] == '\n') binOff += 2;
    else if (binOff + 3 < plen && s_frame[binOff] == '\r' && s_frame[binOff + 1] == '\n' &&
             s_frame[binOff + 2] == '\r' && s_frame[binOff + 3] == '\n') binOff += 4;
    size_t binLen = plen > binOff ? plen - binOff : 0;

    bool metaBlob = strstr(js, "mem_dl_param_size") != nullptr;
    if (binLen && !metaBlob) {
      if (got + binLen > maxBytes) return 0;
      memcpy(out + got, s_frame + binOff, binLen);
      got += binLen;
    }
    int result = jsonInt(js, "\"result\":", -1);
    if (result == 1) continue;
    if (result == 0) {
      int total = jsonInt(js, "\"total\":", -1);
      if (total > 0 && (size_t)total != got) return 0;
      return got;
    }
    return 0;
  }
  return 0;
}

}  // namespace

// ---------------------------------------------------------------------------
// Local protocol clients
// ---------------------------------------------------------------------------
struct HubClient {
  TlsWiFiClient *tls = nullptr;
  bool active = false;
  bool handshakeDone = false;
  IPAddress remoteIp;
  uint16_t remotePort = 0;
  unsigned long startedMs = 0;
  unsigned long lastActivityMs = 0;
  bool setupDone = false;
  uint8_t  hdr[16] = {};
  size_t   hdrGot = 0;
  bool     haveHeader = false;
  uint32_t payloadLen = 0;
  size_t   payloadGot = 0;
  uint8_t *payload = nullptr;
  uint8_t *jpg = nullptr;
  bool     waitingFetch = false;
  uint32_t waitSeq = 0;
  unsigned long waitStart = 0;
};

struct CameraHub::Impl {
  WiFiServer server;
  const uint8_t *certDer = nullptr;
  size_t certLen = 0;
  const uint8_t *keyDer = nullptr;
  size_t keyLen = 0;
  HubClient clients[HUB_MAX_CLIENTS];
  bool started = false;
  TaskHandle_t task = nullptr;

  Impl() : server(CAM_PORT) {}

  static void hubTaskEntry(void *arg) {
    Impl *self = (Impl *)arg;
    CamTlsClient *up = new CamTlsClient();
    bool open = false;
    uint32_t backoffUntil = 0;
    for (;;) {
      if (s_clientCount <= 0) {
        if (open) { up->stop(); open = false; }
        vTaskDelay(pdMS_TO_TICKS(100));
        continue;
      }
      if (!open) {
        if ((int32_t)(millis() - backoffUntil) < 0) {
          vTaskDelay(pdMS_TO_TICKS(100));
          continue;
        }
        if (!upStreamOpen(*up, s_printerHost, s_printerCode)) {
          up->stop();
          open = false;
          backoffUntil = millis() + 3000;
          vTaskDelay(pdMS_TO_TICKS(150));
          continue;
        }
        open = true;
      }
      size_t n = upFetch(*up, s_fetchJpg, HUB_JPG_MAX);
      if (n == 0) {
        up->stop();
        open = false;
        backoffUntil = millis() + 2000;
        vTaskDelay(pdMS_TO_TICKS(150));
        continue;
      }
      if (s_cacheMtx) {
        xSemaphoreTake(s_cacheMtx, portMAX_DELAY);
        memcpy(s_cacheJpg, s_fetchJpg, n);
        s_cacheLen = (uint32_t)n;
        s_cacheRev++;
        xSemaphoreGive(s_cacheMtx);
      }
      vTaskDelay(pdMS_TO_TICKS(HUB_FETCH_MS));
    }
  }
};

static CameraHub::Impl *g_impl = nullptr;

namespace {

bool tlsWriteAll(TlsWiFiClient *tls, const uint8_t *buf, size_t len) {
  size_t off = 0;
  uint32_t t = millis();
  while (off < len) {
    size_t chunk = len - off;
    if (chunk > 4096) chunk = 4096;
    size_t w = tls->write(buf + off, chunk);
    if (w > 0) {
      off += w;
      t = millis();
    } else if (!tls->isOk() || !tls->connected()) {
      return false;
    } else if (millis() - t > 2000) {
      return false;
    } else {
      delay(1);
    }
  }
  return true;
}

bool sendCliFrame(TlsWiFiClient *tls, uint32_t magic, uint32_t seq,
                  const uint8_t *payload, size_t len) {
  uint32_t vals[4] = {(uint32_t)len, magic, seq, 0};
  if (!tlsWriteAll(tls, (const uint8_t *)vals, sizeof(vals))) return false;
  if (len && !tlsWriteAll(tls, payload, len)) return false;
  return true;
}

void closeHubClient(CameraHub::Impl *im, int idx) {
  HubClient &c = im->clients[idx];
  if (!c.active) return;
  c.active = false;
  c.handshakeDone = false;
  c.remoteIp = IPAddress(0, 0, 0, 0);
  c.remotePort = 0;
  c.lastActivityMs = 0;
  c.haveHeader = false;
  c.hdrGot = 0;
  c.payloadGot = 0;
  c.payloadLen = 0;
  c.waitingFetch = false;
  if (c.tls) {
    c.tls->stop();
    delete c.tls;
    c.tls = nullptr;
  }
  if (s_clientCount > 0) s_clientCount--;
}

bool serveImage(CameraHub::Impl *im, HubClient &c, uint32_t seq) {
  uint32_t total = 0;
  if (s_cacheMtx) {
    xSemaphoreTake(s_cacheMtx, portMAX_DELAY);
    total = s_cacheLen;
    if (total > HUB_JPG_MAX) total = 0;
    if (total > 0) memcpy(c.jpg, s_cacheJpg, total);
    xSemaphoreGive(s_cacheMtx);
  }
  if (total == 0) {
    char err[128];
    int n = snprintf(err, sizeof(err),
                     "{\"cmdtype\":4,\"mtype\":12289,\"result\":-1,\"sequence\":%u}",
                     (unsigned)seq);
    return sendCliFrame(c.tls, CAM_CTRL_ACK, seq, (const uint8_t *)err, (size_t)n);
  }

  // Meta frame (marks the 12-byte mem_dl_param_size blob as non-JPEG)
  {
    int n = snprintf((char *)s_txBuf, HUB_TX_MAX,
                     "{\"cmdtype\":4,\"frag_id\":0,\"mtype\":12289,\"reply\":{\"mem_dl_param_size\":12,"
                     "\"offset\":0,\"size\":0,\"total\":%u},\"result\":1,\"sequence\":%u}",
                     (unsigned)total, (unsigned)seq);
    if (n <= 0 || (size_t)n + 14 >= HUB_TX_MAX) return false;
    s_txBuf[n++] = '\n';
    s_txBuf[n++] = '\n';
    memset(s_txBuf + n, 0, 12);
    n += 12;
    if (!sendCliFrame(c.tls, CAM_CTRL_ACK, seq, s_txBuf, (size_t)n)) return false;
  }

  uint32_t off = 0;
  int frag = 1;
  while (off < total) {
    uint32_t chunk = total - off;
    if (chunk > HUB_CHUNK) chunk = HUB_CHUNK;
    bool last = (off + chunk >= total);
    int n = snprintf((char *)s_txBuf, HUB_TX_MAX,
                     "{\"cmdtype\":4,\"frag_id\":%d,\"mtype\":12289,\"reply\":{\"offset\":%u,"
                     "\"size\":%u,\"total\":%u},\"result\":%d,\"sequence\":%u}",
                     frag, (unsigned)off, (unsigned)chunk, (unsigned)total,
                     last ? 0 : 1, (unsigned)seq);
    if (n <= 0 || (size_t)n + 2 + chunk > HUB_TX_MAX) return false;
    s_txBuf[n++] = '\n';
    s_txBuf[n++] = '\n';
    memcpy(s_txBuf + n, c.jpg + off, chunk);
    n += (int)chunk;
    if (!sendCliFrame(c.tls, CAM_CTRL_ACK, seq, s_txBuf, (size_t)n)) return false;
    off += chunk;
    frag++;
  }
  return true;
}

void resetRequest(HubClient &c) {
  c.hdrGot = 0;
  c.haveHeader = false;
  c.payloadGot = 0;
  c.payloadLen = 0;
}

void handleClientFrame(CameraHub::Impl *im, int idx) {
  HubClient &c = im->clients[idx];
  uint32_t plen = rd32(c.hdr);
  uint32_t magic = rd32(c.hdr + 4);
  uint32_t seq = rd32(c.hdr + 8);

  if (magic == CAM_LOGIN) {
    c.setupDone = false;
    uint8_t zeros[4] = {};
    if (!sendCliFrame(c.tls, CAM_LOGIN_ACK, 0, zeros, sizeof(zeros))) closeHubClient(im, idx);
    return;
  }
  if (magic != CAM_CTRL) {
    closeHubClient(im, idx);
    return;
  }

  c.payload[plen] = 0;
  const char *js = (const char *)c.payload;
  if (strstr(js, "12291") != nullptr) {
    const char setupReply[] = "{\"mtype\":12291,\"sequence\":0,\"result\":0,\"reply\":{}}";
    if (!sendCliFrame(c.tls, CAM_CTRL_ACK, 0, (const uint8_t *)setupReply,
                      strlen(setupReply))) {
      closeHubClient(im, idx);
      return;
    }
    c.setupDone = true;
  } else if (strstr(js, "mem:/26") != nullptr || strstr(js, "cmdtype") != nullptr) {
    c.waitingFetch = true;
    c.waitSeq = seq;
    c.waitStart = millis();
  } else {
    char err[128];
    int n = snprintf(err, sizeof(err),
                     "{\"cmdtype\":4,\"mtype\":12289,\"result\":-1,\"sequence\":%u}",
                     (unsigned)seq);
    if (!sendCliFrame(c.tls, CAM_CTRL_ACK, seq, (const uint8_t *)err, (size_t)n)) {
      closeHubClient(im, idx);
    }
  }
}

}  // namespace

CameraHub::CameraHub() : _impl(new Impl()) {}

CameraHub::~CameraHub() {
  if (_impl) {
    delete _impl;
    _impl = nullptr;
  }
}

void CameraHub::begin(const uint8_t *certDer, size_t certLen,
                      const uint8_t *keyDer, size_t keyLen,
                      const char *printerHost, const char *printerCode) {
  Impl *im = _impl;
  if (!im || im->started) return;
  im->certDer = certDer;
  im->certLen = certLen;
  im->keyDer = keyDer;
  im->keyLen = keyLen;
  strlcpy(s_printerHost, printerHost ? printerHost : "", sizeof(s_printerHost));
  strlcpy(s_printerCode, printerCode ? printerCode : "", sizeof(s_printerCode));

  s_cacheMtx = xSemaphoreCreateMutex();
  s_cacheJpg = (uint8_t *)heap_caps_malloc(HUB_JPG_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  s_fetchJpg = (uint8_t *)heap_caps_malloc(HUB_JPG_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  s_frame    = (uint8_t *)heap_caps_malloc(HUB_FRAME_MAX + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  s_txBuf    = (uint8_t *)heap_caps_malloc(HUB_TX_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  for (int i = 0; i < HUB_MAX_CLIENTS; i++) {
    im->clients[i].payload = (uint8_t *)heap_caps_malloc(HUB_FRAME_MAX + 1,
                                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    im->clients[i].jpg     = (uint8_t *)heap_caps_malloc(HUB_JPG_MAX,
                                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
  bool ok = s_cacheMtx && s_cacheJpg && s_fetchJpg && s_frame && s_txBuf;
  for (int i = 0; i < HUB_MAX_CLIENTS; i++) {
    if (!im->clients[i].payload || !im->clients[i].jpg) ok = false;
  }
  if (!ok) {
    Serial.println("CAMHUB: PSRAM allocation failed");
    return;
  }
  im->server.begin();
  im->server.setNoDelay(true);
  g_impl = im;
  im->started = true;
  xTaskCreatePinnedToCore(Impl::hubTaskEntry, "camhub", 16384, im, 1, &im->task, 0);
  Serial.printf("CAMHUB: protocol-aware camera hub on port %u (printer %s)\n",
                (unsigned)CAM_PORT, s_printerHost);
}

int CameraHub::activeClients() const {
  if (!_impl) return 0;
  int n = 0;
  for (int i = 0; i < HUB_MAX_CLIENTS; i++) {
    if (_impl->clients[i].active) n++;
  }
  return n;
}

int CameraHub::getClients(GatewayClientSnapshot *out, int max) const {
  if (!_impl || !out || max <= 0) return 0;
  int n = 0;
  for (int i = 0; i < HUB_MAX_CLIENTS && n < max; i++) {
    HubClient &c = _impl->clients[i];
    if (!c.active) continue;
    GatewayClientSnapshot &g = out[n++];
    snprintf(g.ip, sizeof(g.ip), "%s", c.remoteIp.toString().c_str());
    g.port = c.remotePort;
    g.tls = true;
    g.name[0] = '\0';
    g.connectedAt = c.startedMs;
    g.lastActivity = c.lastActivityMs;
    g.subs = 0;
  }
  return n;
}

void CameraHub::loop() {
  Impl *im = _impl;
  if (!im || !im->started) return;

  // Accept new local TLS clients
  for (int guard = 0; guard < 4; guard++) {
    WiFiClient raw = im->server.accept();
    if (!raw.connected()) break;
    int slot = -1;
    for (int i = 0; i < HUB_MAX_CLIENTS; i++) {
      if (!im->clients[i].active) { slot = i; break; }
    }
    if (slot < 0) {
      raw.stop();
      continue;
    }
    raw.setNoDelay(true);
    IPAddress remoteIp = raw.remoteIP();
    uint16_t remotePort = raw.remotePort();
    WiFiClient *rawTcp = new WiFiClient(raw);
    TlsWiFiClient *tls = new TlsWiFiClient();
    if (!tls->beginDer(rawTcp, im->certDer, im->certLen, im->keyDer, im->keyLen)) {
      Serial.println("CAMHUB: TLS beginDer failed");
      delete tls;
      delete rawTcp;
      continue;
    }
    tls->setLabel("C");
    HubClient &c = im->clients[slot];
    memset(c.hdr, 0, sizeof(c.hdr));
    c.tls = tls;
    c.active = true;
    c.handshakeDone = false;
    c.remoteIp = remoteIp;
    c.remotePort = remotePort;
    c.startedMs = millis();
    c.lastActivityMs = c.startedMs;
    c.setupDone = false;
    c.hdrGot = 0;
    c.haveHeader = false;
    c.payloadLen = 0;
    c.payloadGot = 0;
    c.waitingFetch = false;
    s_clientCount++;
  }

  for (int i = 0; i < HUB_MAX_CLIENTS; i++) {
    HubClient &c = im->clients[i];
    if (!c.active) continue;
    if (!c.tls || !c.tls->isOk() || !c.tls->connected()) {
      closeHubClient(im, i);
      continue;
    }
    // A client that disappears without FIN/RST (reset, power loss, WiFi drop)
    // otherwise keeps its slot forever and blocks new camera clients.
    if (c.handshakeDone && c.lastActivityMs != 0 &&
        millis() - c.lastActivityMs > HUB_IDLE_TIMEOUT_MS) {
      closeHubClient(im, i);
      continue;
    }

    if (!c.handshakeDone) {
      int hs = c.tls->continueHandshake();
      if (hs < 0) {
        closeHubClient(im, i);
      } else if (hs > 0) {
        c.handshakeDone = true;
        c.lastActivityMs = millis();
      } else if (millis() - c.startedMs > 15000) {
        closeHubClient(im, i);
      }
      continue;
    }

    if (c.waitingFetch) {
      uint32_t len = 0;
      if (s_cacheMtx) {
        len = s_cacheLen;
      }
      if (len > 0 || millis() - c.waitStart > 2500) {
        c.waitingFetch = false;
        if (!serveImage(im, c, c.waitSeq)) closeHubClient(im, i);
        else c.lastActivityMs = millis();
      }
      continue;
    }

    bool closed = false;
    while (c.active && c.tls->available() > 0) {
      c.lastActivityMs = millis();
      if (!c.haveHeader) {
        int r = c.tls->read(c.hdr + c.hdrGot, 16 - c.hdrGot);
        if (r <= 0) break;
        c.hdrGot += (size_t)r;
        if (c.hdrGot == 16) {
          c.payloadLen = rd32(c.hdr);
          if (c.payloadLen > HUB_FRAME_MAX) {
            closeHubClient(im, i);
            closed = true;
            break;
          }
          c.haveHeader = true;
          c.payloadGot = 0;
          if (c.payloadLen == 0) {
            handleClientFrame(im, i);
            if (!c.active) { closed = true; break; }
            resetRequest(c);
          }
        }
      } else {
        int r = c.tls->read(c.payload + c.payloadGot, c.payloadLen - c.payloadGot);
        if (r <= 0) break;
        c.payloadGot += (size_t)r;
        if (c.payloadGot == c.payloadLen) {
          handleClientFrame(im, i);
          if (!c.active) { closed = true; break; }
          resetRequest(c);
        }
      }
    }
    if (closed) continue;
    if (!c.tls->isOk() || !c.tls->connected()) {
      closeHubClient(im, i);
    }
  }
}

#else  // !ESP32

struct CameraHub::Impl {};
CameraHub::CameraHub() : _impl(nullptr) {}
CameraHub::~CameraHub() {}
void CameraHub::begin(const uint8_t *, size_t, const uint8_t *, size_t, const char *, const char *) {}
void CameraHub::loop() {}
int CameraHub::activeClients() const { return 0; }
int CameraHub::getClients(GatewayClientSnapshot *, int) const { return 0; }

#endif
