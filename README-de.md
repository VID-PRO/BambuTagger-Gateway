<p align="center">
  <img src="Logo/klein.png" alt="BambuTagger" width="220">
</p>

<h1 align="center">BambuTagger-LinkBuddy</h1>

<p align="center">
  <strong>Multi-Client-MQTT-, Kamera- und FTPS-Bridge für Bambu Lab Drucker</strong><br>
  Das 3-Verbindungen-Limit mit einem ESP32-S3 durchbrechen · eingebettete React/Vite-Weboberfläche · WS2812-Status-LED
</p>

<p align="center">
  <a href="https://www.bambutagger.de"><img alt="BambuTagger" src="https://img.shields.io/badge/BambuTagger-Project-00C64D?style=flat-square"></a>
  <img alt="Plattform" src="https://img.shields.io/badge/Platform-ESP32--S3-2D2D2D?style=flat-square">
  <img alt="Framework" src="https://img.shields.io/badge/Framework-ESP--IDF_5.5_%2B_Arduino_3.3-2D2D2D?style=flat-square">
  <img alt="Weboberfläche" src="https://img.shields.io/badge/Web_UI-React_%2B_Vite-61DAFB?style=flat-square">
  <a href="LICENSE"><img alt="Lizenz" src="https://img.shields.io/badge/License-AGPL--3.0-blue?style=flat-square"></a>
  <a href="https://ko-fi.com/bambutagger"><img alt="Ko-fi" src="https://img.shields.io/badge/Ko--fi-Support-FF5E5B?style=flat-square&logo=ko-fi&logoColor=white"></a>
</p>

<p align="center">
  <a href="docs/screenshots/overview.png"><img src="docs/screenshots/overview.png" alt="BambuTagger-LinkBuddy Übersicht mit verbundenen Clients, Dienstports und Live-Statusleiste" width="760"></a><br>
  <sub><b>Weboberfläche · Übersicht</b> — Live-LinkBuddy-Status, verbundene Clients, Dienstports und funktionierende Statusleiste (Demo-Modus).</sub>
</p>

[English](README.md) | **Deutsch**

> [!NOTE]
> Unabhängiges Community-Projekt — nicht mit Bambu Lab verbunden und nicht von Bambu Lab unterstützt. Der gesamte Datenverkehr bleibt in Ihrem lokalen Netzwerk.

---

## Screenshots

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/printer.png"><img src="docs/screenshots/printer.png" alt="Druckerkonfiguration mit Host, Seriennummer, Zugangscode und Modell" width="380"></a><br>
      <sub><b>Drucker</b> — Host, Seriennummer, Zugangscode und Modellauswahl</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/network.png"><img src="docs/screenshots/network.png" alt="Netzwerkeinstellungen mit WLAN-Scan, Station-Modus und Hotspot-Optionen" width="380"></a><br>
      <sub><b>Netzwerk &amp; Hotspot</b> — WLAN-Scan, Station-Modus, Hostname und Hotspot-Optionen</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/guide.png"><img src="docs/screenshots/guide.png" alt="Schritt-für-Schritt-Einrichtungsanleitung für Bambu Studio und OrcaSlicer" width="380"></a><br>
      <sub><b>Einrichtungsanleitung</b> — Verbindungsschritte für Bambu Studio / OrcaSlicer und Fehlerbehebung</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/firmware.png"><img src="docs/screenshots/firmware.png" alt="Firmware-Seite mit GitHub-Release-Update, manuellem OTA-Upload und Systemprotokoll" width="380"></a><br>
      <sub><b>Firmware, OTA &amp; Protokolle</b> — GitHub-Release-Update, manueller OTA-Upload, Protokolle und Werksreset</sub>
    </td>
  </tr>
</table>

Die Screenshots stammen aus dem integrierten Demo-Modus (`?demo=1`) der eingebetteten Weboberfläche.

---

## Schnellstart

### 1. LinkBuddy flashen

```bash
# Install PlatformIO
pip install platformio

# Build and flash
pio run -e esp32-s3 -t upload --upload-port /dev/ttyACM0
```

### 2. Mit dem LinkBuddy verbinden

Nach dem Start erstellt das LinkBuddy ein WLAN namens **`BambuTagger-LinkBuddy`** (Passwort **`987654321`**). Verbinden Sie Ihren Computer oder Ihr Smartphone damit und öffnen Sie anschließend **http://192.168.4.1** in einem Browser.

### 3. Druckereinstellungen konfigurieren

Gehen Sie in der Weboberfläche auf die Seite **Drucker** und geben Sie ein:

- **Hostname / IP** — die LAN-IP-Adresse Ihres Druckers
- **Access Code** — 8-stelliger Code von der Seite Einstellungen → Netzwerk Ihres Druckers
- **Serial Number** — zu finden unter Einstellungen → Allgemein → Geräteinformationen
- **Printer Model** — Ihr Druckermodell (P1S, X1C, A1 usw.)

Klicken Sie auf **Save & Reboot**. Prüfen Sie nach dem Neustart das Dashboard — **Printer Link** sollte "connected" anzeigen und die integrierte WS2812 des Gateways grün leuchten.

### 4. Bambu Studio einrichten

Öffnen Sie Bambu Studio -> Reiter **Prepare** -> klicken Sie auf das Druckersymbol -> **Add Printer**. Das LinkBuddy kündigt sich per SSDP und mDNS wie ein echter Bambu-Drucker an. Wählen Sie den **LAN**-Modus und geben Sie ein:

- **IP Address**: die IP des Gateways (auf dem Dashboard angezeigt)
- **Access Code**: der Zugangscode Ihres Druckers
- **Serial**: die erkannte LinkBuddy-Seriennummer oder Ihre vorhandene Drucker-Seriennummer verwenden - die Bridge akzeptiert beide in `device/<serial>/...`-Topics

