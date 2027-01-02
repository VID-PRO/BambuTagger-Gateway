<p align="center">
  <img src="Logo/klein.png" alt="BambuTagger" width="220">
</p>

<h1 align="center">BambuTagger-LinkBuddy</h1>

<p align="center">
  <strong>Multi-client MQTT, camera and FTPS bridge for Bambu Lab printers</strong><br>
  Break the 3-connection limit with one ESP32-S3 · embedded React/Vite web UI · WS2812 status LED
</p>

<p align="center">
  <a href="https://www.bambutagger.de"><img alt="BambuTagger" src="https://img.shields.io/badge/BambuTagger-Project-00C64D?style=flat-square"></a>
  <img alt="Platform" src="https://img.shields.io/badge/Platform-ESP32--S3-2D2D2D?style=flat-square">
  <img alt="Framework" src="https://img.shields.io/badge/Framework-ESP--IDF_5.5_%2B_Arduino_3.3-2D2D2D?style=flat-square">
  <img alt="Web UI" src="https://img.shields.io/badge/Web_UI-React_%2B_Vite-61DAFB?style=flat-square">
  <a href="LICENSE"><img alt="License" src="https://img.shields.io/badge/License-AGPL--3.0-blue?style=flat-square"></a>
  <a href="https://ko-fi.com/bambutagger"><img alt="Ko-fi" src="https://img.shields.io/badge/Ko--fi-Support-FF5E5B?style=flat-square&logo=ko-fi&logoColor=white"></a>
</p>

<p align="center">
  <a href="docs/screenshots/overview.png"><img src="docs/screenshots/overview.png" alt="BambuTagger-LinkBuddy overview with connected clients, service ports and live status rail" width="760"></a><br>
  <sub><b>Web UI · Overview</b> — Live gateway status, connected clients, service ports and working status rail (demo mode).</sub>
</p>

**English** | [Deutsch](README-de.md)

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

### 1. Flash the LinkBuddy

```bash
# Install PlatformIO
pip install platformio

# Build and flash
pio run -e esp32-s3 -t upload --upload-port /dev/ttyACM0
```

### 2. Connect to the LinkBuddy

After boot, the gateway creates a WiFi network named **`BambuTagger-LinkBuddy`** (password **`987654321`**). Connect your computer or phone to it, then open **http://192.168.4.1** in a browser.

### 3. Configure Printer Settings

From the web UI, go to the **Printer** page and enter:

- **Hostname / IP** — your printer's LAN IP address
- **Access Code** — 8-digit code from your printer's Settings → Network page
- **Serial Number** — found in Settings → General → Machine Info
- **Printer Model** — your printer model (P1S, X1C, A1, etc.)

Click **Save & Reboot**. After reboot, check the Dashboard — **Printer Link** should show "connected" and the gateway's onboard WS2812 should glow green.

### 4. Set Up Bambu Studio

Open Bambu Studio -> **Prepare** tab -> click the printer icon -> **Add Printer**. The gateway announces itself via SSDP and mDNS like a real Bambu printer. Choose **LAN** mode and enter:

- **IP Address**: the gateway's IP (shown on the Dashboard)
- **Access Code**: your printer's access code
- **Serial**: use the discovered gateway serial, or your existing printer serial - the bridge accepts both in `device/<serial>/...` topics

Bambu Studio verifies the TLS certificate of LAN printers against its bundled
`resources/cert/printer.cer`. The gateway presents its own generated Bambu-style
certificate chain, so import the gateway CA (`http://<gateway>/ca.pem`) once:

- **Windows**: open the gateway web UI -> **Anleitung** -> *Zertifikat* -> **Windows-Skript herunterladen (.cmd)**, double-click the downloaded file and confirm the UAC prompt. Alternatively run `powershell -ExecutionPolicy Bypass -File .\tools\trust-linkbuddy.ps1 -LinkBuddyIp <gateway-ip>` from an elevated PowerShell (add `-AllSlicers` for OrcaSlicer only in the repo script; the web download updates both automatically).
- **macOS**: `./tools/trust-linkbuddy.sh <gateway-ip>`

Restart Bambu Studio afterwards so it reloads `printer.cer`.

The gateway multiplexes all clients over **one** upstream MQTT/TLS connection to the printer. Downstream clients can use port **8883** (TLS terminated by the gateway with a generated Bambu-style certificate) or port **1883** (plain MQTT for local tools). See `http://<gateway>/ca.pem` for the gateway CA certificate.
> [!TIP]
> For detailed steps, open the **Guide** page in the web UI.

---

## Features

