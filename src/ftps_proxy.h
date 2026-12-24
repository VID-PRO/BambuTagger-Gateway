#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <stdint.h>
#include "config.h"
#include "client_list.h"

// FTPS-aware proxy for port 990.
//
// A raw TCP forwarder only covers the FTPS control channel.  The passive data
// connection (PASV) is negotiated inside the encrypted control channel and
// points at an ephemeral printer port.  This proxy terminates TLS on the
// client side, relays FTP control lines to the printer, rewrites PASV/EPSV
// replies to point back at the gateway and proxies the data channel as well.
//
// Both the control and data connections from clients reuse the gateway's
// existing port 990 listener (the rewritten PASV port is 990).
class FtpsProxy {
public:
  FtpsProxy();

  void begin(const uint8_t *certDer, size_t certLen,
             const uint8_t *keyDer, size_t keyLen,
             const char *printerHost);
  void setPauseCallbacks(void (*pauseFn)(), void (*resumeFn)());
  void loop();

  // For the web UI status: number of active client-side sessions
  int activeClients() const;
  // Copies snapshots of the active control/data sessions.
  int getClients(GatewayClientSnapshot *out, int max) const;

private:
  struct ControlSession;
  struct DataSession;

  WiFiServer _server;
  const uint8_t *_certDer = nullptr;
  size_t _certLen = 0;
  const uint8_t *_keyDer = nullptr;
  size_t _keyLen = 0;
  char _printerHost[64] = {};

  void (*_pauseFn)() = nullptr;
  void (*_resumeFn)() = nullptr;
  bool _plainPaused = false;

  ControlSession *_ctrl = nullptr;
  DataSession *_data = nullptr;

  void pausePlain();
  void resumePlain();
  void handleAccept();
  bool connectUpstreamHost(char *out, size_t outLen);
  void startUpstreamControl();
  void finishControl();
  void startDataUpstream();
  void finishData();
  void relayControl();
  void relayData();
  bool processServerLine(const char *line, size_t len);
};
