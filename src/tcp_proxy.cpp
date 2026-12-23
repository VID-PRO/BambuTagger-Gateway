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
    _server(localPort) {
  _clients = new ProxyClient[maxClients];
  for (uint8_t i = 0; i < maxClients; i++) {
    _clients[i].active = false;
    _clients[i].local = nullptr;
    _clients[i].up = nullptr;
    _clients[i].lastConnectAttempt = 0;
  }
}

void TcpProxy::begin() {
  _server.begin();
  _server.setNoDelay(true);
}

void TcpProxy::loop() {
  // Don't attempt upstream connections without station WiFi (avoids DNS errors)
  if (!WiFi.isConnected()) return;
  // Don't attempt upstream connections without a configured remote host
  if (strlen(_remoteHost) == 0) return;

  while (acceptClient() >= 0) {}

  for (uint8_t i = 0; i < _maxClients; i++) {
    ProxyClient &c = _clients[i];
    if (!c.active) continue;

    if (!c.local || !proxyConnAlive(*c.local)) {
      disconnectClient(i);
      continue;
    }

    // Each downstream client owns its own upstream connection. A Bambu
    // camera endpoint speaks TLS end-to-end; broadcasting one shared upstream
    // stream to several TLS clients corrupts their handshake/records.
    if (!c.up) {
      unsigned long now = millis();
      if (c.lastConnectAttempt &&
          (unsigned long)(now - c.lastConnectAttempt) < 1000UL) {
        continue;
      }
      c.lastConnectAttempt = now;
      if (!connectUpstream(c)) continue;
    } else if (!proxyConnAlive(*c.up)) {
      // Peer closed the upstream side: tear down the local side too.
      // Keeping the local socket and silently swapping upstreams would drop
      // the end-to-end TLS handshake of the client.
      disconnectClient(i);
      continue;
    }

    forwardUpToDown(c);
    if (!_clients[i].active) continue;
    forwardDownToUp(c);

    ProxyClient &d = _clients[i];
    if (!d.active) continue;
    if (!d.local || !proxyConnAlive(*d.local) ||
        !d.up || !proxyConnAlive(*d.up)) {
      disconnectClient(i);
    }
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
  disconnectAll();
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
      _clients[i].up = nullptr;
      _clients[i].active = true;
      _clients[i].lastConnectAttempt = 0;
      return i;
    }
  }
  c->stop();
  delete c;
  return -2;
}

void TcpProxy::disconnectClient(int idx) {
  if (idx < 0 || idx >= _maxClients) return;
  ProxyClient &c = _clients[idx];
  if (!c.active) return;
  c.active = false;
  if (c.local) {
    c.local->stop();
    delete c.local;
    c.local = nullptr;
  }
  if (c.up) {
    c.up->stop();
    delete c.up;
    c.up = nullptr;
  }
}

void TcpProxy::disconnectAll() {
  for (uint8_t i = 0; i < _maxClients; i++) {
    disconnectClient(i);
  }
}

bool TcpProxy::connectUpstream(ProxyClient &c) {
  if (!c.up) c.up = new WiFiClient();
  c.up->stop();
  // Arduino core 3.x: choose the connect timeout in milliseconds.
  c.up->setConnectionTimeout(1000);

  const char *host = _remoteHost;
  char resolved[64];
#ifdef ESP32
  size_t hl = strlen(host);
  if (hl > 6 && strcmp(host + hl - 6, ".local") == 0 && WiFi.isConnected()) {
    char name[64];
    size_t nl = hl - 6;
    memcpy(name, host, nl);
    name[nl] = '\0';
    IPAddress ip = MDNS.queryHost(name, 1500);
    if (ip != IPAddress(0, 0, 0, 0)) {
      snprintf(resolved, sizeof(resolved), "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
      host = resolved;
    }
  }
#endif
  if (!c.up->connect(host, _remotePort)) return false;
  c.up->setNoDelay(true);
  return true;
}

void TcpProxy::forwardUpToDown(ProxyClient &c) {
  if (!c.up || !c.local) return;
  // Keep per-loop work bounded so web/MQTT stay responsive while a camera
  // frame (up to ~80 KB) is streaming.
  uint8_t buf[2048];
  for (int budget = 8; budget > 0; budget--) {
    if (!proxyConnAlive(*c.up) || c.up->available() <= 0) break;
    int len = c.up->read(buf, sizeof(buf));
    if (len <= 0) break;
    size_t sent = 0;
    while (sent < (size_t)len) {
      if (!proxyConnAlive(*c.local)) return;
      size_t w = c.local->write(buf + sent, (size_t)len - sent);
      if (w == 0) return;
      sent += w;
    }
  }
}

void TcpProxy::forwardDownToUp(ProxyClient &c) {
  if (!c.up || !c.local) return;
  if (!proxyConnAlive(*c.up)) return;
  uint8_t buf[2048];
  for (int budget = 8; budget > 0; budget--) {
    if (!proxyConnAlive(*c.local) || c.local->available() <= 0) break;
    int len = c.local->read(buf, sizeof(buf));
    if (len <= 0) break;
    size_t sent = 0;
    while (sent < (size_t)len) {
      if (!proxyConnAlive(*c.up)) return;
      size_t w = c.up->write(buf + sent, (size_t)len - sent);
      if (w == 0) return;
      sent += w;
    }
  }
}
