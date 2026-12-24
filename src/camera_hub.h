#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <stddef.h>
#include "client_list.h"

// Protocol-aware camera hub for port 6000.
//
// The printer exposes its chamber camera via a TLS session on port 6000 and
// accepts only a very small number of concurrent sessions. To let Console,
// Knomi, Bambu Studio and similar clients view the camera at the same time,
// the gateway keeps ONE upstream TLS session to the printer, caches the latest
// JPEG and serves the same :6000 framing protocol to any number of local TLS
// clients.
class CameraHub {
public:
  struct Impl;

  CameraHub();
  ~CameraHub();

  void begin(const uint8_t *certDer, size_t certLen,
             const uint8_t *keyDer, size_t keyLen,
             const char *printerHost, const char *printerCode);
  void loop();
  int activeClients() const;
  // Copies snapshots of the currently connected local camera clients.
  int getClients(GatewayClientSnapshot *out, int max) const;

private:
  Impl *_impl;
};
