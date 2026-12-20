<p align="center">
  <img src="Logo/klein.png" alt="BambuTagger" width="220">
</p>

<h1 align="center">BambuTagger-Gateway</h1>

<p align="center">
  <strong>Multi-client MQTT, camera and FTPS bridge for Bambu Lab printers</strong><br>
  Break the 3-connection limit with one ESP32-S3 · embedded React/Vite web UI · WS2812 status LED
</p>

<p align="center">
  <a href="https://www.bambutagger.de"><img alt="BambuTagger" src="https://img.shields.io/badge/BambuTagger-Project-00C64D?style=flat-square"></a>
  <img alt="Platform" src="https://img.shields.io/badge/Platform-ESP32--S3-2D2D2D?style=flat-square">
  <img alt="Framework" src="https://img.shields.io/badge/Framework-Arduino-2D2D2D?style=flat-square">
  <img alt="Web UI" src="https://img.shields.io/badge/Web_UI-React_%2B_Vite-61DAFB?style=flat-square">
  <a href="LICENSE"><img alt="License" src="https://img.shields.io/badge/License-GPL--3.0-blue?style=flat-square"></a>
  <a href="https://ko-fi.com/bambutagger"><img alt="Ko-fi" src="https://img.shields.io/badge/Ko--fi-Support-FF5E5B?style=flat-square&logo=ko-fi&logoColor=white"></a>
</p>

<p align="center">
  <a href="docs/screenshots/overview.png"><img src="docs/screenshots/overview.png" alt="BambuTagger-Gateway overview with connected clients, service ports and live status rail" width="760"></a><br>
  <sub><b>Web UI · Overview</b> — Live gateway status, connected clients, service ports and working status rail (demo mode).</sub>
</p>

> [!NOTE]
> Independent community project — not affiliated with or endorsed by Bambu Lab. All traffic stays on your local network.

---

## Screenshots

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/printer.png"><img src="docs/screenshots/printer.png" alt="Printer configuration with host, serial number, access code and model" width="380"></a><br>
      <sub><b>Printer</b> — host, serial number, access code and model selection</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/network.png"><img src="docs/screenshots/network.png" alt="Network settings with WiFi scan, station mode and hotspot options" width="380"></a><br>
      <sub><b>Network &amp; hotspot</b> — WiFi scan, station mode, hostname and hotspot options</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/guide.png"><img src="docs/screenshots/guide.png" alt="Step-by-step Bambu Studio and OrcaSlicer setup guide" width="380"></a><br>
      <sub><b>Setup guide</b> — Bambu Studio / OrcaSlicer connection steps and troubleshooting</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/firmware.png"><img src="docs/screenshots/firmware.png" alt="Firmware page with GitHub release update, manual OTA upload and system log" width="380"></a><br>
      <sub><b>Firmware, OTA &amp; logs</b> — GitHub release update, manual OTA upload, logs and factory reset</sub>
    </td>
  </tr>
</table>

Screenshots are taken from the built-in demo mode (`?demo=1`) of the embedded web UI.

---

## Quick Start

### 1. Flash the Gateway

```bash
# Install PlatformIO
pip install platformio

# Build and flash
pio run -e esp32-s3 -t upload --upload-port /dev/ttyACM0
```

### 2. Connect to the Gateway

After boot, the gateway creates a WiFi network named **`BambuTagger-Gateway`** (password **`987654321`**). Connect your computer or phone to it, then open **http://192.168.4.1** in a browser.

### 3. Configure Printer Settings

From the web UI, go to the **Printer** page and enter:
- **Hostname / IP** — your printer's LAN IP address
- **Access Code** — 8-digit code from your printer's Settings → Network page
- **Serial Number** — found in Settings → General → Machine Info
- **Printer Model** — your printer model (P1S, X1C, A1, etc.)

Click **Save & Reboot**. After reboot, check the Dashboard — **Printer Link** should show "connected" and the gateway's onboard WS2812 should glow green.

### 4. Set Up Bambu Studio