| Category | Details |
| --- | --- |
| **MQTT multiplexer** | One upstream MQTT/TLS connection to the printer; local clients can share it via **1883** (plain) and **8883** (TLS terminated by the gateway). Up to 10 local client slots. Large mbedTLS record buffers (~16 KB per direction per session) are allocated in PSRAM via a runtime allocator hook, so all slots can be used for TLS clients. lwIP is rebuilt from ESP-IDF source with 40 sockets (`CONFIG_LWIP_MAX_SOCKETS=40`), so the former 16-socket cap no longer limits the gateway. A safety guard still requires `TLS_MIN_FREE_HEAP` (80 KB) free internal heap before admitting a new TLS client |
| **TLS termination** | Port 8883 terminates TLS on the gateway with a generated Bambu-style self-signed certificate chain (serial as CN, IP SAN, Bambu OIDs). CA certificate at `/ca.pem`. Port 1883 is plain TCP for trusted LAN tools |
| **Printer discovery** | SSDP (UDP 2021 multicast NOTIFY every 4 s + M-SEARCH replies) and mDNS (`_bambu._tcp`) advertise the gateway as a Bambu printer. Model IDs match Bambu Studio: P2S `N7`, P1S `C12`, P1P `C11`, X1C `BL-P001`, X1E `C13`, A1 `N2S`, A1 Mini `N1`, A2L `N9`; the announced printer name is configurable in the web UI (default `BambuTagger`) |
| **Camera broadcast** | Single upstream connection to printer camera stream; broadcasts to all connected local clients (proxy connects lazily when a local client is present) |
| **FTPS proxy** | TLS-aware proxy on port 990: terminates client TLS, relays FTP control commands to the printer, rewrites PASV/EPSV replies back to the gateway and proxies the passive data channel (resuming the printer control TLS session). Lets BambuTagger-Knomi load job preview thumbnails through the gateway without a direct printer connection |
| **WiFi AP mode** | Creates `BambuTagger-LinkBuddy` access point (WPA2, default password `987654321`); restarts automatically if the station link is lost |
| **Station mode** | Optionally joins your existing WiFi network alongside the AP; auto-reconnect and a link watchdog reassociate if the connection becomes unhealthy |
| **mDNS** | Web UI/OTA at `bambutagger-linkbuddy.local` (configurable hostname) and `_bambu._tcp` for Bambu printer discovery |
| **Auto-resubscribe** | Tracks all client subscriptions; re-subscribes upstream on reconnect, with 3 s network timeouts and 5 -> 10 -> 20 -> 30 s backoff so a dead printer never stalls the web UI or downstream clients |
| **Dual-serial routing** | Subscriptions and publishes on `device/<gatewaySerial>/...` and `device/<printerSerial>/...` are both accepted and routed; wildcard topics (`#`, `+`) are supported |
| **Web UI** | Modern React/Vite interface (German, demo mode, live status rail, config validation) embedded in the firmware; LED reference and brightness slider on the Guide page |
| **Auto-update** | One-click firmware update from latest GitHub release, manual OTA upload and OTA status LED |
| **Fake printer mode** | When the real printer is unreachable the gateway stays online and answers Bambu Studio MQTT queries (`get_version`, `pushall`) on any `device/X/request` topic and sends printer identity on subscribe |
| **Status LED** | Onboard WS2812 RGB LED (GPIO48) shows boot, OTA, hotspot/setup, WiFi, printer, unreachable and ready states; brightness adjustable 0-100 % in the web UI (stored in EEPROM) |

---

## How It Works

Bambu Lab printers accept **3 simultaneous connections**. Once that limit is hit, new clients are rejected. This gateway connects as a **single client per service** and lets many local clients share those connections.

```text
--------------------      ----------------------------      -------------------
| Bambu Studio     |----->|                          |----->|                 |
| (TLS 8883)       |      |  ESP32-S3 LinkBuddy        |      |  Bambu Lab      |
| Knomi / Status   |      |  ----------------------  |      |  Printer        |
| MQTT Client 1..n |------|->| MqttBridge         |  |      |  -------------  |
| (TLS 8883 /      |      |  | 1883 plain +       |--|------|->| MQTT 8883 |  |
|  plain 1883)     |      |  | 8883 TLS (server)  |  |      |  |-----------|  |
|      ...         |      |  |--------------------|  |      |                 |
|------------------|      |  | SSDP / mDNS        |  |      |                 |
| Camera Client(s) |      |  | discovery          |  |      |                 |
| (6000)           |--+   |  |--------------------|  |      |  -------------  |
|------------------|  ----|->| Camera Proxy       |--|------|->| Camera    |  |
| FTP Client(s)    |------|->| FTPS Proxy         |--|------|->| FTPS 990  |  |
--------------------      ----------------------------      -------------------
```