Bambu Studio prüft das TLS-Zertifikat von LAN-Druckern gegen die mitgelieferte
`resources/cert/printer.cer`. Das LinkBuddy präsentiert eine eigene generierte
Zertifikatskette im Bambu-Stil, importieren Sie daher die LinkBuddy-CA
(`http://<gateway>/ca.pem`) einmalig:

- **Windows**: Öffnen Sie die LinkBuddy-Weboberfläche -> **Anleitung** -> *Zertifikat* -> **Windows-Skript herunterladen (.cmd)**, doppelklicken Sie auf die heruntergeladene Datei und bestätigen Sie die UAC-Abfrage. Alternativ führen Sie `powershell -ExecutionPolicy Bypass -File .\tools\trust-linkbuddy.ps1 -LinkBuddyIp <gateway-ip>` in einer PowerShell mit Administratorrechten aus (`-AllSlicers` nur für OrcaSlicer im Repo-Skript; der Web-Download aktualisiert beide automatisch).
- **macOS**: `./tools/trust-linkbuddy.sh <gateway-ip>`

Starten Sie Bambu Studio danach neu, damit `printer.cer` neu geladen wird.

Das LinkBuddy multiplexiert alle Clients über **eine** vorgelagerte MQTT/TLS-Verbindung zum Drucker. Nachgelagerte Clients können Port **8883** (TLS am LinkBuddy terminiert mit einem generierten Zertifikat im Bambu-Stil) oder Port **1883** (einfaches MQTT für lokale Tools) verwenden. Siehe `http://<gateway>/ca.pem` für das LinkBuddy-CA-Zertifikat.
> [!TIP]
> Ausführliche Schritte finden Sie auf der Seite **Anleitung** in der Weboberfläche.

---

## Funktionen

| Kategorie | Details |
| --- | --- |
| **MQTT-Multiplexer** | Eine vorgelagerte MQTT/TLS-Verbindung zum Drucker; lokale Clients können sie über **1883** (einfach) und **8883** (TLS am LinkBuddy terminiert) teilen. Bis zu 10 lokale Client-Slots. Große mbedTLS-Record-Puffer (~16 KB pro Richtung pro Sitzung) werden über einen Laufzeit-Allokator-Hook in PSRAM angelegt, sodass alle Slots für TLS-Clients genutzt werden können. lwIP wird aus dem ESP-IDF-Quellcode mit 40 Sockets neu gebaut (`CONFIG_LWIP_MAX_SOCKETS=40`), sodass das bisherige 16-Socket-Limit das LinkBuddy nicht mehr einschränkt. Eine Schutzabfrage verlangt dennoch `TLS_MIN_FREE_HEAP` (80 KB) freien internen Heap, bevor ein neuer TLS-Client zugelassen wird |
| **TLS-Terminierung** | Port 8883 terminiert TLS am LinkBuddy mit einer generierten selbstsignierten Zertifikatskette im Bambu-Stil (Seriennummer als CN, IP-SAN, Bambu-OIDs). CA-Zertifikat unter `/ca.pem`. Port 1883 ist einfaches TCP für vertrauenswürdige LAN-Tools |
| **Druckererkennung** | SSDP (UDP 2021 Multicast-NOTIFY alle 4 s + M-SEARCH-Antworten) und mDNS (`_bambu._tcp`) melden das LinkBuddy als Bambu-Drucker an. Modell-IDs entsprechen Bambu Studio: P2S `N7`, P1S `C12`, P1P `C11`, X1C `BL-P001`, X1E `C13`, A1 `N2S`, A1 Mini `N1`, A2L `N9`; der angekündigte Druckername ist in der Weboberfläche konfigurierbar (Standard `BambuTagger`) |
| **Kamera-Übertragung** | Einzelne vorgelagerte Verbindung zum Kamera-Stream des Druckers; sendet an alle verbundenen lokalen Clients (der Proxy verbindet sich träge, wenn ein lokaler Client vorhanden ist) |
| **FTPS-Proxy** | TLS-fähiger Proxy auf Port 990: terminiert Client-TLS, leitet FTP-Steuerbefehle an den Drucker weiter, schreibt PASV/EPSV-Antworten auf das LinkBuddy um und vermittelt den passiven Datenkanal (unter Fortsetzung der TLS-Sitzung der Druckersteuerung). Ermöglicht BambuTagger-Knomi das Laden von Auftragsvorschaubildern über das LinkBuddy ohne direkte Druckerverbindung |
| **WLAN-AP-Modus** | Erstellt den Access Point `BambuTagger-LinkBuddy` (WPA2, Standardpasswort `987654321`); startet automatisch neu, wenn die Station-Verbindung verloren geht |
| **Station-Modus** | Verbindet sich optional zusätzlich neben dem AP mit Ihrem bestehenden WLAN; automatische Wiederverbindung und ein Link-Watchdog verbindet erneut, wenn die Verbindung ungesund wird |
| **mDNS** | Weboberfläche/OTA unter `bambutagger-linkbuddy.local` (konfigurierbarer Hostname) und `_bambu._tcp` für die Bambu-Druckererkennung |
| **Auto-Resubscribe** | Verfolgt alle Client-Abonnements; abonniert bei Wiederverbindung upstream neu, mit 3-s-Netzwerk-Timeouts und Backoff 5 -> 10 -> 20 -> 30 s, damit ein nicht erreichbarer Drucker weder die Weboberfläche noch nachgelagerte Clients blockiert |
| **Dual-Serial-Routing** | Abonnements und Veröffentlichungen auf `device/<gatewaySerial>/...` und `device/<printerSerial>/...` werden beide akzeptiert und geroutet; Wildcard-Topics (`#`, `+`) werden unterstützt |
| **Weboberfläche** | Moderne React/Vite-Oberfläche (Deutsch, Demo-Modus, Live-Statusleiste, Konfigurationsvalidierung), eingebettet in die Firmware; LED-Referenz und Helligkeitsregler auf der Seite Anleitung |
| **Auto-Update** | Ein-Klick-Firmware-Update vom neuesten GitHub-Release, manueller OTA-Upload und OTA-Status-LED |
| **Fake-Drucker-Modus** | Wenn der echte Drucker nicht erreichbar ist, bleibt das LinkBuddy online und beantwortet Bambu-Studio-MQTT-Abfragen (`get_version`, `pushall`) auf jedem `device/X/request`-Topic und sendet die Druckeridentität beim Abonnieren |
| **Status-LED** | Integrierte WS2812-RGB-LED (GPIO48) zeigt Start, OTA, Hotspot/Einrichtung, WLAN, Drucker, nicht erreichbar und bereit an; Helligkeit in der Weboberfläche einstellbar 0-100 % (im EEPROM gespeichert) |