Open Bambu Studio → **Prepare** tab → click the printer icon → **Add Printer**. Select your model, choose **LAN** mode, and enter:
- **IP Address**: the gateway's IP (shown on the Dashboard)
- **Access Code**: your printer's access code

The gateway will relay all traffic (MQTT, camera, file transfer) to the real printer transparently. No certificate import is needed — TLS is end-to-end encrypted with the printer's own certificate.

> [!TIP]
> For detailed steps, open the **Guide** page in the web UI.

---

## Features

| Category | Details |
|---|---|
| **MQTT multiplexer** | One upstream MQTT connection to the printer; up to 8 local clients can subscribe/publish simultaneously via the gateway (port 1883) |
| **TLS passthrough** | Port 8883 transparently relays TCP to the printer — Bambu Studio connects with end-to-end TLS, no certificate configuration needed |
| **Camera broadcast** | Single upstream connection to printer camera stream; broadcasts to all connected local clients |
| **FTPS forwarder** | Single upstream FTPS connection; forwards control/data to local clients |
| **WiFi AP mode** | Creates `BambuTagger-Gateway` access point (WPA2, default password `987654321`) — clients connect directly to the gateway, no LAN reconfiguration needed |
| **Station mode** | Optionally joins your existing WiFi network alongside the AP |
| **mDNS** | Web UI/OTA at `bambutagger-gateway.local` (configurable hostname) and `_bambu._tcp` (instance `3DP-…`, TXT: serial, model, version) for Bambu Studio discovery |
| **Auto-resubscribe** | Tracks all client subscriptions; re-subscribes upstream on reconnect |
| **Topic-aware routing** | Correctly handles `#`, `+` wildcards when forwarding printer reports to local clients |
| **Web UI** | Modern React/Vite interface in the BambuTagger-Knomi/Status style (German, demo mode, live status rail, config validation) embedded in the firmware |
| **Auto-update** | One-click firmware update from latest GitHub release |
| **Fake printer mode** | Responds to Bambu Studio MQTT queries (model, serial, idle status) on any `device/X/request` topic when no real printer is connected; sends printer identity immediately on subscribe for auto-detection |
| **Status LED** | Onboard WS2812 RGB LED (GPIO48) shows boot, hotspot/setup, WiFi, printer and ready states by color and pattern |

---

## How It Works

Bambu Lab printers accept **3 simultaneous connections**. Once that limit is hit, new clients are rejected. This gateway connects as a **single client per service** and lets many local clients share those connections.

```
┌──────────────────┐      ┌──────────────────────────┐      ┌─────────────────┐
│ Bambu Studio     │─────>│                          │─────>│                 │
│ (TLS 8883)       │──┬──>│  ESP32-S3 Gateway        │──┬──>│  Bambu Lab      │
├──────────────────┤  │   │  ┌────────────────────┐  │  │   │  Printer        │
│ MQTT Client 1    │  │   │  │ MqttBridge         │  │  │   │  ┌───────────┐  │
│ MQTT Client 2    │──┼──>│  │ (plain 1883,       │──┼──┼──>│  │ MQTT 8883 │  │
│ MQTT Client 3    │  │   │  │  upstream TLS)     │  │  │   │  ├───────────┤  │
│      ...         │  │   │  ├────────────────────┤  │  │   │  │ Camera    │  │
│ MQTT Client 8    │  │   │  │ TLS Passthrough    │  │  │   │  │ Stream    │  │
├──────────────────┤  │   │  │ (8883 → printer)   │──┘  │   │  ├───────────┤  │
│ Camera Client    │──┼──>│  ├────────────────────┤     │   │  │ FTPS 990  │  │
│ Camera Client    │  │   │  │ Camera Proxy       │─────┼──>│  └───────────┘  │
│      ...         │  │   │  │ (6000 → printer)   │     │   │                 │
│ Camera Client    │  │   │  ├────────────────────┤     │   │                 │
├──────────────────┤  │   │  │ FTPS Proxy         │─────┼──>│                 │
│ FTP Client       │──┼──>│  │ (990 → printer)    │     │   │                 │
│ FTP Client       │  │   │  └────────────────────┘     │   │                 │
│      ...         │  │   │                             │   │                 │
└──────────────────┘  │   └─────────────────────────────┘   └─────────────────┘
                      └── TLS passthrough: end-to-end encrypted with ──┘
                         printer's BBL-signed certificate
```

