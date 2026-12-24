#pragma once

#include <stddef.h>
#include <stdint.h>

// Resolves the mDNS/DNS hostname for the IP addresses of connected clients.
// Lookups run in a small background task and are cached; lookup() never blocks.
class ClientNameResolver {
 public:
  void begin();
  // Copies the cached hostname (empty if not resolved yet) and queues a lookup.
  void lookup(const char *ip, char *out, size_t outLen);

 private:
  static constexpr int MAX_ENTRIES = 16;
  struct Entry {
    char ip[16];
    char name[80];
    uint32_t resolvedAt;
    uint32_t lastAttempt;
    bool busy;
  };
  Entry _entries[MAX_ENTRIES] = {};
  void *_mutex = nullptr;
  void *_task = nullptr;

  static void taskEntry(void *arg);
  void taskLoop();
  bool resolve(const char *ip, char *out, size_t outLen);
};

extern ClientNameResolver clientNames;
