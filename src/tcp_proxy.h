#pragma once

#ifdef ESP32
#include <WiFi.h>
#else
#include <ESP8266WiFi.h>
#endif
#include "config.h"

struct ProxyClient {
  WiFiClient *local;
  WiFiClient *up;
  bool active;
  unsigned long lastConnectAttempt;
};

class TcpProxy {
public:
  TcpProxy(const char *name, uint16_t localPort, const char *remoteHost,
           uint16_t remotePort, uint8_t maxClients);
  void begin();
  void loop();
  void setRemote(const char *host, uint16_t port);
  int activeClients() const;

private:
  const char *_name;
  uint16_t _localPort, _remotePort;
  const char *_remoteHost;
  uint8_t _maxClients;
  WiFiServer _server;
  ProxyClient *_clients;

  int acceptClient();
  void disconnectClient(int idx);
  void disconnectAll();
  bool connectUpstream(ProxyClient &c);
  void forwardUpToDown(ProxyClient &c);
  void forwardDownToUp(ProxyClient &c);
};
