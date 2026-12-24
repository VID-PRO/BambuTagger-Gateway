#pragma once

#include <stdint.h>

// Compact per-client snapshot exposed by the MQTT, camera and FTPS bridges
// and serialized into /api/status for the web UI.
struct GatewayClientSnapshot {
  char ip[16] = {};
  uint16_t port = 0;
  bool tls = true;
  char name[48] = {};          // MQTT client id, FTPS role, optional label
  unsigned long connectedAt = 0;
  unsigned long lastActivity = 0;
  uint8_t subs = 0;
};