> [!NOTE]
> **Printer sees:** 1 upstream MQTT connection (bridge) + 1 camera connection + 1 FTPS connection. All local MQTT clients (TLS on 8883 or plain on 1883) share the bridge's single upstream connection, and downstream TLS is terminated on the gateway.

---

## Hardware

### Bill of Materials

| Component | Notes | Buy |
| --- | --- | --- |
| **ESP32-S3 board** | Seeed Studio XIAO ESP32S3 (8 MB flash, 8 MB Octal PSRAM) or compatible ESP32-S3 board with 8 MB flash, PSRAM and WS2812 on GPIO48 | [Seeed Studio](https://www.seeedstudio.com/XIAO-ESP32S3-p-5627.html) |
| 5V power supply | USB-C (ESP32-S3) | — |

### Specifications

| | ESP32-S3 |
| --- | --- |
| MCU | Xtensa LX7 dual-core (240 MHz) |
| RAM | 512 KB SRAM + 8 MB PSRAM (large TLS buffers for upstream/downstream sessions are allocated in PSRAM) |
| Flash | 8 MB (QIO 80 MHz) |
| WiFi | 802.11 b/g/n, AP + Station simultaneous |
| Status LED | Onboard WS2812 RGB, data on GPIO48 (`GATEWAY_LED_PIN` in `src/config.h`) |

### LED Status Reference

The onboard LED is driven by the Adafruit NeoPixel library and dimmed via
`GATEWAY_LED_BRIGHTNESS_PCT` (`src/config.h`, default `20` %). Brightness can be
changed live in the web UI (**Anleitung -> Helligkeit der Status-LED**, 0-100 %);
it is stored in EEPROM (`GatewayConfig.ledBrightness`), exposed as
`led.brightness` in `/api/config` and applied immediately via
`PUT /api/config/led` without a reboot. On boards where the WS2812 is on a
different pin (or not present), adjust `GATEWAY_LED_PIN` / `GATEWAY_LED_COUNT`.

| Color & pattern | Meaning |
| ----------------- | --------- |
| Orange, solid | Starting up (boot) |
| White, fast blink (150 ms) | Firmware update (OTA) running |
| Blue, breathing | Hotspot/setup mode - no home WiFi configured |
| Amber, slow blink (500 ms) | Home WiFi configured, connecting |
| Cyan, solid | WiFi connected, printer not configured yet |
| Blue, fast blink (120 ms) | WiFi up, MQTT connecting to printer |
| Violet, slow blink (500 ms) | Printer unreachable - fake-printer mode active |
| Green, solid | Everything connected and working |

---

## Software

### Required Libraries (PlatformIO)

| Library | Version | Purpose |
| --- | --- | --- |
| `PubSubClient` | ^2.8 | Upstream MQTT connection to printer |
| `ArduinoJson` | ^7.4 | JSON parsing |
| `Adafruit NeoPixel` | ^1.12 | Onboard WS2812 status LED |

**Framework:** `espressif32@8.0.0` with `framework = espidf, arduino` — Arduino core 3.3.12 runs as an ESP-IDF 5.5.5 component, so lwIP/mbedTLS are rebuilt from ESP-IDF source with the project's `sdkconfig.defaults` instead of using the prebuilt Arduino core's fixed 16-socket limit.

**ESP32-S3 built-in:** `WiFi`, `WebServer`, `ESPmDNS`, `HTTPClient`, `WiFiClientSecure`, `Update` (OTA via web UI / GitHub; ArduinoOTA is disabled to keep a UDP socket free for the FTPS/camera socket budget)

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

# 2. Build the firmware:
#    PlatformIO espressif32@8.0.0, Arduino core 3.3.12 as ESP-IDF 5.5.5 component,
#    project sdkconfig.defaults (40 lwIP sockets) and partitions.csv (8 MB layout).
#    The first mixed build compiles the ESP-IDF components and takes several minutes.
pio run -e esp32-s3

# 3. Flash ESP32-S3 (XIAO ESP32-S3; use your serial port, e.g. COM12 or /dev/ttyACM0)
pio run -e esp32-s3 -t upload --upload-port /dev/ttyACM0

# Monitor UART0 / CH343 serial output
pio device monitor -b 115200
```

> If you are switching from the old Arduino-only build, remove the stale build
> directory once (`Remove-Item -Recurse -Force .pio/build/esp32-s3` on Windows or
> `rm -rf .pio/build/esp32-s3`) before running `pio run`.

The mixed build generates `sdkconfig.esp32-s3`, `managed_components/` and
`dependencies.lock` locally for the ESP-IDF component manager; these are
ignored by git. `CMakeLists.txt` and `src/CMakeLists.txt` are project files
(the latter only compiles `.c`/`.cpp`, ignoring macOS AppleDouble files).

For release builds the workflow patches `firmware.bin` to QIO flash mode with
`scripts/fix_qio.py`. After the first USB flash, updates can be installed from
the **Firmware** page (GitHub release or manual `.bin` upload / OTA).

### Board Settings (`platformio.ini`)

| Setting | ESP32-S3 |
| --- | --- |
| Platform | `espressif32@8.0.0` |
| Board | `xiao_esp32s3_gateway` — custom board JSON in `boards/xiao_esp32s3_gateway.json` based on Seeed XIAO ESP32S3 with UART0/CH343 logging (`ARDUINO_USB_CDC_ON_BOOT=0`) |
| Flash Mode | `qio`, 8 MB |
| Framework | `espidf, arduino` — Arduino core 3.3.12 as ESP-IDF 5.5.5 component |
| Partition table | `partitions.csv` — identical 8 MB layout to the earlier build (NVS/EEPROM stays intact) |
| SDK config | `sdkconfig.defaults` — 8 MB QIO flash, 240 MHz, Octal PSRAM, `CONFIG_ARDUINO_VARIANT="XIAO_ESP32S3"`, loop stack 24576, mbedTLS PSK modes, `CONFIG_LWIP_MAX_SOCKETS=40` (plus TCP/UDP PCB limits 64/32/32/16) |
| Monitor Speed | 115200 |
| Serial / USB CDC | UART logging via CH343 at 115200 baud (`ARDUINO_USB_CDC_ON_BOOT=0` in the custom board JSON) |

---

## Configuration

Configuration is stored in EEPROM (512 bytes, magic `0x45`) and managed through the **web UI** (`http://192.168.4.1` in hotspot mode or `http://bambutagger-linkbuddy.local` in station mode). Existing configs from older builds are migrated automatically (hostname defaults to `bambutagger-linkbuddy`).  
Compile-time defaults live in `src/config.h` — they take effect after a magic-number change or EEPROM reset.
Changing the EEPROM layout (magic number) clears saved settings; re-enter them via the web UI after flashing.

### Web UI

| Page | Hash route | Description |
| --- | --- | --- |
| Übersicht | `#/` | Live status, connected MQTT/camera/FTPS clients, service ports and connection data with copy buttons |
| Drucker | `#/printer` | Printer host (IP/hostname validation), access code, serial number, model dropdown (P1S, P1P, P2S, X1C, X1E, A1, A1 Mini, A2L), configurable discovery name (default `BambuTagger`) |
| Netzwerk | `#/network` | WLAN scan, station SSID/password (empty = hotspot only), network hostname (default `bambutagger-linkbuddy`) |
| Anleitung | `#/guide` | Step-by-step Bambu Studio / OrcaSlicer setup, certificate installer download, connection parameters, troubleshooting, LED color/pattern reference and brightness slider |
| Firmware | `#/firmware` | GitHub release check + one-click update, manual OTA `.bin` upload, system log, reboot, factory reset |

The sidebar also offers **Gerät verbinden** to point the hosted/demo UI at a
gateway on the network, and `?demo=1` forces the browser demo mode.

#### HTTP API (excerpt)

| Method & path | Description |
| --- | --- |
| `GET /api/meta` | Device info (version, build, chip, MAC, memory) |
| `GET /api/status` | Live status (network, printer link, client counters, OTA state) |
| `GET /api/config` | Printer, network and LED config (`led.brightness` in %, secrets only as `?Set` flags) |
| `PUT /api/config/led` | Set LED brightness `{ "brightness": 0..100 }`; takes effect immediately, no reboot |
| `PUT /api/config/printer` | Save printer host/access code/serial/model/discovery name (reboots gateway when changed) |
| `PUT /api/config/wifi` | Save station SSID/password and/or hostname (reboots gateway) |
| `POST /api/wifi/scan` | Scan nearby WLANs |
| `GET /api/release` | Check latest GitHub release |
| `POST /api/update/github` | Download and flash the latest GitHub release |
| `POST /api/ota` | Manual firmware upload (multipart field `firmware`) |
| `GET /api/logs` | System log ring buffer (80 lines) |
| `POST /api/system/reboot` / `POST /api/system/reset` | Reboot / factory reset (`{ "confirm": "RESET" }`) |
| `GET /ca.pem` | LinkBuddy CA certificate (PEM) |
| `GET /trust-linkbuddy.cmd` | Windows helper (batch launcher) that installs the gateway CA into Bambu Studio/OrcaSlicer `printer.cer` with UAC elevation |
| `GET /trust-linkbuddy.ps1` | PowerShell version of the certificate installer (gateway IP pre-filled) |

Old HTML routes (`/setup`, `/config/settings`, `/config/wifi`, `/config/ota`) redirect to the new SPA routes.

### Compile-time Defaults (`src/config.h`)

| Setting | Default | Description |
| --- | --- | --- |
| `PRINTER_HOST_DFLT` | `""` | Printer hostname or IP |
| `PRINTER_CODE_DFLT` | `12345678` | Printer access code |
| `PRINTER_SERIAL_DFLT` | `22E8BJ5B0000000` | Real printer serial (upstream MQTT) |
| `PRINTER_MODEL_DFLT` | `P1S` | Printer model (used for discovery and Bambu Studio handshake); options: P1S, P1P, P2S, X1C, X1E, A1, A1 Mini, A2L |
| `GATEWAY_HOSTNAME_DFLT` | `bambutagger-linkbuddy` | Default network name (mDNS / DHCP / OTA), editable in the web UI |
| `GATEWAY_DISCOVERY_NAME_DFLT` | `BambuTagger` | Default printer name for SSDP/mDNS discovery, editable in the web UI (`PUT /api/config/printer` field `discoveryName`) |
| `GATEWAY_AP_SSID` | `BambuTagger-LinkBuddy` | LinkBuddy WiFi name |
| `GATEWAY_AP_PASS` | `987654321` | LinkBuddy hotspot password (WPA2) |
| `GATEWAY_LED_PIN` | `48` | Onboard WS2812 data pin |
| `GATEWAY_LED_COUNT` | `1` | Number of WS2812 LEDs |
| `GATEWAY_LED_BRIGHTNESS_PCT` | `20` | Default LED brightness in % (0-100); runtime value is stored in EEPROM and editable in the web UI |
| `MAX_MQTT_CLIENTS` | `10` | Max simultaneous local MQTT client slots (40 lwIP sockets configured; web UI/FTPS/camera keep headroom) |
| `TLS_MIN_FREE_HEAP` | `80000` | Minimum free internal heap (bytes) before a new TLS client is admitted (safety margin; large TLS buffers live in PSRAM) |
| `MQTT_BUFFER_SIZE` | `20480` | Upstream MQTT packet buffer (bytes); downstream packets larger than this are rejected |
| `MAX_TCP_CLIENTS` | `8` | Max simultaneous camera/FTPS proxy clients per service |

---

## Client Connection

### MQTT

The gateway provides two downstream MQTT endpoints that share the same bridge:

| Parameter | Port 1883 (plain TCP) | Port 8883 (TLS) |
| --- | --- | --- |
| Broker / Host | LinkBuddy IP (`192.168.4.1` or STA IP) | Same |
| Port | `1883` - plain TCP | `8883` - TLS terminated by the gateway |
| TLS | **Not encrypted** - local-only, trusted network | LinkBuddy presents its generated Bambu-style certificate chain; CA at `http://<gateway>/ca.pem` |
| Username / Password | none required | `bblp` / printer access code (as sent by Bambu clients) |
| How it works | MqttBridge multiplexes one upstream connection across local clients. Both `device/<gatewaySerial>/...` and `device/<printerSerial>/...` topic prefixes are accepted and routed. | Same bridge with per-client TLS sessions. Large TLS buffers are allocated in PSRAM, so up to 10 clients can connect via TLS (subject to the `TLS_MIN_FREE_HEAP` safety guard). |
| Best for | Local tools / monitoring (cheap, no TLS memory overhead) | Bambu Studio / OrcaSlicer, BambuTagger-Knomi, BambuTagger-GlowBuddy and other Bambu LAN clients |

A client may keep the real printer serial from its existing configuration or use
the gateway serial obtained from SSDP/mDNS discovery - both work. The upstream
printer connection is authenticated with the configured access code; the
gateway does not reject downstream credentials. If the printer is unreachable,
the bridge stays online and serves fake-printer responses (`get_version`,
`pushall`) and the status LED blinks violet.

### Camera

| Parameter | LinkBuddy Value |
| --- | --- |
| Host | `192.168.4.1` |
| Port | `6000` |
| Protocol | Raw TCP stream (forwarded from printer) |

### FTPS

| Parameter | LinkBuddy Value |
| --- | --- |
| Host | LinkBuddy IP (`192.168.4.1` or STA IP) |
| Port | `990` |
| Protocol | TLS-aware FTPS proxy (control channel + passive data channel) |

The FTPS passive data channel is negotiated inside the encrypted control
channel and points at an ephemeral port on the printer, so a raw TCP forwarder
cannot reach it. `FtpsProxy` terminates the client-side TLS control connection
with the gateway certificate, connects to the printer on port 990, relays the
FTP control lines, rewrites `227`/`229` PASV/EPSV replies to advertise the
gateway itself on port 990, and proxies the resulting data connection to the
printer's negotiated data port using TLS session resumption (required by
vsftpd). Clients such as **BambuTagger-Knomi** can therefore keep their printer
host pointing at the gateway and load job thumbnails and the live camera
without any direct connection to the printer (no separate Vorschau-IP needed).

