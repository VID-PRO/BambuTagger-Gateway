#include "tcp_proxy.h"
#ifdef ESP32
#include <ESPmDNS.h>
#include <lwip/sockets.h>
#include <errno.h>

// Arduino WiFiClient::connected() calls recv(..., 0) and therefore does not
// detect an orderly FIN from the peer. Probe the socket with MSG_PEEK so stale
// camera/FTPS clients release their sockets immediately.
static bool proxyConnAlive(WiFiClient &c) {
  if (!c.connected()) return false;
  if (c.available() > 0) return true;
  int fd = c.fd();
  if (fd < 0) return false;
  char b;
  int r = recv(fd, &b, 1, MSG_DONTWAIT | MSG_PEEK);
  if (r == 0) return false;
  if (r < 0 && errno != EWOULDBLOCK && errno != EAGAIN && errno != ENOENT) return false;
  return true;
}
#else
static bool proxyConnAlive(WiFiClient &c) { return c.connected(); }
#endif

TcpProxy::TcpProxy(const char *name, uint16_t localPort, const char *remoteHost,
                   uint16_t remotePort, uint8_t maxClients)
  : _name(name), _localPort(localPort), _remotePort(remotePort),
    _remoteHost(remoteHost), _maxClients(maxClients),
    _server(localPort), _lastReconnect(0), _disconnected(true) {
  _clients = new ProxyClient[maxClients];
  for (uint8_t i = 0; i < maxClients; i++) {
    _clients[i].active = false;
    _clients[i].local = nullptr;
  }
}

void TcpProxy::begin() {
  _server.begin();
  _server.setNoDelay(true);
}

void TcpProxy::loop() {
  // Don't attempt upstream connection without station WiFi (avoids DNS errors)
  if (!WiFi.isConnected()) return;
  // Don't attempt upstream connection without a configured remote host
  if (strlen(_remoteHost) == 0) return;

  // Accept local clients first so the upstream connection is only opened
  // while somebody actually uses the camera/FTPS stream. This avoids holding
  // unused printer connection slots and hides printer reconnect attempts.
  while (acceptClient() >= 0) {}

  if (activeClients() == 0) {
    if (proxyConnAlive(_upstream)) _upstream.stop();
    _disconnected = true;
    return;
  }

  if (!proxyConnAlive(_upstream)) {
    if (!_disconnected) {
      // Upstream was lost: close existing clients so they reconnect cleanly.
      disconnectAll();
      _disconnected = true;
      if (activeClients() == 0) return;
    }
    unsigned long now = millis();
    if (now - _lastReconnect > 5000) {
      _lastReconnect = now;
      if (connectUpstream()) {
        _disconnected = false;
      }
    }
    if (!proxyConnAlive(_upstream)) return;
  }

  // forward upstream -> all downstream (broadcast)
  forwardUpToDown();

  // forward downstream -> upstream (round-robin one client at a time)
  for (uint8_t i = 0; i < _maxClients; i++) {
    if (!_clients[i].active) continue;
    if (!proxyConnAlive(*_clients[i].local)) {
      disconnectClient(i);
      continue;
    }
    forwardDownToUp(i);
  }
}

int TcpProxy::activeClients() const {
  int n = 0;
  for (uint8_t i = 0; i < _maxClients; i++) {
    if (_clients[i].active) n++;
  }
  return n;
}

void TcpProxy::setRemote(const char *host, uint16_t port) {
  _remoteHost = host;
  _remotePort = port;
  // force reconnect on next loop
  if (_upstream.connected()) {
    _upstream.stop();
  }
  disconnectAll();
  _disconnected = true;
  _lastReconnect = 0;
}

bool TcpProxy::connectUpstream() {
  if (_upstream.connected()) return true;
  _upstream.stop();
  // Arduino core 3.x: choose the connect/read/write timeout in milliseconds.
  _upstream.setConnectionTimeout(2000);

  const char *host = _remoteHost;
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
      Serial.printf("%s: resolved %s.local -> %s\n", _name, name, host);
    }
  }
#endif
  if (!_upstream.connect(host, _remotePort)) return false;
  _upstream.setNoDelay(true);
  return true;
}

int TcpProxy::acceptClient() {
  WiFiClient *c = new WiFiClient(_server.accept());
  if (!c || !c->connected()) {
    delete c;
    return -1;
  }
  c->setNoDelay(true);

  for (uint8_t i = 0; i < _maxClients; i++) {
    if (!_clients[i].active) {
      _clients[i].local = c;
      _clients[i].active = true;
      return i;
    }
  }
  c->stop();
  delete c;
  return -2;
}

void TcpProxy::disconnectClient(int idx) {
  if (!_clients[idx].active) return;
  _clients[idx].local->stop();
  delete _clients[idx].local;
  _clients[idx].local = nullptr;
  _clients[idx].active = false;
}

void TcpProxy::disconnectAll() {
  for (uint8_t i = 0; i < _maxClients; i++) {
    if (_clients[i].active) {
      disconnectClient(i);
    }
  }
}

void TcpProxy::forwardUpToDown() {
  if (!_upstream.available()) return;
  uint8_t buf[4096];
  int len = _upstream.read(buf, sizeof(buf));
  if (len <= 0) return;
  for (uint8_t i = 0; i < _maxClients; i++) {
    if (_clients[i].active) {
      _clients[i].local->write(buf, len);
    }
  }
}

void TcpProxy::forwardDownToUp(int idx) {
  if (!_clients[idx].local->available()) return;
  uint8_t buf[1024];
  int len = _clients[idx].local->read(buf, sizeof(buf));
  if (len <= 0) return;
  _upstream.write(buf, len);
}