---

## Funktionsweise

Bambu-Lab-Drucker akzeptieren **3 gleichzeitige Verbindungen**. Ist dieses Limit erreicht, werden neue Clients abgewiesen. Dieses LinkBuddy verbindet sich als **einzelner Client pro Dienst** und lässt viele lokale Clients diese Verbindungen teilen.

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
> **Der Drucker sieht:** 1 vorgelagerte MQTT-Verbindung (Bridge) + 1 Kameraverbindung + 1 FTPS-Verbindung. Alle lokalen MQTT-Clients (TLS auf 8883 oder einfach auf 1883) teilen sich die einzelne vorgelagerte Verbindung der Bridge, und das nachgelagerte TLS wird am LinkBuddy terminiert.

---

## Hardware

### Stückliste

| Komponente | Hinweise | Kaufen |
| --- | --- | --- |
| **ESP32-S3-Platine** | Seeed Studio XIAO ESP32S3 (8 MB Flash, 8 MB Octal-PSRAM) oder kompatible ESP32-S3-Platine mit 8 MB Flash, PSRAM und WS2812 an GPIO48 | [Seeed Studio](https://www.seeedstudio.com/XIAO-ESP32S3-p-5627.html) |
| 5V-Netzteil | USB-C (ESP32-S3) | — |

### Technische Daten

| | ESP32-S3 |
| --- | --- |
| MCU | Xtensa LX7 Dual-Core (240 MHz) |
| RAM | 512 KB SRAM + 8 MB PSRAM (große TLS-Puffer für vorgelagerte/nachgelagerte Sitzungen werden in PSRAM angelegt) |
| Flash | 8 MB (QIO 80 MHz) |
| WLAN | 802.11 b/g/n, AP + Station gleichzeitig |
| Status-LED | Integrierte WS2812-RGB, Daten an GPIO48 (`GATEWAY_LED_PIN` in `src/config.h`) |

### Referenz LED-Status

Die integrierte LED wird von der Adafruit-NeoPixel-Bibliothek angesteuert und über
`GATEWAY_LED_BRIGHTNESS_PCT` (`src/config.h`, Standard `20` %) gedimmt. Die Helligkeit kann
live in der Weboberfläche geändert werden (**Anleitung -> Helligkeit der Status-LED**, 0-100 %);
sie wird im EEPROM gespeichert (`GatewayConfig.ledBrightness`), als
`led.brightness` in `/api/config` ausgegeben und sofort über
`PUT /api/config/led` ohne Neustart angewendet. Auf Platinen, bei denen die WS2812 an einem
anderen Pin liegt (oder nicht vorhanden ist), passen Sie `GATEWAY_LED_PIN` / `GATEWAY_LED_COUNT` an.

| Farbe & Muster | Bedeutung |
| ----------------- | --------- |
| Orange, dauerhaft | Start läuft (Boot) |
| Weiß, schnelles Blinken (150 ms) | Firmware-Update (OTA) läuft |
| Blau, atmend | Hotspot-/Einrichtungsmodus - kein Heim-WLAN konfiguriert |
| Bernstein, langsames Blinken (500 ms) | Heim-WLAN konfiguriert, Verbindung wird aufgebaut |
| Cyan, dauerhaft | WLAN verbunden, Drucker noch nicht konfiguriert |
| Blau, schnelles Blinken (120 ms) | WLAN aktiv, MQTT verbindet zum Drucker |
| Violett, langsames Blinken (500 ms) | Drucker nicht erreichbar - Fake-Drucker-Modus aktiv |
| Grün, dauerhaft | Alles verbunden und funktionsfähig |

---

## Software

### Erforderliche Bibliotheken (PlatformIO)

| Bibliothek | Version | Zweck |
| --- | --- | --- |
| `PubSubClient` | ^2.8 | Vorgelagerte MQTT-Verbindung zum Drucker |
| `ArduinoJson` | ^7.4 | JSON-Parsing |
| `Adafruit NeoPixel` | ^1.12 | Integrierte WS2812-Status-LED |

**Framework:** `espressif32@8.0.0` mit `framework = espidf, arduino` — Arduino Core 3.3.12 läuft als ESP-IDF-5.5.5-Komponente, sodass lwIP/mbedTLS aus dem ESP-IDF-Quellcode mit den `sdkconfig.defaults` des Projekts neu gebaut werden und nicht das feste 16-Socket-Limit des vorgebauten Arduino-Core gelten.

**ESP32-S3 integriert:** `WiFi`, `WebServer`, `ESPmDNS`, `HTTPClient`, `WiFiClientSecure`, `Update` (OTA über Weboberfläche / GitHub; ArduinoOTA ist deaktiviert, um einen UDP-Socket für das FTPS-/Kamera-Socket-Budget freizuhalten)

### Build

Die Weboberfläche (`web/`) ist eine React + TypeScript + Vite-App. Ihr Produktions-Build wird
gzip-komprimiert und durch `scripts/embed_web.py` in die Firmware eingebettet
(erzeugt `src/web_assets.h` / `src/web_assets.cpp`).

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

> Wenn Sie vom alten reinen Arduino-Build wechseln, entfernen Sie einmalig das
> veraltete Build-Verzeichnis (`Remove-Item -Recurse -Force .pio/build/esp32-s3` unter Windows oder
> `rm -rf .pio/build/esp32-s3`), bevor Sie `pio run` ausführen.

Der gemischte Build erzeugt lokal `sdkconfig.esp32-s3`, `managed_components/` und
`dependencies.lock` für den ESP-IDF-Komponentenmanager; diese werden
von Git ignoriert. `CMakeLists.txt` und `src/CMakeLists.txt` sind Projektdateien
(letztere kompiliert nur `.c`/`.cpp` und ignoriert macOS-AppleDouble-Dateien).

Für Release-Builds patcht der Workflow `firmware.bin` mit
`scripts/fix_qio.py` auf den QIO-Flash-Modus. Nach dem ersten USB-Flash können Updates über
die Seite **Firmware** installiert werden (GitHub-Release oder manueller `.bin`-Upload / OTA).

### Board-Einstellungen (`platformio.ini`)

| Einstellung | ESP32-S3 |
| --- | --- |
| Platform | `espressif32@8.0.0` |
| Board | `xiao_esp32s3_gateway` — eigene Board-JSON in `boards/xiao_esp32s3_gateway.json` auf Basis des Seeed XIAO ESP32S3 mit UART0/CH343-Logging (`ARDUINO_USB_CDC_ON_BOOT=0`) |
| Flash Mode | `qio`, 8 MB |
| Framework | `espidf, arduino` — Arduino Core 3.3.12 als ESP-IDF-5.5.5-Komponente |
| Partition table | `partitions.csv` — identisches 8-MB-Layout wie im früheren Build (NVS/EEPROM bleibt erhalten) |
| SDK config | `sdkconfig.defaults` — 8 MB QIO Flash, 240 MHz, Octal-PSRAM, `CONFIG_ARDUINO_VARIANT="XIAO_ESP32S3"`, Loop-Stack 24576, mbedTLS-PSK-Modi, `CONFIG_LWIP_MAX_SOCKETS=40` (plus TCP/UDP-PCB-Limits 64/32/32/16) |
| Monitor Speed | 115200 |
| Serial / USB CDC | UART-Logging über CH343 mit 115200 Baud (`ARDUINO_USB_CDC_ON_BOOT=0` in der eigenen Board-JSON) |

---

## Konfiguration

Die Konfiguration wird im EEPROM gespeichert (512 Bytes, Magic `0x45`) und über die **Weboberfläche** verwaltet (`http://192.168.4.1` im Hotspot-Modus oder `http://bambutagger-linkbuddy.local` im Station-Modus). Bestehende Konfigurationen älterer Builds werden automatisch migriert (Hostname standardmäßig `bambutagger-linkbuddy`).  
Compile-Zeit-Standardwerte liegen in `src/config.h` — sie greifen nach einer Änderung der Magic-Nummer oder einem EEPROM-Reset.
Eine Änderung des EEPROM-Layouts (Magic-Nummer) löscht gespeicherte Einstellungen; geben Sie sie nach dem Flashen in der Weboberfläche neu ein.

### Weboberfläche

| Seite | Hash-Route | Beschreibung |
| --- | --- | --- |
| Übersicht | `#/` | Live-Status, verbundene MQTT-/Kamera-/FTPS-Clients, Dienstports und Verbindungsdaten mit Kopierschaltflächen |
| Drucker | `#/printer` | Drucker-Host (IP/Hostname-Validierung), Zugangscode, Seriennummer, Modell-Dropdown (P1S, P1P, P2S, X1C, X1E, A1, A1 Mini, A2L), konfigurierbarer Erkennungsname (Standard `BambuTagger`) |
| Netzwerk | `#/network` | WLAN-Scan, Station-SSID/Passwort (leer = nur Hotspot), Netzwerk-Hostname (Standard `bambutagger-linkbuddy`) |
| Anleitung | `#/guide` | Schritt-für-Schritt-Einrichtung für Bambu Studio / OrcaSlicer, Download des Zertifikatsinstallers, Verbindungsparameter, Fehlerbehebung, LED-Farb-/Musterreferenz und Helligkeitsregler |
| Firmware | `#/firmware` | GitHub-Release-Prüfung + Ein-Klick-Update, manueller OTA-`.bin`-Upload, Systemprotokoll, Neustart, Werksreset |

Die Seitenleiste bietet außerdem **Gerät verbinden**, um die gehostete/Demo-Oberfläche auf ein
LinkBuddy im Netzwerk zu richten, und `?demo=1` erzwingt den Browser-Demo-Modus.

#### HTTP-API (Auszug)

| Methode & Pfad | Beschreibung |
| --- | --- |
| `GET /api/meta` | Geräteinformationen (Version, Build, Chip, MAC, Speicher) |
| `GET /api/status` | Live-Status (Netzwerk, Druckerlink, Client-Zähler, OTA-Status) |
| `GET /api/config` | Drucker-, Netzwerk- und LED-Konfiguration (`led.brightness` in %, Geheimnisse nur als `?Set`-Flags) |
| `PUT /api/config/led` | LED-Helligkeit setzen `{ "brightness": 0..100 }`; wirkt sofort, kein Neustart |
| `PUT /api/config/printer` | Drucker-Host/Zugangscode/Seriennummer/Modell/Erkennungsname speichern (startet das LinkBuddy bei Änderungen neu) |
| `PUT /api/config/wifi` | Station-SSID/Passwort und/oder Hostname speichern (startet das LinkBuddy neu) |
| `POST /api/wifi/scan` | Nahegelegene WLANs scannen |
| `GET /api/release` | Neuestes GitHub-Release prüfen |
| `POST /api/update/github` | Neuestes GitHub-Release herunterladen und flashen |
| `POST /api/ota` | Manueller Firmware-Upload (Multipart-Feld `firmware`) |
| `GET /api/logs` | Systemprotokoll-Ringpuffer (80 Zeilen) |
| `POST /api/system/reboot` / `POST /api/system/reset` | Neustart / Werksreset (`{ "confirm": "RESET" }`) |
| `GET /ca.pem` | LinkBuddy-CA-Zertifikat (PEM) |
| `GET /trust-linkbuddy.cmd` | Windows-Hilfsskript (Batch-Launcher), das die LinkBuddy-CA mit UAC-Erhöhung in Bambu Studio/OrcaSlicer `printer.cer` installiert |
| `GET /trust-linkbuddy.ps1` | PowerShell-Version des Zertifikatsinstallers (LinkBuddy-IP vorbefüllt) |

Alte HTML-Routen (`/setup`, `/config/settings`, `/config/wifi`, `/config/ota`) leiten auf die neuen SPA-Routen um.

### Compile-Zeit-Standardwerte (`src/config.h`)

| Einstellung | Standard | Beschreibung |
| --- | --- | --- |
| `PRINTER_HOST_DFLT` | `""` | Drucker-Hostname oder IP |
| `PRINTER_CODE_DFLT` | `12345678` | Drucker-Zugangscode |
| `PRINTER_SERIAL_DFLT` | `22E8BJ5B0000000` | Echte Drucker-Seriennummer (vorgelagertes MQTT) |
| `PRINTER_MODEL_DFLT` | `P1S` | Druckermodell (für Erkennung und Bambu-Studio-Handshake); Optionen: P1S, P1P, P2S, X1C, X1E, A1, A1 Mini, A2L |
| `GATEWAY_HOSTNAME_DFLT` | `bambutagger-linkbuddy` | Standard-Netzwerkname (mDNS / DHCP / OTA), in der Weboberfläche editierbar |
| `GATEWAY_DISCOVERY_NAME_DFLT` | `BambuTagger` | Standard-Druckername für SSDP/mDNS-Erkennung, in der Weboberfläche editierbar (`PUT /api/config/printer`-Feld `discoveryName`) |
| `GATEWAY_AP_SSID` | `BambuTagger-LinkBuddy` | WLAN-Name des Gateways |
| `GATEWAY_AP_PASS` | `987654321` | Hotspot-Passwort des Gateways (WPA2) |
| `GATEWAY_LED_PIN` | `48` | Datenpin der integrierten WS2812 |
| `GATEWAY_LED_COUNT` | `1` | Anzahl der WS2812-LEDs |
| `GATEWAY_LED_BRIGHTNESS_PCT` | `20` | Standard-LED-Helligkeit in % (0-100); der Laufzeitwert wird im EEPROM gespeichert und ist in der Weboberfläche editierbar |
| `MAX_MQTT_CLIENTS` | `10` | Maximale gleichzeitige lokale MQTT-Client-Slots (40 lwIP-Sockets konfiguriert; Weboberfläche/FTPS/Kamera behalten Reserve) |
| `TLS_MIN_FREE_HEAP` | `80000` | Mindestfreier interner Heap (Bytes), bevor ein neuer TLS-Client zugelassen wird (Sicherheitsmarge; große TLS-Puffer liegen in PSRAM) |
| `MQTT_BUFFER_SIZE` | `20480` | Vorgelagerter MQTT-Paketpuffer (Bytes); nachgelagerte Pakete, die größer sind, werden verworfen |
| `MAX_TCP_CLIENTS` | `8` | Maximale gleichzeitige Kamera-/FTPS-Proxy-Clients pro Dienst |

---

## Client-Verbindung

### MQTT

Das LinkBuddy bietet zwei nachgelagerte MQTT-Endpunkte, die sich dieselbe Bridge teilen:

| Parameter | Port 1883 (einfaches TCP) | Port 8883 (TLS) |
| --- | --- | --- |
| Broker / Host | LinkBuddy-IP (`192.168.4.1` oder STA-IP) | Gleich |
| Port | `1883` - einfaches TCP | `8883` - TLS am LinkBuddy terminiert |
| TLS | **Nicht verschlüsselt** - nur lokal, vertrauenswürdiges Netz | LinkBuddy präsentiert seine generierte Zertifikatskette im Bambu-Stil; CA unter `http://<gateway>/ca.pem` |
| Benutzername / Passwort | nicht erforderlich | `bblp` / Drucker-Zugangscode (wie von Bambu-Clients gesendet) |
| Funktionsweise | MqttBridge multiplext eine vorgelagerte Verbindung über lokale Clients. Sowohl `device/<gatewaySerial>/...`- als auch `device/<printerSerial>/...`-Topic-Präfixe werden akzeptiert und geroutet. | Gleiche Bridge mit TLS-Sitzungen pro Client. Große TLS-Puffer werden in PSRAM angelegt, sodass bis zu 10 Clients über TLS verbinden können (vorbehaltlich der `TLS_MIN_FREE_HEAP`-Sicherheitsabfrage). |
| Am besten für | Lokale Tools / Überwachung (günstig, kein TLS-Speicheraufwand) | Bambu Studio / OrcaSlicer, BambuTagger-Knomi, BambuTagger-GlowBuddy und andere Bambu-LAN-Clients |

Ein Client kann die echte Drucker-Seriennummer aus seiner bestehenden Konfiguration
beibehalten oder die per SSDP/mDNS-Erkennung ermittelte LinkBuddy-Seriennummer verwenden - beides
funktioniert. Die vorgelagerte Druckerverbindung wird mit dem konfigurierten Zugangscode
authentifiziert; das LinkBuddy weist nachgelagerte Zugangsdaten nicht zurück. Ist der Drucker nicht
erreichbar, bleibt die Bridge online und liefert Fake-Drucker-Antworten (`get_version`,
`pushall`), und die Status-LED blinkt violett.

### Kamera

| Parameter | LinkBuddy-Wert |
| --- | --- |
| Host | `192.168.4.1` |
| Port | `6000` |
| Protokoll | Roher TCP-Stream (vom Drucker weitergeleitet) |

### FTPS

| Parameter | LinkBuddy-Wert |
| --- | --- |
| Host | LinkBuddy-IP (`192.168.4.1` oder STA-IP) |
| Port | `990` |
| Protokoll | TLS-fähiger FTPS-Proxy (Steuerkanal + passiver Datenkanal) |

Der passive FTPS-Datenkanal wird innerhalb des verschlüsselten Steuerkanals ausgehandelt
und zeigt auf einen ephemeren Port des Druckers; ein roher TCP-Weiterleiter kann ihn daher
nicht erreichen. `FtpsProxy` terminiert die clientseitige TLS-Steuerverbindung mit dem
LinkBuddy-Zertifikat, verbindet sich mit Port 990 zum Drucker, leitet die FTP-Steuerzeilen
weiter, schreibt `227`/`229`-PASV/EPSV-Antworten um, sodass sie das LinkBuddy selbst auf
Port 990 ankündigen, und vermittelt die resultierende Datenverbindung zum ausgehandelten
Datenport des Druckers unter Verwendung von TLS-Sitzungswiederaufnahme (von vsftpd
vorausgesetzt). Clients wie **BambuTagger-Knomi** können daher ihren Drucker-Host auf das
LinkBuddy zeigen lassen und Auftragsvorschaubilder sowie die Live-Kamera laden, ohne eine
direkte Verbindung zum Drucker herzustellen (keine separate Vorschau-IP nötig).

Es wird immer nur eine FTPS-Steuersitzung unterstützt. Während einer Datenübertragung
pausiert das LinkBuddy kurzzeitig die MQTT-Listener (1883/8883), um lwIP-Socket-Slots
freizugeben; bestehende MQTT-Client-Verbindungen bleiben aktiv. ArduinoOTA ist aus
demselben Socket-Budget-Grund deaktiviert - Firmware-Updates erfolgen über die
Weboberfläche oder GitHub-OTA.

---

## Projektstruktur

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

## Protokolldetails: MQTT-Bridge & TCP-Proxys

### 1. MqttBridge (Ports 1883 einfach und 8883 TLS)

Eine multiplexende MQTT-Bridge für lokale Tools und Bambu-Clients. Sie:

1. **Verbindet sich vorgelagert** mit dem MQTT-Broker des Druckers (Port 8883) über **TLS** (`WiFiClientSecure` mit `setInsecure()`) als einzelner Client mit `PubSubClient`. Vorgelagerte Timeouts sind 3 s (TLS) / 4 s (Socket), und der Wiederverbindungs-Backoff wächst 5 -> 10 -> 20 -> 30 s, sodass ein Offline-Drucker weder die Weboberfläche noch nachgelagerte Clients blockieren kann.
2. **Lauscht lokal** auf Port 1883 (einfaches TCP) und Port 8883 (TLS-Server, der eine gemeinsame Konfiguration/Zertifikat/Schlüssel/DRBG über alle Clients nutzt, um ~10 KB Heap pro Verbindung zu sparen).
3. **Parst eingehende MQTT-Pakete** (CONNECT, SUBSCRIBE, UNSUBSCRIBE, PUBLISH, PINGREQ, DISCONNECT) und antwortet mit ConnAck, SubAck, UnsubAck und PingResp. Es ruft niemals `WiFiClient::flush()` auf TLS-Sockets auf: Im Arduino-ESP32-Core verwirft das ungelesene RX-Daten und bringt die TLS-Record-Sequenznummern aus dem Takt (das frühere Problem `-0x7180 MAC verification failed`).
4. **Verfolgt Abonnements** pro lokalem Client, einschließlich Wildcard-Topics (`#`, `+`).
5. **Routet vorgelagerte Nachrichten** - gleicht jedes lokale Client-Abonnement ab und leitet die Nutzlast weiter. Vorgelagerte `device/<printerSerial>/...`-Topics werden an Abonnements mit der LinkBuddy-Seriennummer oder der Drucker-Seriennummer zugestellt, und zwar in der Serial-Form, die der Client abonniert hat.
6. **Übersetzt nachgelagerte Veröffentlichungen** - von Clients veröffentlichte Nutzlasten werden auf der vorgelagerten Verbindung an `device/<printerSerial>/request` weitergeleitet. Im Fake-Drucker-Modus (Upstream getrennt) erzeugt die Bridge `get_version`- und `pushall`-Antworten lokal.
7. **Verwaltet vorgelagerte Abonnements** - abonniert/deabonniert auf der Druckerverbindung basierend auf dem aggregierten lokalen Bedarf; deabonniert nur, wenn kein lokaler Client ein Topic mehr möchte; abonniert nach einer vorgelagerten Wiederverbindung alle aktiven Client-Topics neu.
8. **Schützt das LinkBuddy** - große mbedTLS-Zuweisungen (TLS-Eingabe-/Ausgabe-Record-Puffer) werden über `mbedtls_platform_set_calloc_free` in PSRAM umgeleitet; neue TLS-Sitzungen werden abgewiesen, wenn der freie interne Heap unter `TLS_MIN_FREE_HEAP` (80 KB Sicherheitsmarge) fällt, fehlerhafte/übergroße nachgelagerte Pakete werden verworfen, und ein WLAN-Watchdog verbindet neu, wenn die Station-Verbindung ungesund wird.

#### Vorgelagertes MQTT

| Parameter | Wert |
| --- | --- |
| Port | 8883 (TLS) |
| Benutzername | `bblp` |
| Passwort | Drucker-Zugangscode |
| Abonnieren | `device/<SERIAL>/report` (plus zusätzliche `status`-, `info`-, `telemetry`-, `push`-Topics und alle nachgelagerten Client-Topics) |
| Veröffentlichen | `device/<SERIAL>/request` |
| Will-Topic | `device/<SERIAL>/status` |
| Will-Nutzlast | `offline` (retained) |

### 2. Kamera-Proxy und FTPS-TLS-Proxy

`TcpProxy` bearbeitet die Kamera (lokaler Port 6000 -> Drucker 6000): Es öffnet träge eine
einzelne vorgelagerte TCP-Verbindung, wenn sich der erste lokale Client verbindet,
leitet Bytes unverändert bidirektional weiter und gibt sie frei, wenn der letzte lokale
Client sich trennt (2 s Verbindungs-Timeout).

`FtpsProxy` bearbeitet Port 990. Da der passive FTPS-Datenkanal innerhalb des
verschlüsselten Steuerkanals ausgehandelt wird, kann ein roher TCP-Weiterleiter ihn nicht
erreichen. Das LinkBuddy terminiert die clientseitige TLS-Steuerverbindung, verbindet sich
mit Port 990 zum Drucker, schreibt `227`/`229`-PASV/EPSV-Antworten um, sodass sie das
LinkBuddy selbst auf Port 990 ankündigen, und wenn der Client die Datenverbindung öffnet,
verbindet es sich mit dem ausgehandelten Datenport des Druckers unter TLS-
Sitzungswiederaufnahme (von vsftpd vorausgesetzt) und leitet den Datenstrom weiter. Der
einfache MQTT-Listener auf 1883 wird für die Dauer einer Datenübertragung pausiert, um das
lwIP-Socket-Budget für die FTPS-Datenverbindung freizuhalten.

---

## Zertifikate

Port 8883 ist ein **am LinkBuddy terminierter TLS-Server**. Beim ersten Start erzeugt
das LinkBuddy eine selbstsignierte Zertifikatskette im Bambu-Stil (CA + Gerätezertifikat mit
der LinkBuddy-Seriennummer als CN, IP/localhost-SANs und die benutzerdefinierten
Bambu-X.509-OIDs), speichert sie im NVS (`mqttg40`) und verwendet sie über Neustarts
hinweg wieder (auch nach einer Änderung der Station-IP - das Zertifikat enthält die IP zum
Erzeugungszeitpunkt). Das CA-PEM ist unter `http://<gateway>/ca.pem` verfügbar.

Bambu Studio und OrcaSlicer prüfen das Drucker-TLS-Zertifikat gegen ihren
Trust Store (`resources/cert/printer.cer` im Installationsverzeichnis). Fügen Sie
die LinkBuddy-CA von `http://<gateway>/ca.pem` einmalig mit
`tools/trust-linkbuddy.ps1` (Windows) oder `tools/trust-linkbuddy.sh` (macOS/Qt-
Pfadstil) hinzu und starten Sie dann den Slicer neu. Ohne diesen Schritt meldet der Slicer
`Connect ... failed! [SN:<gateway-serial>, code=-1]`. BambuTagger-Knomi und
Status prüfen das Zertifikat nicht und verbinden sich ohne Import. Die
vorgelagerte Verbindung des Gateways zum Drucker verwendet `setInsecure()`, weil
LAN-Drucker ein BBL-signiertes Zertifikat präsentieren, das nicht im ESP32-Trust-
Store enthalten ist.

Der Kamera-Proxy (6000) ist ein roher TCP-Weiterleiter. Port 990 wird vom
oben beschriebenen TLS-fähigen FTPS-Proxy bearbeitet; er präsentiert den Clients das
LinkBuddy-Zertifikat (Knomi verwendet VERIFY_NONE) und nutzt eine `setInsecure`-artige Prüfung
für den Drucker.

---

## Fehlerbehebung

| Symptom | Lösung |
| --- | --- |
| LinkBuddy-AP nicht sichtbar | Prüfen, ob `GATEWAY_AP_SSID` gesetzt ist; prüfen, ob das ESP mit Strom versorgt ist (serieller Monitor am CH343-UART mit 115200, 8N1); ein Verlust der Station-Verbindung startet den AP automatisch neu |
| MQTT-Clients können nicht verbinden | Die LinkBuddy-IP mit Port `1883` (einfach) oder `8883` (TLS) verwenden, nicht die Drucker-IP. Alle 10 Slots stehen TLS-Clients zur Verfügung (große TLS-Puffer nutzen PSRAM); ein neuer Client wird abgewiesen, wenn alle 10 Slots belegt sind oder der freie interne Heap unter `TLS_MIN_FREE_HEAP` (80 KB) liegt |
| Clients verbinden, zeigen aber keine Temperaturen / bleiben auf "connecting" | Sicherstellen, dass sie `device/<gatewaySerial>/report` oder `device/<printerSerial>/report` abonnieren (beide werden geroutet) und dass der vorgelagerte LinkBuddy-Link verbunden ist (Weboberflächenstatus `printerLink: connected`, LED grün). Knomi/Bambu-Clients fordern einen vollständigen Zustand mit einer `pushall`-Veröffentlichung an, die die Bridge upstream weiterleitet |
| Vorgelagertes MQTT schlägt fehl | `PRINTER_HOST`, `PRINTER_ACCESS_CODE`, `PRINTER_SERIAL` prüfen; der Drucker muss im selben Netzwerk sein. Wiederverbindungs-Backoff ist 5 -> 10 -> 20 -> 30 s; violettes langsames Blinken der LED bedeutet, dass der Drucker nicht erreichbar ist und der Fake-Drucker-Modus aktiv ist |
| LinkBuddy nicht erreichbar / WLAN abgebrochen | Der WLAN-Watchdog verbindet neu, wenn die Verbindung ungesund ist (RSSI < -92 dBm oder keine IP) und startet den Hotspot neu, wenn der Station-Modus verloren geht; serielle Logs auf `WiFi:`-Meldungen und RSSI prüfen |
| Kamera-Stream funktioniert nicht | Manche Drucker verwenden andere Kameraports; den Port Ihres Druckermodells prüfen und `CAM_PRINTER_PORT` aktualisieren |
| FTPS funktioniert nicht | Sicherstellen, dass der Drucker FTPS auf Port 990 anbietet und der Zugangscode gültig ist. Das LinkBuddy terminiert Client-TLS und vermittelt Steuerung + PASV-Daten auf Port 990; es wird immer nur eine Steuersitzung unterstützt und MQTT-Listener pausieren während einer Datenübertragung kurz. Ist der Druckerlink nicht erreichbar oder der Heap kritisch niedrig, nach Prüfung der Logs erneut versuchen |
| `DNS Failed for ...` im Serial-Log | ESP32-S3 löst `.local`-mDNS-Namen nicht über normales DNS auf - das LinkBuddy behandelt dies über `MDNS.queryHost()`, wenn der konfigurierte Drucker-Host auf `.local` endet |
| Status-LED dunkel / falsche Farbe | Prüfen, ob `GATEWAY_LED_PIN` mit der integrierten WS2812 der Platine übereinstimmt (Standard GPIO48) und die Helligkeit in der Weboberfläche > 0 % ist (Anleitung -> Helligkeit der Status-LED). Weiß schnelles Blinken = OTA, blau atmend = Hotspot/Einrichtung, bernsteinfarben langsam = WLAN verbindet, cyan = kein Drucker konfiguriert, blau schnell = MQTT verbindet, violett langsam = Drucker nicht erreichbar/Fake-Modus, grün = alles in Ordnung |
| Bambu Studio kann nicht verbinden | LAN-Modus auf die LinkBuddy-IP auf Port 8883 mit dem Drucker-Zugangscode zeigen lassen. Zuerst die LinkBuddy-CA von `http://<gateway>/ca.pem` in `resources/cert/printer.cer` des Slicers importieren (`tools\trust-linkbuddy.ps1 -LinkBuddyIp <ip>` unter Windows als Administrator, `-AllSlicers` für OrcaSlicer) und Bambu Studio neu starten - sonst schlägt Studio mit `code=-1` fehl. Zuerst Druckermodell/-seriennummer auf der Seite Drucker einstellen und prüfen, dass der vorgelagerte LinkBuddy-Link grün ist |

---

## Einschränkungen

- **Gleichzeitige MQTT-Clients**: bis zu 10 Client-Slots insgesamt (TLS auf 8883 und einfaches MQTT auf 1883 teilen sie sich). Große mbedTLS-Zuweisungen (die ~16 KB großen TLS-Eingabe-/Ausgabe-Puffer) werden über `mbedtls_platform_set_calloc_free` in PSRAM umgeleitet. Das LinkBuddy baut Arduino als ESP-IDF-Komponente mit `sdkconfig.defaults` (`CONFIG_LWIP_MAX_SOCKETS=40`) und hebt damit das 16-Socket-Limit des vorgebauten Arduino-Core auf. Neue TLS-Clients werden weiterhin abgewiesen, wenn der freie interne Heap unter `TLS_MIN_FREE_HEAP` (80 KB) als Sicherheitsmarge liegt.
- **FTPS / Kamera**: Kamera (6000) ist ein roher TCP-Weiterleiter; FTPS (990) wird vom LinkBuddy terminiert und vermittelt, einschließlich seines passiven Datenkanals. Es wird immer nur eine FTPS-Steuersitzung unterstützt. FTPS-Datenübertragungen pausieren vorübergehend den einfachen 1883-Listener, um lwIP-Sockets freizuhalten (ArduinoOTA ist aus demselben Grund deaktiviert).
- **Sicherheit**: Lokales MQTT auf Port 1883 ist einfaches TCP (kein TLS) - nur in vertrauenswürdigen Netzwerken verwenden. Port 8883 verwendet ein vom LinkBuddy generiertes selbstsigniertes Zertifikat (CA unter `/ca.pem`); die vorgelagerte Druckerprüfung verwendet `setInsecure()`, weil LAN-Druckerzertifikate nicht im ESP32-Trust-Store liegen.
- **mDNS-Auflösung**: `WiFi.hostByName()` des ESP32-S3 löst `.local`-mDNS-Namen nicht auf. Das LinkBuddy verwendet `MDNS.queryHost()`, sobald das Station-WLAN aktiv ist - die Auflösung dauert ~3 Sekunden pro Versuch.
- **Fake-Drucker-Modus** liefert statische Platzhalterwerte (`IDLE`, 25 °C) und ist kein vollständiger Druckeremulator.

---

## Lizenz & Haftungsausschluss

Dieses Projekt ist unter der **GNU Affero General Public License v3.0 (AGPL-3.0)** lizenziert — siehe [LICENSE](LICENSE).

Unabhängiges Community-Projekt — nicht mit Bambu Lab verbunden und nicht von Bambu Lab unterstützt. Bambu Lab und zugehörige Marken sind Marken ihrer jeweiligen Inhaber. Nutzung auf eigene Gefahr; es wird keine Gewährleistung übernommen.

---

## Danksagungen & Referenzen

- [Bambu-Research-Group](https://github.com/Bambu-Research-Group)
- MQTT-Client: [PubSubClient](https://github.com/knolleary/pubsubclient)
- PlatformIO: [https://platformio.org](https://platformio.org)

---

Mit ♥ für die 3D-Druck-Community gebaut · [bambutagger.de](https://www.bambutagger.de) · [Unterstützung über Ko-fi](https://ko-fi.com/bambutagger)