Only one FTPS control session is supported at a time. During a data transfer the
gateway briefly pauses the MQTT listeners (1883/8883) to free lwIP socket slots;
existing MQTT client connections remain active. ArduinoOTA is disabled for the
same socket-budget reason - firmware updates use the web UI or GitHub OTA.
---

## Project Structure

```text
BambuTagger-LinkBuddy/
├── platformio.ini                 # Build configuration (espressif32@8.0.0, espidf + arduino)
├── sdkconfig.defaults             # ESP-IDF config: 40 lwIP sockets, PSRAM, PSK, etc.
├── partitions.csv                 # 8 MB flash layout (same NVS/EEPROM offsets as before)
├── CMakeLists.txt                 # ESP-IDF project entry (mixed framework)
├── boards/
│   └── xiao_esp32s3_gateway.json  # Custom XIAO ESP32S3 board (UART0/CH343 logging)
├── scripts/
│   ├── embed_web.py               # Embeds web/dist gzip-compressed into src/web_assets.*
│   ├── version.py                 # Injects firmware version before builds
│   └── fix_qio.py                 # Patches release firmware.bin to QIO flash mode
├── web/                           # React + TypeScript + Vite web UI
│   └── src/pages/                 # Übersicht, Drucker, Netzwerk, Anleitung, Firmware
└── src/
    ├── CMakeLists.txt             # Project component (C/C++ sources only, excludes ._*)
    ├── config.h                   # Printer credentials, WiFi, hostname, port limits
    ├── main.cpp                   # Entry point, WiFi setup, LED, bridge init, mDNS
    ├── logbuf.h                   # Ring buffer for the web system log
    ├── mqtt_bridge.h/.cpp         # MQTT multiplexer (upstream + downstream + fake printer)
    ├── tcp_proxy.h/.cpp           # Generic TCP forwarder (camera)
    ├── ftps_proxy.h/.cpp          # TLS-aware FTPS proxy (control + PASV data channel)
    ├── tls_client.h/.cpp          # TLS server client, PSRAM mbedTLS allocator
    ├── certgen.h/.cpp             # Bambu-style certificate generation
    ├── mbedtls_compat.h           # mbedTLS internal struct compatibility header
    ├── web_assets.h/.cpp          # Generated by scripts/embed_web.py
    └── ui/
        └── webconfig.h            # JSON API, OTA, SPA/captive serving, EEPROM config
```