> [!NOTE]
> **Printer sees:** 1 upstream MQTT (bridge) + 1 Studio MQTT (passthrough) + 1 camera + 1 FTPS = **up to 4 connections** (well within the 3-per-service limit; the passthrough shares the printer's MQTT listener). Local MQTT tools share the bridge's single upstream connection.

---

## Hardware

<p align="center">
  <img src="Pics/status.png" alt="BambuTagger-Gateway hardware" width="360">
</p>

### Bill of Materials

| Component | Notes | Buy |
|---|---|---|
| **ESP32-S3 board** | ESP32-S3-DevKitC-1 (or compatible board with ≥8 MB flash and onboard WS2812 on GPIO48) | [Espressif](https://www.espressif.com/) |
| 5V power supply | USB-C (ESP32-S3) | — |

### Specifications

| | ESP32-S3 |
|---|---|
| MCU | Xtensa LX7 dual-core (240 MHz) |
| RAM | 512 KB SRAM + 2 MB PSRAM |
| Flash | 8 MB (QIO 80 MHz) |
| WiFi | 802.11 b/g/n, AP + Station simultaneous |
| Status LED | Onboard WS2812 RGB, data on GPIO48 (`GATEWAY_LED_PIN` in `src/config.h`) |

### LED Status Reference

| Color & pattern | Meaning |
|-----------------|---------|
| Orange, solid (boot) | Starting up |
| Blue, breathing | Hotspot/setup mode – no home WiFi configured |
| Amber, slow blink (500 ms) | Home WiFi configured, connecting |
| Cyan, solid | WiFi connected, printer not configured yet |
| Blue, fast blink (120 ms) | WiFi up, MQTT connecting to printer |
| Green, solid | Everything connected and working |

The onboard LED is driven by the Adafruit NeoPixel library and dimmed via
`GATEWAY_LED_BRIGHTNESS` (`src/config.h`). On boards where the WS2812 is on a
different pin (or not present), adjust `GATEWAY_LED_PIN` / `GATEWAY_LED_COUNT`.

---

## Software

### Required Libraries (PlatformIO)

| Library | Version | Purpose |
|---|---|---|
| `PubSubClient` | ^2.8 | Upstream MQTT connection to printer |
| `ArduinoJson` | ^7.4 | JSON parsing |

**ESP32-S3 built-in:** `WiFi`, `WebServer`, `ESPmDNS`, `HTTPClient`, `WiFiClientSecure`, `Update`, `ArduinoOTA`

### Building

The web UI (`web/`) is a React + TypeScript + Vite app. Its production build is
gzip-compressed and embedded into the firmware by `scripts/embed_web.py`
(generating `src/web_assets.h` / `src/web_assets.cpp`).

```bash
# 1. Build the web UI and embed it
cd web
npm install
npm run build
cd ..
python scripts/embed_web.py

# 2. Build for ESP32-S3 (PlatformIO, pinned to espressif32@6.12.0 / Arduino core 2.x)
pio run -e esp32-s3

# 3. Flash ESP32-S3
pio run -e esp32-s3 -t upload --upload-port /dev/ttyACM0

# Monitor
pio device monitor -b 115200
```

For release builds the workflow patches `firmware.bin` to QIO flash mode with
`scripts/fix_qio.py`. After the first USB flash, updates can be installed from
the **Firmware** page (GitHub release or manual `.bin` upload).

### Board Settings (platformio.ini)

| Setting | ESP32-S3 |
|---|---|
| Board | `seeed_xiao_esp32s3` |
| Flash Mode | `qio` |
| Framework | Arduino |
| Monitor Speed | 115200 |
| USB CDC | `true` (native USB) |

---

## Configuration

Configuration is stored in EEPROM (512 bytes, magic `0x45`) and managed through the **web UI** (`http://192.168.4.1` in hotspot mode or `http://bambutagger-gateway.local` in station mode). Existing configs from older builds are migrated automatically (hostname defaults to `bambutagger-gateway`).  
Compile-time defaults live in `src/config.h` — they take effect after a magic-number change or EEPROM reset.
Changing the EEPROM layout (magic number) clears saved settings; re-enter them via the web UI after flashing.

### Web UI

| Page | Hash route | Description |
|---|---|---|
| Übersicht | `#/` | Live status, connected MQTT/camera/FTPS clients, service ports and connection data with copy buttons |
| Drucker | `#/printer` | Printer host (IP/hostname validation), access code, serial number, model dropdown (P1S, P1P, P2S, X1C, X1E, A1, A1 Mini, A2L) |
| Netzwerk | `#/network` | WLAN scan, station SSID/password (empty = hotspot only), network hostname (default `bambutagger-gateway`) |
| Anleitung | `#/guide` | Step-by-step Bambu Studio / OrcaSlicer setup, connection parameters, troubleshooting |
| Firmware | `#/firmware` | GitHub release check + one-click update, manual OTA `.bin` upload, system log, reboot, factory reset |

The sidebar also offers **Gerät verbinden** to point the hosted/demo UI at a
gateway on the network, and `?demo=1` forces the browser demo mode.

#### HTTP API (excerpt)

| Method & path | Description |
|---|---|
| `GET /api/meta` | Device info (version, build, chip, MAC, memory) |
| `GET /api/status` | Live status (network, printer link, client counters, OTA state) |
| `GET /api/config` | Printer and network config (secrets only as `?Set` flags) |
| `PUT /api/config/printer` | Save printer host/access code/serial/model (reboots gateway) |
| `PUT /api/config/wifi` | Save station SSID/password and/or hostname (reboots gateway) |
| `POST /api/wifi/scan` | Scan nearby WLANs |
| `GET /api/release` | Check latest GitHub release |
| `POST /api/update/github` | Download and flash the latest GitHub release |
| `POST /api/ota` | Manual firmware upload (multipart field `firmware`) |
| `GET /api/logs` | System log ring buffer (80 lines) |
| `POST /api/system/reboot` / `POST /api/system/reset` | Reboot / factory reset (`{ "confirm": "RESET" }`) |

Old HTML routes (`/setup`, `/config/settings`, `/config/wifi`, `/config/ota`) redirect to the new SPA routes.

### Compile-time Defaults (`src/config.h`)

| Setting | Default | Description |
|---|---|---|
| `PRINTER_HOST_DFLT` | `""` | Printer hostname or IP |
| `PRINTER_CODE_DFLT` | `12345678` | Printer access code |
| `PRINTER_SERIAL_DFLT` | `22E8BJ5B0000000` | Real printer serial (upstream MQTT) |
| `PRINTER_MODEL_DFLT` | `P1S` | Printer model (used for Bambu Studio handshake); options: P1S, P1P, P2S, X1C, X1E, A1, A1 Mini, A2L |
| `GATEWAY_HOSTNAME_DFLT` | `bambutagger-gateway` | Default network name (mDNS / DHCP / OTA), editable in the web UI |
| `GATEWAY_AP_SSID` | `BambuTagger-Gateway` | Gateway WiFi name |
| `GATEWAY_AP_PASS` | `987654321` | Gateway hotspot password (WPA2) |
| `GATEWAY_LED_PIN` | `48` | Onboard WS2812 data pin |
| `GATEWAY_LED_COUNT` | `1` | Number of WS2812 LEDs |
| `GATEWAY_LED_BRIGHTNESS` | `48` | Global brightness cap (0–255) |
| `MAX_MQTT_CLIENTS` | `8` | Max simultaneous local MQTT clients |
| `MQTT_BUFFER_SIZE` | `2048` | MQTT packet buffer (bytes) |

---

## Client Connection

### MQTT

The gateway provides two ways to connect:

| Parameter | Port 1883 (plain TCP) | Port 8883 (TLS passthrough) |
|---|---|---|
| Broker / Host | Gateway IP (`192.168.4.1` or STA IP) | Same |
| Port | `1883` — plain TCP | `8883` — transparent TCP relay to the printer |
| TLS | **Not encrypted** — local-only, trusted network | **End-to-end** with the real printer's certificate |
| Username | (none) | `bblp` (embedded in Bambu Studio) |
| Password | (none) | Printer access code |
| How it works | MqttBridge multiplexes one upstream connection across up to 8 local clients. Topic subscription forwarding, fake printer mode. | Raw TCP proxy — each Studio connection gets its own relay to the printer's port 8883. Studio validates the printer's BBL-signed certificate directly. |
| Best for | Local monitoring tools, MQTT clients | Bambu Studio / OrcaSlicer |

### Camera

| Parameter | Gateway Value |
|---|---|
| Host | `192.168.4.1` |
| Port | `6000` |
| Protocol | Raw TCP stream (forwarded from printer) |

### FTPS

| Parameter | Gateway Value |
|---|---|
| Host | `192.168.4.1` |
| Port | `990` |
| Protocol | Raw TCP forwarder (TLS passthrough not implemented — see limitations) |

---

## Project Structure

```
BambuTagger-Gateway/
├── platformio.ini              # Build configuration (espressif32@6.12.0)
├── scripts/embed_web.py        # Embeds web/dist gzip-compressed into src/web_assets.*
├── web/                        # React + TypeScript + Vite web UI
│   └── src/pages/              # Übersicht, Drucker, Netzwerk, Anleitung, Firmware
└── src/
    ├── config.h                # Printer credentials, WiFi, hostname default, port limits
    ├── main.cpp                # Entry point, WiFi setup, LED, bridge init, mDNS
    ├── logbuf.h                # Ring buffer for the web system log
    ├── mqtt_bridge.h/.cpp      # MQTT multiplexer (upstream + downstream + fake printer)
    ├── tcp_proxy.h/.cpp        # Generic TCP forwarder (camera, FTPS)
    ├── web_assets.h/.cpp       # Generated by scripts/embed_web.py
    └── ui/
        └── webconfig.h         # JSON API, OTA, SPA/captive serving, EEPROM config
```

---

## Protocol Details: MQTT Bridge & Passthrough

The gateway handles MQTT in two ways:

### 1. MqttBridge (port 1883)

A software MQTT broker for local tools. It:

1. **Connects upstream** to the printer's MQTT broker (port 8883) over **TLS** (`WiFiClientSecure` with `setInsecure()`) as a single client using `PubSubClient`
2. **Listens locally** on port 1883 (plain TCP) for MQTT connections
3. **Parses incoming MQTT packets** (CONNECT, SUBSCRIBE, UNSUBSCRIBE, PUBLISH, PINGREQ, DISCONNECT) and responds appropriately
4. **Tracks subscriptions** per local client, including wildcard topics (`#`, `+`)
5. **Routes upstream messages** — when the printer publishes a report, the bridge matches all local client subscriptions and forwards the message
6. **Manages upstream subscriptions** — subscribes/unsubscribes on the printer connection based on aggregated local demand; only unsubscribes when no local client still wants a topic

#### Upstream MQTT

| Parameter | Value |
|---|---|
| Port | 8883 (TLS) |
| Username | `bblp` |
| Password | Printer access code |
| Subscribe | `device/<SERIAL>/report` |
| Publish | `device/<SERIAL>/request` |
| Will topic | `device/<SERIAL>/status` |
| Will payload | `offline` (retained) |

### 2. TLS Passthrough (port 8883)

A transparent TCP relay for Bambu Studio / OrcaSlicer:

1. **Listens** on port 8883 for TCP connections
2. **Connects upstream** to the real printer's port 8883
3. **Forwards raw bytes** bidirectionally — TLS is negotiated end-to-end between the slicer and the printer
4. The printer's BBL-signed certificate is presented to the slicer, so no trust configuration is needed
5. Each slicer instance gets its own dedicated upstream connection (up to 4 simultaneous)

---

## Certificates

The gateway does **not** terminate TLS. Port 8883 is a transparent TCP relay:
TLS is negotiated end-to-end between Bambu Studio and the real printer. The
printer presents its BBL-signed certificate, which the slicer's bundled
`printer.cer` trust store already accepts.

**No certificate configuration is needed.** Just point Bambu Studio at the
gateway's IP on port 8883 as you would a real printer.

---

## Troubleshooting

| Symptom | Fix |
|---|---|
| Gateway AP not visible | Check `GATEWAY_AP_SSID` is set; verify ESP powers on (serial monitor); ESP32-S3 may need a full WiFi reset (`WiFi.mode(WIFI_OFF)` then back to `WIFI_AP`) on some boards |
| MQTT clients can't connect | Ensure clients connect to `192.168.4.1:1883` (plain MQTT for local tools) or `192.168.4.1:8883` (TCP passthrough for Bambu Studio); connect to the gateway, not the printer directly |
| Upstream MQTT fails | Verify `PRINTER_HOST`, `PRINTER_ACCESS_CODE`, `PRINTER_SERIAL`; printer must be on same network |
| Camera stream not working | Some printers use different camera ports; check your printer model's port and update `CAM_PRINTER_PORT` |
| FTPS not working | FTPS requires TLS which the TCP proxy does not terminate — use raw FTP or MQTT for file ops |
| `DNS Failed for ...` in serial | ESP32-S3 doesn't resolve `.local` mDNS names via normal DNS — the gateway handles this via `MDNS.queryHost()` once station WiFi connects |
| Status LED dark / wrong color | Check `GATEWAY_LED_PIN` matches the board's onboard WS2812 (default GPIO48). Blue breathing = hotspot/setup mode, amber blink = WiFi connecting, blue fast blink = printer MQTT connecting, green = all good |
| Bambu Studio can't connect | Connect via LAN to the gateway's IP on port 8883. The gateway relays TLS directly to the real printer — no certificate import needed. Set the printer model/serial from the Printer web page before connecting. Check that the gateway has a working upstream connection to the printer (LED green = all good). |

---

## Limitations

- **FTPS**: The TCP proxy forwards raw TCP bytes only. FTPS (FTP over TLS) requires TLS termination which is not implemented on the proxy. However, port 990 is a raw byte forwarder — if your FTPS client connects with TLS, it negotiates end-to-end with the real printer (same model as the MQTT passthrough).
- **Camera**: The proxy assumes a plain TCP stream (e.g., MJPEG). If your printer uses a different protocol, adjust accordingly.
- **Security**: Local MQTT on port 1883 is plain TCP (no TLS) — use on trusted networks only. Bambu Studio connects via TLS passthrough on port 8883 with end-to-end encryption to the real printer.
- **mDNS resolution**: ESP32-S3's `WiFi.hostByName()` does not resolve `.local` mDNS names. The gateway uses `MDNS.queryHost()` after station WiFi connects — resolution takes ~3 seconds per attempt.

---

## License & Disclaimer

This project is licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see [LICENSE](LICENSE).

Independent community project — not affiliated with or endorsed by Bambu Lab. Bambu Lab and associated marks are trademarks of their respective owners. Use at your own risk; no warranty is provided.

---

## Credits & References

- [Bambu-Research-Group](https://github.com/Bambu-Research-Group)
- MQTT client: [PubSubClient](https://github.com/knolleary/pubsubclient)
- PlatformIO: [https://platformio.org](https://platformio.org)

---

<p align="center">
  <sub>Built with ♥ for the 3D-printing community · <a href="https://www.bambutagger.de">bambutagger.de</a> · <a href="https://ko-fi.com/bambutagger">Support on Ko-fi</a></sub>
</p>
