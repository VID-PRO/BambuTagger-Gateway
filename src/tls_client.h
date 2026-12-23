#pragma once

#ifdef ESP32
#include <WiFi.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/pk.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>

// Route large mbedTLS allocations (mainly the ~16 KB TLS input/output record
// buffers of each SSL context) into PSRAM. ESP-IDF's default allocator forces
// all mbedTLS memory into internal RAM, which limits the gateway to roughly
// three concurrent TLS clients. Small crypto/handshake allocations stay in
// internal RAM.
void tlsEnablePsramAllocator();

class TlsWiFiClient : public WiFiClient {
public:
  TlsWiFiClient();
  ~TlsWiFiClient();

  bool beginDer(WiFiClient *tcp, const uint8_t *certDer, size_t certLen,
                const uint8_t *keyDer, size_t keyLen);
  int continueHandshake();  // 1=done, 0=busy, -1=error
  bool isTls() { return _ok && _tcp; }
  bool isOk() { return _ok; }
  bool handshakeDone() { return _hsDone; }
  void setLabel(const char *label);
  void feedData(uint8_t b) { _feedBuf[_feedLen++] = b; }
  void bufferReadData(const uint8_t *data, size_t len) {
    // Only store if buffer is empty — otherwise data from read() takes priority
    if (_rlen == 0 && len > 0) {
      if (len > sizeof(_rbuf)) len = sizeof(_rbuf);
      memcpy(_rbuf, data, len);
      _rlen = len;
      _rpos = 0;
    }
  }

  void stop() override;
  size_t write(uint8_t b) override;
  size_t write(const uint8_t *buf, size_t size) override;
  int available() override;
  int read() override;
  int read(uint8_t *buf, size_t size) override;
  int peek() override;
  void flush() override;
  uint8_t connected() override;
  operator bool() override;

  using WiFiClient::remoteIP;
  using WiFiClient::remotePort;

private:
  WiFiClient *_tcp = nullptr;
  bool _ok = false;
  bool _hsDone = false;
  bool _sslReady = false;
  int _hsRetries = 0;
  unsigned long _hsStart = 0;
  int _hsState = 0;
  int _lastLoggedState = -1;
  uint8_t _feedBuf[64];
  uint8_t _feedLen = 0;
  char _label[8] = "T";
  // Internal read buffer — fetches a TLS record chunk (up to 512 bytes)
  uint8_t _rbuf[512];
  size_t _rlen = 0;
  size_t _rpos = 0;
  mbedtls_ssl_context _ssl;

  static int bio_recv(void *ctx, unsigned char *buf, size_t len);
  static int bio_send(void *ctx, const unsigned char *buf, size_t len);
};
#endif  // #ifdef ESP32