---

## Protocol Details: MQTT Bridge & TCP Proxies

### 1. MqttBridge (ports 1883 plain and 8883 TLS)

A multiplexing MQTT bridge for local tools and Bambu clients. It:

1. **Connects upstream** to the printer's MQTT broker (port 8883) over **TLS** (`WiFiClientSecure` with `setInsecure()`) as a single client using `PubSubClient`. Upstream timeouts are 3 s (TLS) / 4 s (socket) and reconnect backoff grows 5 -> 10 -> 20 -> 30 s, so an offline printer cannot stall the web UI or downstream clients.
2. **Listens locally** on port 1883 (plain TCP) and port 8883 (TLS server using one shared config/certificate/key/DRBG across clients to save ~10 KB heap per connection).
3. **Parses incoming MQTT packets** (CONNECT, SUBSCRIBE, UNSUBSCRIBE, PUBLISH, PINGREQ, DISCONNECT) and responds with ConnAck, SubAck, UnsubAck and PingResp. It never calls `WiFiClient::flush()` on TLS sockets: in the Arduino ESP32 core that discards unread RX data and desynchronises TLS record sequence numbers (the former `-0x7180 MAC verification failed` issue).
4. **Tracks subscriptions** per local client, including wildcard topics (`#`, `+`).
5. **Routes upstream messages** - matches every local client subscription and forwards the payload. Upstream `device/<printerSerial>/...` topics are delivered to subscriptions using either the gateway serial or the printer serial, using the serial form the client subscribed to.
6. **Translates downstream publishes** - payloads published by clients are forwarded to `device/<printerSerial>/request` on the upstream connection. In fake-printer mode (upstream down) the bridge synthesises `get_version` and `pushall` responses locally.
7. **Manages upstream subscriptions** - subscribes/unsubscribes on the printer connection based on aggregated local demand; only unsubscribes when no local client still wants a topic; re-subscribes all active client topics after an upstream reconnect.
8. **Protects the gateway** - large mbedTLS allocations (TLS input/output record buffers) are routed to PSRAM via `mbedtls_platform_set_calloc_free`; new TLS sessions are rejected if free internal heap drops below `TLS_MIN_FREE_HEAP` (80 KB safety margin), malformed/oversized downstream packets are dropped, and a WiFi watchdog reassociates if the station link becomes unhealthy.

