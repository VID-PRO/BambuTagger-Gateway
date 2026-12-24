#include "client_names.h"

#ifdef ESP32
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <ESPmDNS.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>

namespace {

constexpr uint32_t REFRESH_MS = 300000UL;
constexpr uint32_t RETRY_EMPTY_MS = 8000UL;
constexpr uint32_t RETRY_KNOWN_MS = 30000UL;

uint16_t rd16(const uint8_t *p) {
  return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

bool readDnsName(const uint8_t *buf, size_t len, size_t &off,
                 char *out, size_t outLen) {
  size_t pos = off;
  size_t next = 0;
  bool jumped = false;
  int guard = 0;
  size_t opos = 0;
  if (out && outLen) out[0] = '\0';
  while (pos < len) {
    if (++guard > 64) return false;
    uint8_t l = buf[pos];
    if (l == 0) {
      pos++;
      if (!jumped) next = pos;
      break;
    }
    if ((l & 0xC0) == 0xC0) {
      if (pos + 1 >= len) return false;
      size_t ptr = ((size_t)(l & 0x3F) << 8) | buf[pos + 1];
      if (!jumped) {
        next = pos + 2;
        jumped = true;
      }
      if (ptr >= len) return false;
      pos = ptr;
      continue;
    }
    if (l & 0xC0) return false;
    if (pos + 1 + l > len) return false;
    if (out && outLen) {
      if (opos > 0 && opos + 1 < outLen) out[opos++] = '.';
      size_t copy = l;
      if (opos + copy >= outLen) copy = (outLen - 1 > opos) ? outLen - 1 - opos : 0;
      if (copy > 0) {
        memcpy(out + opos, buf + pos + 1, copy);
        opos += copy;
      }
      out[opos] = '\0';
    }
    pos += 1 + l;
  }
  off = next ? next : pos;
  return true;
}

bool sameDnsName(const char *a, const char *b) {
  size_t la = strlen(a);
  size_t lb = strlen(b);
  while (la > 0 && a[la - 1] == '.') la--;
  while (lb > 0 && b[lb - 1] == '.') lb--;
  if (la != lb) return false;
  for (size_t i = 0; i < la; i++) {
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
  }
  return true;
}

void cleanName(char *s) {
  size_t l = strlen(s);
  while (l > 0 && (s[l - 1] == '.' || s[l - 1] == ' ')) s[--l] = '\0';
  for (size_t i = 0; s[i]; i++) {
    if ((unsigned char)s[i] < 0x20) s[i] = '\0';
  }
}

size_t buildPtrQuery(uint8_t *buf, size_t max, const char *rev,
                     uint16_t id, bool qu) {
  if (!buf || max < 40) return 0;
  memset(buf, 0, 12);
  buf[0] = (uint8_t)(id >> 8);
  buf[1] = (uint8_t)(id & 0xFF);
  buf[2] = 0x01;  // recursion desired (unicast DNS); ignored by mDNS
  buf[5] = 1;     // QDCOUNT = 1
  size_t pos = 12;
  const char *p = rev;
  while (*p) {
    const char *dot = strchr(p, '.');
    size_t l = dot ? (size_t)(dot - p) : strlen(p);
    if (l == 0 || l > 63 || pos + 1 + l + 1 > max) return 0;
    buf[pos++] = (uint8_t)l;
    memcpy(buf + pos, p, l);
    pos += l;
    p = dot ? dot + 1 : p + l;
  }
  buf[pos++] = 0;
  if (pos + 4 > max) return 0;
  buf[pos++] = 0;
  buf[pos++] = 12;                       // QTYPE PTR
  buf[pos++] = qu ? 0x80 : 0x00;         // QCLASS IN (+ QU bit for mDNS)
  buf[pos++] = 0x01;
  return pos;
}

bool parsePtrResponse(const uint8_t *buf, size_t len, const char *wantOwner,
                      uint16_t wantId, bool checkId, bool requireOwner,
                      char *out, size_t outLen) {
  if (len < 12) return false;
  if (checkId && rd16(buf) != wantId) return false;
  uint16_t flags = rd16(buf + 2);
  if (!(flags & 0x8000)) return false;
  if ((flags & 0x000F) != 0) return false;  // NXDOMAIN/SERVFAIL etc.
  uint16_t qd = rd16(buf + 4);
  uint16_t an = rd16(buf + 6);
  uint16_t ns = rd16(buf + 8);
  uint16_t ar = rd16(buf + 10);
  size_t off = 12;
  char tmp[128];
  for (uint16_t i = 0; i < qd; i++) {
    if (!readDnsName(buf, len, off, tmp, sizeof(tmp))) return false;
    if (off + 4 > len) return false;
    off += 4;
  }
  uint32_t total = (uint32_t)an + ns + ar;
  if (total > 96) total = 96;
  for (uint32_t i = 0; i < total && off + 10 <= len; i++) {
    char owner[128];
    if (!readDnsName(buf, len, off, owner, sizeof(owner))) return false;
    if (off + 10 > len) return false;
    uint16_t type = rd16(buf + off);
    uint16_t cls = rd16(buf + off + 2);
    uint16_t rdlen = rd16(buf + off + 8);
    size_t rdata = off + 10;
    off = rdata + rdlen;
    if (off > len) return false;
    if (type != 12 || (cls & 0x7FFF) != 1 || rdlen == 0) continue;
    if (requireOwner && !sameDnsName(owner, wantOwner)) continue;
    size_t noff = rdata;
    char target[128];
    if (!readDnsName(buf, len, noff, target, sizeof(target))) continue;
    cleanName(target);
    if (target[0] != '\0' && !sameDnsName(target, wantOwner)) {
      snprintf(out, outLen, "%s", target);
      return true;
    }
  }
  return false;
}

bool waitPtr(WiFiUDP &udp, const char *rev, uint16_t id, bool checkId,
             bool requireOwner, char *out, size_t outLen, uint32_t timeoutMs) {
  uint8_t buf[512];
  uint32_t start = millis();
  while ((uint32_t)(millis() - start) < timeoutMs) {
    int sz = udp.parsePacket();
    if (sz > 0) {
      int n = udp.read(buf, sizeof(buf));
      if (n > 0 && parsePtrResponse(buf, (size_t)n, rev, id, checkId,
                                    requireOwner, out, outLen)) {
        return true;
      }
    } else {
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
  return false;
}

bool queryMdns(const char *rev, char *out, size_t outLen) {
  uint8_t q[256];
  uint16_t id = (uint16_t)(millis() & 0xFFFF);
  if (!id) id = 1;
  size_t qlen = buildPtrQuery(q, sizeof(q), rev, id, false);
  if (qlen == 0) return false;
  const IPAddress mcast(224, 0, 0, 251);

  // Prefer the real multicast mDNS port so responders can answer multicast.
  {
    WiFiUDP udp;
    if (udp.beginMulticast(mcast, 5353)) {
      udp.beginPacket(mcast, 5353);
      udp.write(q, qlen);
      udp.endPacket();
      bool ok = waitPtr(udp, rev, id, false, true, out, outLen, 500);
      udp.stop();
      if (ok) return true;
    }
  }
  // Fallback: QU (unicast response) query from an ephemeral port.
  {
    WiFiUDP udp;
    if (udp.begin(0)) {
      uint8_t q2[256];
      size_t q2len = buildPtrQuery(q2, sizeof(q2), rev, id, true);
      if (q2len > 0) {
        udp.beginPacket(mcast, 5353);
        udp.write(q2, q2len);
        udp.endPacket();
        bool ok = waitPtr(udp, rev, id, false, true, out, outLen, 300);
        udp.stop();
        if (ok) return true;
      }
    }
  }
  return false;
}

// Resolve an IP to the hostname advertised in the local mDNS cache/by
// responders (e.g. Knomi/Status/SpoolBuddy all announce an _http._tcp
// service whose SRV target is their .local hostname). Reverse PTR answers
// from a unicast DNS server are often aliases or stale DHCP names, so the
// mDNS service answer takes precedence.
bool queryMdnsServiceName(const char *ip, char *out, size_t outLen) {
  IPAddress target;
  if (!ip || !out || outLen == 0 || !target.fromString(ip)) return false;
  out[0] = '\0';
  static const char *const kServices[] = {"_http", "_bambu", "_arduino"};
  for (const char *svc : kServices) {
    mdns_result_t *results = nullptr;
    esp_err_t err = mdns_query_ptr(svc, "_tcp", 700, 24, &results);
    if (err != ESP_OK || !results) continue;
    bool found = false;
    for (mdns_result_t *r = results; r && !found; r = r->next) {
      if (!r->hostname || !r->hostname[0]) continue;
      for (mdns_ip_addr_t *a = r->addr; a; a = a->next) {
        if (a->addr.type != ESP_IPADDR_TYPE_V4) continue;
        IPAddress addr(a->addr.u_addr.ip4.addr);
        if (addr != target) continue;
        char host[80];
        snprintf(host, sizeof(host), "%s", r->hostname);
        cleanName(host);
        size_t hl = strlen(host);
        if (hl == 0) continue;
        bool hasLocal = hl >= 6 && sameDnsName(host + hl - 6, ".local");
        if (hasLocal) snprintf(out, outLen, "%s", host);
        else snprintf(out, outLen, "%s.local", host);
        cleanName(out);
        found = out[0] != '\0';
        break;
      }
    }
    mdns_query_results_free(results);
    if (found) return true;
  }
  return false;
}

bool queryDns(const char *rev, char *out, size_t outLen) {
  IPAddress dns = WiFi.dnsIP(0);
  if (dns == IPAddress(0, 0, 0, 0)) return false;
  uint8_t q[256];
  uint16_t id = (uint16_t)(millis() & 0xFFFF);
  if (!id) id = 1;
  size_t qlen = buildPtrQuery(q, sizeof(q), rev, id, false);
  if (qlen == 0) return false;
  WiFiUDP udp;
  if (!udp.begin(0)) return false;
  udp.beginPacket(dns, 53);
  udp.write(q, qlen);
  udp.endPacket();
  bool ok = waitPtr(udp, rev, id, true, true, out, outLen, 450);
  udp.stop();
  return ok;
}

}  // namespace

ClientNameResolver clientNames;

void ClientNameResolver::begin() {
  if (_mutex) return;
  SemaphoreHandle_t mtx = xSemaphoreCreateMutex();
  _mutex = mtx;
  TaskHandle_t task = nullptr;
  xTaskCreate(taskEntry, "clientnames", 6144, this, 1, &task);
  _task = task;
}

void ClientNameResolver::taskEntry(void *arg) {
  static_cast<ClientNameResolver *>(arg)->taskLoop();
}

void ClientNameResolver::lookup(const char *ip, char *out, size_t outLen) {
  if (!out || outLen == 0) return;
  out[0] = '\0';
  if (!ip || !ip[0] || !_mutex) return;
  SemaphoreHandle_t mtx = static_cast<SemaphoreHandle_t>(_mutex);
  xSemaphoreTake(mtx, portMAX_DELAY);
  Entry *e = nullptr;
  Entry *freeSlot = nullptr;
  Entry *oldest = nullptr;
  for (int i = 0; i < MAX_ENTRIES; i++) {
    Entry &c = _entries[i];
    if (c.ip[0] != '\0' && strcmp(c.ip, ip) == 0) {
      e = &c;
      break;
    }
    if (c.ip[0] == '\0' && !freeSlot) {
      freeSlot = &c;
    } else if (c.ip[0] != '\0' && !c.busy) {
      if (!oldest || c.lastAttempt < oldest->lastAttempt) oldest = &c;
    }
  }
  if (!e) {
    e = freeSlot ? freeSlot : oldest;
    if (e) {
      memset(e, 0, sizeof(*e));
      snprintf(e->ip, sizeof(e->ip), "%s", ip);
    }
  }
  if (e && e->name[0] != '\0') {
    snprintf(out, outLen, "%s", e->name);
  }
  xSemaphoreGive(mtx);
}

void ClientNameResolver::taskLoop() {
  SemaphoreHandle_t mtx = static_cast<SemaphoreHandle_t>(_mutex);
  for (;;) {
    if (!WiFi.isConnected()) {
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    char ip[16] = {};
    bool have = false;
    xSemaphoreTake(mtx, portMAX_DELAY);
    uint32_t now = millis();
    Entry *pick = nullptr;
    for (int i = 0; i < MAX_ENTRIES; i++) {
      Entry &e = _entries[i];
      if (e.ip[0] == '\0' || e.busy) continue;
      bool need = (e.name[0] == '\0') || ((uint32_t)(now - e.resolvedAt) >= REFRESH_MS);
      if (!need) continue;
      uint32_t waitMs = e.name[0] ? RETRY_KNOWN_MS : RETRY_EMPTY_MS;
      if (e.lastAttempt != 0 && (uint32_t)(now - e.lastAttempt) < waitMs) continue;
      if (!pick || e.lastAttempt < pick->lastAttempt) pick = &e;
    }
    if (pick) {
      pick->busy = true;
      pick->lastAttempt = now;
      snprintf(ip, sizeof(ip), "%s", pick->ip);
      have = true;
    }
    xSemaphoreGive(mtx);
    if (!have) {
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    char resolved[80] = {};
    bool ok = resolve(ip, resolved, sizeof(resolved));
    xSemaphoreTake(mtx, portMAX_DELAY);
    for (int i = 0; i < MAX_ENTRIES; i++) {
      Entry &e = _entries[i];
      if (strcmp(e.ip, ip) != 0) continue;
      if (ok && resolved[0] != '\0') {
        if (strcmp(e.name, resolved) != 0) {
          Serial.printf("HOSTNAME: %s -> %s\n", ip, resolved);
        }
        snprintf(e.name, sizeof(e.name), "%s", resolved);
        e.resolvedAt = millis();
      }
      e.busy = false;
      e.lastAttempt = millis();
      break;
    }
    xSemaphoreGive(mtx);
  }
}

bool ClientNameResolver::resolve(const char *ip, char *out, size_t outLen) {
  if (!out || outLen == 0) return false;
  out[0] = '\0';
  int a = 0, b = 0, c = 0, d = 0;
  if (sscanf(ip, "%d.%d.%d.%d", &a, &b, &c, &d) != 4) return false;
  if (a < 0 || a > 255 || b < 0 || b > 255 || c < 0 || c > 255 || d < 0 || d > 255)
    return false;
  char rev[64];
  snprintf(rev, sizeof(rev), "%d.%d.%d.%d.in-addr.arpa", d, c, b, a);
  if (queryMdnsServiceName(ip, out, outLen)) return true;
  if (queryMdns(rev, out, outLen)) return true;
  if (queryDns(rev, out, outLen)) return true;
  return false;
}

#else

ClientNameResolver clientNames;
void ClientNameResolver::begin() {}
void ClientNameResolver::lookup(const char *, char *out, size_t outLen) {
  if (out && outLen) out[0] = '\0';
}
void ClientNameResolver::taskEntry(void *) {}
void ClientNameResolver::taskLoop() {}
bool ClientNameResolver::resolve(const char *, char *, size_t) { return false; }

#endif
