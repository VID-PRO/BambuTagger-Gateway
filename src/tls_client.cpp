#include "tls_client.h"
#include <string.h>
#include <stdint.h>
#include <esp_heap_caps.h>
#include <mbedtls/error.h>
#include <mbedtls/platform.h>
#include <lwip/sockets.h>
#include <errno.h>
#include "logbuf.h"

#define TAG "TLS"

// Allocations of this size or larger (TLS in/out record buffers are ~16 KB
// each) are served from PSRAM when available, keeping internal RAM free for
// lwIP, WiFi and more concurrent TLS sessions.
static const size_t MBEDTLS_PSRAM_THRESHOLD = 8192;

static void *gwMbedtlsCalloc(size_t n, size_t size) {
  if (size != 0 && n > SIZE_MAX / size) return nullptr;
  size_t total = n * size;
  if (total >= MBEDTLS_PSRAM_THRESHOLD) {
    void *p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
  }
  return heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

static void gwMbedtlsFree(void *ptr) {
  if (ptr) heap_caps_free(ptr);
}

void tlsEnablePsramAllocator() {
  int r = mbedtls_platform_set_calloc_free(gwMbedtlsCalloc, gwMbedtlsFree);
  Serial.printf("TLS: mbedTLS PSRAM allocator %s (threshold %u bytes)\n",
                r == 0 ? "enabled" : "FAILED", (unsigned)MBEDTLS_PSRAM_THRESHOLD);
}

// One shared server credential/config/DRBG set for all downstream TLS
// clients. Parsing the certificate chain and private key once saves ~10 KB
// of heap per connection.
struct TlsServerShared {
  bool ready = false;
  mbedtls_ssl_config conf;
  mbedtls_x509_crt cert;
  mbedtls_pk_context pkey;
  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context drbg;
};
static TlsServerShared s_srv;

static size_t tlsDerSeqLength(const uint8_t *buf, size_t maxlen);

static bool tlsServerInitShared(const uint8_t *certDer, size_t certLen,
                                const uint8_t *keyDer, size_t keyLen) {
  if (s_srv.ready) return true;
  mbedtls_ssl_config_init(&s_srv.conf);
  mbedtls_x509_crt_init(&s_srv.cert);
  mbedtls_pk_init(&s_srv.pkey);
  mbedtls_entropy_init(&s_srv.entropy);
  mbedtls_ctr_drbg_init(&s_srv.drbg);

  int r = mbedtls_ctr_drbg_seed(&s_srv.drbg, mbedtls_entropy_func, &s_srv.entropy,
                                (const uint8_t *)TAG, strlen(TAG));
  if (r != 0) { Serial.printf("TLS: drbg seed failed: -0x%x\n", -r); return false; }

  size_t off = 0;
  while (off < certLen) {
    size_t derLen = tlsDerSeqLength(certDer + off, certLen - off);
    if (derLen == 0) { Serial.printf("TLS: bad DER at offset %u\n", (unsigned)off); return false; }
    r = mbedtls_x509_crt_parse(&s_srv.cert, certDer + off, derLen);
    if (r != 0) { Serial.printf("TLS: cert parse failed at offset %u: -0x%x\n", (unsigned)off, -r); return false; }
    off += derLen;
  }
  r = mbedtls_pk_parse_key(&s_srv.pkey, keyDer, keyLen, NULL, 0,
                           mbedtls_ctr_drbg_random, &s_srv.drbg);
  if (r != 0) { Serial.printf("TLS: key parse failed: -0x%x\n", -r); return false; }

  r = mbedtls_ssl_config_defaults(&s_srv.conf, MBEDTLS_SSL_IS_SERVER,
                                  MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
  if (r != 0) { Serial.printf("TLS: config defaults failed: -0x%x\n", -r); return false; }
  mbedtls_ssl_conf_max_tls_version(&s_srv.conf, MBEDTLS_SSL_VERSION_TLS1_2);
  mbedtls_ssl_conf_min_tls_version(&s_srv.conf, MBEDTLS_SSL_VERSION_TLS1_2);
  mbedtls_ssl_conf_authmode(&s_srv.conf, MBEDTLS_SSL_VERIFY_NONE);
  mbedtls_ssl_conf_renegotiation(&s_srv.conf, MBEDTLS_SSL_RENEGOTIATION_ENABLED);
  mbedtls_ssl_conf_rng(&s_srv.conf, mbedtls_ctr_drbg_random, &s_srv.drbg);
  mbedtls_ssl_conf_own_cert(&s_srv.conf, &s_srv.cert, &s_srv.pkey);
  s_srv.ready = true;
  return true;
}

TlsWiFiClient::TlsWiFiClient() {
  _feedLen = 0;
  _rlen = 0;
  _rpos = 0;
  _sslReady = false;
  mbedtls_ssl_init(&_ssl);
}

TlsWiFiClient::~TlsWiFiClient() {
  stop();
}

static size_t tlsDerSeqLength(const uint8_t *buf, size_t maxlen) {
  if (maxlen < 2 || buf[0] != 0x30) return 0;
  size_t len;
  if (buf[1] < 0x80) {
    len = buf[1];
    return 2 + len;
  }
  size_t nbytes = buf[1] & 0x7f;
  if (nbytes == 0 || 2 + nbytes > maxlen) return 0;
  len = 0;
  for (size_t i = 0; i < nbytes; i++)
    len = (len << 8) | buf[2 + i];
  return 2 + nbytes + len;
}

bool TlsWiFiClient::beginDer(WiFiClient *tcp, const uint8_t *certDer, size_t certLen,
                             const uint8_t *keyDer, size_t keyLen) {
  _tcp = tcp;
  _hsDone = false;
  _hsRetries = 0;
  _hsStart = 0;
  _hsState = 0;
  _lastLoggedState = -1;
  _ok = false;
  _sslReady = false;

  if (!tlsServerInitShared(certDer, certLen, keyDer, keyLen)) return false;

  int r = mbedtls_ssl_setup(&_ssl, &s_srv.conf);
  if (r != 0) { Serial.printf("TLS: ssl setup failed: -0x%x\n", -r); return false; }
  _sslReady = true;
  mbedtls_ssl_set_bio(&_ssl, this, bio_send, bio_recv, NULL);
  _ok = true;
  return true;
}

int TlsWiFiClient::continueHandshake() {
  if (!_ok || _hsDone) return _hsDone ? 1 : -1;

  if (_hsStart == 0) _hsStart = millis();

  // 30-second total timeout for entire handshake
  if (millis() - _hsStart > 30000) {
    Serial.printf("TLS: handshake timed out\n");
    logAdd('W', "TLS[%s] hs timeout state=%d retries=%d", _label, (int)_ssl.state, _hsRetries);
    _ok = false;
    return -1;
  }

  _hsRetries++;
  (void)0;

  int r = mbedtls_ssl_handshake(&_ssl);
  if (r == 0) {
    _hsDone = true; _hsRetries = 0;
    const char *cs = mbedtls_ssl_get_ciphersuite(&_ssl);
    if (cs) Serial.printf("TLS[%s]: handshake done, cipher=%s\n", _label, cs);
    return 1;
  }
  if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {
    _hsState = _ssl.state;
    if ((int)_ssl.state != _lastLoggedState) {
      _lastLoggedState = (int)_ssl.state;
      logAdd('I', "TLS[%s] hs state=%d r=%d", _label, _hsState, _hsRetries);
    }
    return 0;
  }
  _hsState = _ssl.state;
  int cs = _ssl.session_negotiate->ciphersuite;
  char errbuf[128];
  mbedtls_strerror(r, errbuf, sizeof(errbuf));
  int alertLvl = _ssl.in_msg[0], alertDesc = _ssl.in_msg[1];
  Serial.printf("TLS[%s]: handshake error: -0x%x (%s) state=%d alert=%d/%d cs=%04x\n",
                _label, -r, errbuf, _hsState, alertLvl, alertDesc, cs);
  logAdd('W', "TLS[%s] hs err -0x%x alert=%d/%d", _label, -r, alertLvl, alertDesc);
  _ok = false;
  return -1;
}

void TlsWiFiClient::stop() {
  if (_ok) {
    mbedtls_ssl_close_notify(&_ssl);
    _ok = false;
  }
  if (_tcp) {
    _tcp->stop();
    delete _tcp;
    _tcp = nullptr;
  }
  if (_sslReady) {
    mbedtls_ssl_free(&_ssl);
    mbedtls_ssl_init(&_ssl);
    _sslReady = false;
  }
  _hsDone = false;
  _rlen = 0;
  _rpos = 0;
}

size_t TlsWiFiClient::write(uint8_t b) { return write(&b, 1); }

// Encrypt and send a TLS Application Data record through mbedTLS. Using
// mbedtls_ssl_write keeps record counters, cipher contexts and retries in
// sync for every client.
size_t TlsWiFiClient::write(const uint8_t *buf, size_t size) {
  if (!_ok || !_hsDone) return 0;
  if (size == 0) return 0;
  int r = mbedtls_ssl_write(&_ssl, buf, size);
  if (r <= 0) {
    Serial.printf("TLS[%s]: ssl_write error -0x%x\n", _label, -r);
    _ok = false;
    return 0;
  }
  // NOTE: never call WiFiClient::flush() here. In the Arduino ESP32 core it
  // drains and discards the RX buffer, which destroys pipelined TLS records
  // (e.g. SUBSCRIBE + PUBLISH sent together) and desynchronises record
  // sequence numbers, surfacing later as -0x7180 MAC verification failures.
  return (size_t)r;
}

int TlsWiFiClient::available() {
  if (!_ok || !_tcp) return 0;
  int avail = mbedtls_ssl_get_bytes_avail(&_ssl);
  if (avail > 0) return avail;
  // Only fetch from TCP after handshake is done
  if (_hsDone && _tcp->available() > 0) return 1;
  return 0;
}

int TlsWiFiClient::read() {
  // Refill internal buffer if empty
  if (_rlen == 0) {
    int r = read(_rbuf, sizeof(_rbuf));
    if (r <= 0) return -1;
    _rlen = (size_t)r;
    _rpos = 0;
  }
  uint8_t b = _rbuf[_rpos++];
  _rlen--;
  return b;
}

int TlsWiFiClient::read(uint8_t *buf, size_t size) {
  if (!_ok || !_hsDone) { return -1; }
  size_t total = 0;
  // Serve from internal buffer first
  if (_rlen > 0) {
    size_t cp = (size < _rlen) ? size : _rlen;
    memcpy(buf, _rbuf + _rpos, cp);
    _rpos += cp;
    _rlen -= cp;
    buf += cp;
    size -= cp;
    total += cp;
  }
    // Read remaining from mbedtls
    if (size > 0) {
      // Skip the mbedtls_ssl_read call entirely if no data exists at any layer.
      // This avoids a WANT_READ round-trip when the connection is idle.
      if (_ssl.in_left == 0 && mbedtls_ssl_get_bytes_avail(&_ssl) == 0 &&
          (_tcp && _tcp->available() == 0)) {
        return total > 0 ? (int)total : -1;
      }
      int r = mbedtls_ssl_read(&_ssl, buf, size);
      if (r >= 0) {
        total += r;
        if (r == 0) _ok = false;  // clean TLS EOF
      } else if (r == MBEDTLS_ERR_SSL_WANT_READ) {
      // Retry only if mbedTLS has buffered record data or TCP has raw data.
      // If neither has data, no point retrying — nothing will arrive.
      bool gotData = false;
      int maxRetry = (_ssl.in_left > 0 || (_tcp && _tcp->available() > 0)) ? 10 : 0;
      for (int retry = 0; retry < maxRetry; retry++) {
        delay(5);
        r = mbedtls_ssl_read(&_ssl, buf, size);
        if (r >= 0) { total += r; gotData = true; break; }
        if (r != MBEDTLS_ERR_SSL_WANT_READ) {
          char errbuf[128];
          mbedtls_strerror(r, errbuf, sizeof(errbuf));
          Serial.printf("TLS: ssl_read error (not WANT_READ): -0x%x (%s)\n", -r, errbuf);
          break;
        }
      }
      if (!gotData) {
        return total > 0 ? (int)total : -1;
      }
    } else if (r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
      _ok = false;
      return total > 0 ? (int)total : -1;
    } else {
      char errbuf[128];
      mbedtls_strerror(r, errbuf, sizeof(errbuf));
      Serial.printf("TLS[%s]: ssl_read error: -0x%x (%s) state=%d in_msgtype=%d in_msglen=%u in_left=%u\n",
                    _label, -r, errbuf, _ssl.state, _ssl.in_msgtype,
                    (unsigned)_ssl.in_msglen, (unsigned)_ssl.in_left);
      if (_ssl.in_hdr) {
        Serial.printf("TLS[%s]: hdr %02x %02x %02x %02x %02x in_ctr %02x%02x%02x%02x%02x%02x%02x%02x\n",
                      _label, _ssl.in_hdr[0], _ssl.in_hdr[1], _ssl.in_hdr[2], _ssl.in_hdr[3], _ssl.in_hdr[4],
                      _ssl.in_ctr[0], _ssl.in_ctr[1], _ssl.in_ctr[2], _ssl.in_ctr[3],
                      _ssl.in_ctr[4], _ssl.in_ctr[5], _ssl.in_ctr[6], _ssl.in_ctr[7]);
      }
      _ok = false;
      return total > 0 ? (int)total : -1;
    }
  }
  return total > 0 ? (int)total : -1;
}

int TlsWiFiClient::peek() { return -1; }
void TlsWiFiClient::flush() {
  // No-op: WiFiClient::flush() discards unread RX data (see write()).
}
void TlsWiFiClient::setLabel(const char *label) {
  if (label) strlcpy(_label, label, sizeof(_label));
}

uint8_t TlsWiFiClient::connected() {
  if (!_ok || !_tcp) return false;
  if (!_tcp->connected()) return false;
  if (_tcp->available() > 0) return true;
  int fd = _tcp->fd();
  if (fd < 0) return false;
  char b;
  int r = recv(fd, &b, 1, MSG_DONTWAIT | MSG_PEEK);
  if (r == 0) return false;
  if (r < 0 && errno != EWOULDBLOCK && errno != EAGAIN && errno != ENOENT) return false;
  return true;
}

TlsWiFiClient::operator bool() { return _ok && _tcp && (*_tcp); }

int TlsWiFiClient::bio_recv(void *ctx, unsigned char *buf, size_t len) {
  TlsWiFiClient *c = (TlsWiFiClient *)ctx;

  // Return pre-fed data first
  if (c->_feedLen > 0) {
    size_t cp = (len < c->_feedLen) ? len : c->_feedLen;
    memcpy(buf, c->_feedBuf, cp);
    c->_feedLen -= cp;
    if (c->_feedLen > 0) memmove(c->_feedBuf, c->_feedBuf + cp, c->_feedLen);
    return cp;
  }

  if (!c->_tcp || !c->_tcp->connected()) return MBEDTLS_ERR_SSL_CONN_EOF;
  int r = c->_tcp->read(buf, len);
  if (r > 0) return r;
  // WiFiClient::read() returns -1 (or 0) when the buffer is empty — not an
  // error.  Only return CONN_EOF if the TCP connection has actually closed.
  if (!c->_tcp->connected()) return MBEDTLS_ERR_SSL_CONN_EOF;
  return MBEDTLS_ERR_SSL_WANT_READ;
}

int TlsWiFiClient::bio_send(void *ctx, const unsigned char *buf, size_t len) {
  TlsWiFiClient *c = (TlsWiFiClient *)ctx;
  if (!c->_tcp || !c->_tcp->connected()) return MBEDTLS_ERR_SSL_CONN_EOF;
  // Retry until all bytes are written.  WiFiClient::write() may return fewer
  // bytes than requested when the lwIP send buffer is full; returning
  // WANT_WRITE to mbedTLS leaves out_left > 0, causing every subsequent
  // mbedtls_ssl_read() to return WANT_READ (because it tries to flush
  // output first).
  size_t total = 0;
  unsigned long start = millis();
  while (total < len) {
    int r = c->_tcp->write(buf + total, len - total);
    if (r > 0) {
      total += (size_t)r;
      start = millis();
    } else {
      if (!c->_tcp->connected()) return MBEDTLS_ERR_SSL_CONN_EOF;
      // Stalled client must not block the gateway forever.
      if (millis() - start > 3000) return MBEDTLS_ERR_SSL_TIMEOUT;
      // TCP send buffer full — yield and retry
      delay(1);
    }
  }
  return (int)len;
}