#### Upstream MQTT

| Parameter | Value |
| --- | --- |
| Port | 8883 (TLS) |
| Username | `bblp` |
| Password | Printer access code |
| Subscribe | `device/<SERIAL>/report` (plus extra `status`, `info`, `telemetry`, `push` topics and all downstream client topics) |
| Publish | `device/<SERIAL>/request` |
| Will topic | `device/<SERIAL>/status` |
| Will payload | `offline` (retained) |

### 2. Camera proxy and FTPS TLS proxy

`TcpProxy` handles the camera (local port 6000 -> printer 6000): it opens a
single upstream TCP connection lazily when the first local client connects,
forwards bytes unchanged bidirectionally, and releases it when the last local
client disconnects (2 s connect timeout).

`FtpsProxy` handles port 990. Because the FTPS passive data channel is
negotiated inside the encrypted control channel, a raw TCP forwarder cannot
reach it. The gateway terminates the client TLS control connection, connects
to the printer on port 990, rewrites `227`/`229` PASV/EPSV replies to advertise
the gateway itself on port 990, and when the client opens the data connection
it connects to the printer's negotiated data port with TLS session resumption
(required by vsftpd) and relays the data stream. The plain MQTT listener on
1883 is paused for the duration of a data transfer to keep the lwIP socket
budget free for the FTPS data connection.

---

## Certificates

Port 8883 is a **TLS server terminated on the gateway**. On first boot the
gateway generates a self-signed Bambu-style certificate chain (CA + device
certificate with the gateway serial as CN, IP/localhost SANs and the custom
Bambu X.509 OIDs), stores it in NVS (`mqttg40`) and reuses it across reboots
(including after the station IP changes - the certificate carries the IP at
generation time). The CA PEM is available at `http://<gateway>/ca.pem`.

Bambu Studio and OrcaSlicer verify the printer TLS certificate against their
trust store (`resources/cert/printer.cer` in the installation directory). Add
the gateway CA from `http://<gateway>/ca.pem` once using
`tools/trust-linkbuddy.ps1` (Windows) or `tools/trust-linkbuddy.sh` (macOS/Qt
style paths), then restart the slicer. Without this step the slicer reports
`Connect ... failed! [SN:<gateway-serial>, code=-1]`. BambuTagger-Knomi and
Status do not verify the certificate and connect without importing anything. The
gateway's own upstream connection to the printer uses `setInsecure()` because
LAN printers present a BBL-signed certificate that is not in the ESP32 trust
store.

The camera proxy (6000) is a raw TCP forwarder. Port 990 is handled by the
TLS-aware FTPS proxy described above; it presents the gateway certificate to
clients (Knomi uses VERIFY_NONE) and uses `setInsecure`-style verification for
the printer.

---

## Troubleshooting

| Symptom | Fix |
| --- | --- |
| LinkBuddy AP not visible | Check `GATEWAY_AP_SSID` is set; verify ESP powers on (serial monitor on the CH343 UART at 115200, 8N1); a station link loss restarts the AP automatically |
| MQTT clients can't connect | Use the gateway IP with port `1883` (plain) or `8883` (TLS), not the printer IP. All 10 slots are available to TLS clients (large TLS buffers use PSRAM); a new client is rejected if all 10 slots are occupied or free internal heap is below `TLS_MIN_FREE_HEAP` (80 KB) |
| Clients connect but show no temperatures / stay on "connecting" | Make sure they subscribe to `device/<gatewaySerial>/report` or `device/<printerSerial>/report` (both are routed) and that the gateway upstream is connected (web UI status `printerLink: connected`, LED green). Knomi/Bambu clients request a full state with a `pushall` publish, which the bridge forwards upstream |
| Upstream MQTT fails | Verify `PRINTER_HOST`, `PRINTER_ACCESS_CODE`, `PRINTER_SERIAL`; printer must be on the same network. Reconnect backoff is 5 -> 10 -> 20 -> 30 s; LED violet slow blink means the printer is unreachable and fake-printer mode is active |
| LinkBuddy unreachable / WiFi dropped | The WiFi watchdog reassociates when the link is unhealthy (RSSI < -92 dBm or no IP) and restarts the hotspot if station mode is lost; check serial logs for `WiFi:` messages and RSSI |
| Camera stream not working | Some printers use different camera ports; check your printer model's port and update `CAM_PRINTER_PORT` |
| FTPS not working | Ensure the printer exposes FTPS on port 990 and the access code is valid. The gateway terminates client TLS and proxies control + PASV data on port 990; only one control session is supported at a time and MQTT listeners pause briefly during a data transfer. If the printer link is unreachable or heap is critically low, retry after checking the logs |
| `DNS Failed for ...` in serial | ESP32-S3 doesn't resolve `.local` mDNS names via normal DNS - the gateway handles this via `MDNS.queryHost()` when the configured printer host ends in `.local` |
| Status LED dark / wrong color | Check `GATEWAY_LED_PIN` matches the board's onboard WS2812 (default GPIO48) and brightness is > 0 % in the web UI (Anleitung -> Helligkeit der Status-LED). White fast blink = OTA, blue breathing = hotspot/setup, amber slow = WiFi connecting, cyan = no printer configured, blue fast = MQTT connecting, violet slow = printer unreachable/fake mode, green = all good |
| Bambu Studio can't connect | Point LAN mode at the gateway's IP on port 8883 with the printer access code. First import the gateway CA from `http://<gateway>/ca.pem` into the slicer's `resources/cert/printer.cer` (`tools\trust-linkbuddy.ps1 -LinkBuddyIp <ip>` on Windows as Administrator, `-AllSlicers` for OrcaSlicer) and restart Bambu Studio - otherwise Studio fails with `code=-1`. Set the printer model/serial on the Printer page first, and check that the gateway upstream is green |

---

## Limitations

- **Concurrent MQTT clients**: up to 10 client slots total (TLS on 8883 and plain MQTT on 1883 share them). Large mbedTLS allocations (the ~16 KB TLS input/output buffers) are routed to PSRAM via `mbedtls_platform_set_calloc_free`. The gateway builds Arduino as an ESP-IDF component with `sdkconfig.defaults` (`CONFIG_LWIP_MAX_SOCKETS=40`), lifting the prebuilt Arduino core's 16-socket cap. New TLS clients are still rejected if free internal heap is below `TLS_MIN_FREE_HEAP` (80 KB) as a safety margin.
- **FTPS / Camera**: camera (6000) is a raw TCP forwarder; FTPS (990) is terminated and proxied by the gateway including its passive data channel. Only one FTPS control session is supported at a time. FTPS data transfers temporarily pause the plain 1883 listener to keep lwIP sockets free (ArduinoOTA is disabled for the same reason).
- **Security**: Local MQTT on port 1883 is plain TCP (no TLS) - use only on trusted networks. Port 8883 uses a gateway-generated self-signed certificate (CA at `/ca.pem`); upstream printer verification uses `setInsecure()` because LAN printer certificates are not in the ESP32 trust store.
- **mDNS resolution**: ESP32-S3's `WiFi.hostByName()` does not resolve `.local` mDNS names. The gateway uses `MDNS.queryHost()` once station WiFi is up - resolution takes ~3 seconds per attempt.
- **Fake printer mode** provides static placeholder values (`IDLE`, 25 °C) and is not a full printer emulator.

---

## License & Disclaimer

This project is licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)** — see [LICENSE](LICENSE).

Independent community project — not affiliated with or endorsed by Bambu Lab. Bambu Lab and associated marks are trademarks of their respective owners. Use at your own risk; no warranty is provided.

---

## Credits & References

- [Bambu-Research-Group](https://github.com/Bambu-Research-Group)
- MQTT client: [PubSubClient](https://github.com/knolleary/pubsubclient)
- PlatformIO: [https://platformio.org](https://platformio.org)

---

Built with ♥ for the 3D-printing community · [bambutagger.de](https://www.bambutagger.de) · [Support on Ko-fi](https://ko-fi.com/bambutagger)
