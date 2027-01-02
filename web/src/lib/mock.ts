import type { Backend } from './backend';
import { ApiError } from './backend';
import type {
  ConfigResponse,
  DemoState,
  GithubUpdateResponse,
  LogLine,
  PrinterUpdate,
  ReleaseInfo,
  StatusResponse,
  WifiNetwork,
  WifiUpdate,
  LedUpdate,
} from './types';

const sleep = (ms: number) => new Promise<void>((r) => window.setTimeout(r, ms));

const DEFAULT_CONFIG: ConfigResponse = {
  printer: { host: '192.168.1.50', serial: '01P00A123456789', model: 'P1S', discoveryName: 'BambuTagger', accessCodeSet: true },
  wifi: { ssid: 'Demo-WLAN', passSet: true, hostname: 'bambutagger-linkbuddy' },
  led: { brightness: 20 },
};

const DEMO_NETWORKS: WifiNetwork[] = [
  { ssid: 'Demo-WLAN', rssi: -48, auth: 3, channel: 6 },
  { ssid: 'Werkstatt-2.4G', rssi: -63, auth: 3, channel: 1 },
  { ssid: 'Nachbarn', rssi: -79, auth: 3, channel: 11 },
  { ssid: 'Gast-offen', rssi: -84, auth: 0, channel: 6 },
];

export class MockBackend implements Backend {
  kind = 'demo' as const;
  baseUrl = '';
  sim: DemoState = {
    link: 'connected',
    wifiConnected: true,
    apActive: true,
    version: '1.0.0',
    releaseTag: 'v1.1.0',
    releaseAvailable: true,
    mqttClients: 2,
    camClients: 1,
    ftpsClients: 1,
    mqttMessages: 1842,
  };
  private config: ConfigResponse = JSON.parse(JSON.stringify(DEFAULT_CONFIG));
  private startedAt = Date.now();
  private logs: LogLine[] = [];
  private logSeq = 0;

  static async create(): Promise<MockBackend> {
    const m = new MockBackend();
    m.log('I', 'BambuTagger-LinkBuddy 1.0.0 startet (Hostname bambutagger-linkbuddy)');
    m.log('I', 'Hotspot aktiv: BambuTagger-LinkBuddy @ 192.168.4.1');
    m.log('I', 'WLAN verbunden: Demo-WLAN (192.168.1.87)');
    m.log('I', 'mDNS gestartet: http://bambutagger-linkbuddy.local');
    m.log('I', 'Webserver gestartet (Demo-Modus)');
    m.log('I', 'MQTT: lokaler Broker auf Port 1883 bereit');
    return m;
  }

  private log(level: LogLine['level'], msg: string) {
    this.logs.push({ t: (Date.now() - this.startedAt) / 1000 + 4 + this.logSeq * 0.1, level, msg });
    if (this.logs.length > 80) this.logs.shift();
    this.logSeq++;
  }

  async getStatus(): Promise<StatusResponse> {
    await sleep(30);
    const uptimeSec = Math.floor((Date.now() - this.startedAt) / 1000) + 4312;
    const staUp = this.sim.wifiConnected;
    const age = Math.floor((Date.now() - this.startedAt) / 1000);
    const mqttList = [
      { ip: '192.168.1.24', port: 51234, tls: true, name: 'BambuStudio-1.10', hostname: 'workstation.fritz.box', connectedSec: 154 + age, subs: 4 },
      { ip: '192.168.1.31', port: 49812, tls: false, name: 'bambutagger-knomi', hostname: 'knomi.local', connectedSec: 47 + age, subs: 2 },
    ].slice(0, this.sim.mqttClients);
    const camList = [
      { ip: '192.168.1.24', port: 52100, tls: true, name: 'Bambu Studio', hostname: 'workstation.fritz.box', connectedSec: 132 + age },
      { ip: '192.168.1.31', port: 52240, tls: true, name: 'Knomi', hostname: 'knomi.local', connectedSec: 46 + age },
    ].slice(0, this.sim.camClients);
    const ftpsList = [
      { ip: '192.168.1.40', port: 53421, tls: true, name: 'Control', hostname: 'spoolbuddy.local', connectedSec: 18 + age },
      { ip: '192.168.1.40', port: 53422, tls: true, name: 'Data', hostname: 'spoolbuddy.local', connectedSec: 12 + age },
    ].slice(0, this.sim.ftpsClients);
    return {
      meta: {
        name: 'BambuTagger-LinkBuddy',
        version: this.sim.version,
        build: 'Demo-Simulation',
        chip: 'ESP32-S3 rev 0 (Demo)',
        mac: 'E0:72:A1:E6:AA:4C',
        uptimeSec,
        heapFree: 148320 - (uptimeSec % 60) * 120,
        heapTotal: 342636,
        psramFree: 1835008,
        psramTotal: 2097152,
        flashUsed: 1350000,
        flashTotal: 3276800,
      },
      network: {
        mode: staUp ? (this.sim.apActive ? 'ap_sta' : 'sta') : 'ap',
        staConnected: staUp,
        ssid: staUp ? this.config.wifi.ssid : '',
        ip: staUp ? '192.168.1.87' : '',
        rssi: staUp ? -54 : 0,
        hostname: this.config.wifi.hostname,
        apActive: this.sim.apActive,
        apSsid: 'BambuTagger-LinkBuddy',
        apIp: this.sim.apActive ? '192.168.4.1' : '',
        apClients: this.sim.apActive ? 1 : 0,
        stationConfigured: this.config.wifi.ssid.length > 0,
      },
      gateway: {
        printerLink: this.sim.link,
        printerConfigured: this.config.printer.host.length > 0,
        gatewaySerial: '22E8BJ5B0A1B2C3',
        displayName: this.config.printer.discoveryName || 'BambuTagger',
        printerModel: this.config.printer.model,
        fakePrinter: this.sim.link !== 'connected',
        mqttClients: this.sim.mqttClients,
        mqttMessages: this.sim.mqttMessages,
        camClients: this.sim.camClients,
        ftpsClients: this.sim.ftpsClients,
        maxMqttClients: 10,
        maxTcpClients: 8,
        clients: { mqtt: mqttList, cam: camList, ftps: ftpsList },
      },
      ota: { active: false, progress: 0, error: '' },
    };
  }

  async getConfig(): Promise<ConfigResponse> {
    await sleep(20);
    return JSON.parse(JSON.stringify(this.config));
  }

  async getLogs(): Promise<LogLine[]> {
    await sleep(20);
    return [...this.logs];
  }

  async updatePrinter(update: PrinterUpdate) {
    await sleep(250);
    this.config.printer = {
      host: update.host,
      serial: update.serial,
      model: update.model,
      discoveryName: update.discoveryName?.trim() || 'BambuTagger',
      accessCodeSet: this.config.printer.accessCodeSet || Boolean(update.accessCode),
    };
    this.log('I', `Druckerkonfiguration gespeichert (Host ${update.host}, Modell ${update.model})`);
    this.sim.link = 'connected';
    return { config: JSON.parse(JSON.stringify(this.config)) as ConfigResponse, rebootRequired: true };
  }

  async updateWifi(update: WifiUpdate) {
    await sleep(250);
    if (update.ssid !== undefined) {
      this.config.wifi.ssid = update.ssid;
      this.sim.wifiConnected = update.ssid.length > 0;
      if (update.pass) this.config.wifi.passSet = true;
    }
    if (update.hostname) this.config.wifi.hostname = update.hostname.toLowerCase();
    this.log('I', `Netzwerkkonfiguration gespeichert (SSID=${this.config.wifi.ssid || 'nur Hotspot'}, Hostname=${this.config.wifi.hostname})`);
    return { config: JSON.parse(JSON.stringify(this.config)) as ConfigResponse, rebootRequired: true };
  }

  async updateLed(update: LedUpdate) {
    await sleep(180);
    const brightness = Math.max(0, Math.min(100, Math.round(update.brightness)));
    this.config.led = { brightness };
    this.log('I', `LED-Helligkeit gespeichert: ${brightness}%`);
    return { config: JSON.parse(JSON.stringify(this.config)) as ConfigResponse, rebootRequired: false };
  }

  async scanWifi(): Promise<WifiNetwork[]> {
    await sleep(900);
    return DEMO_NETWORKS;
  }

  async checkRelease(): Promise<ReleaseInfo> {
    await sleep(600);
    return { tag: this.sim.releaseTag, update: this.sim.releaseAvailable };
  }

  async updateFromGithub(): Promise<GithubUpdateResponse> {
    await sleep(1200);
    if (!this.sim.releaseAvailable) throw new ApiError(`Bereits aktuell (v${this.sim.version}).`);
    this.log('I', `GitHub-Update ${this.sim.releaseTag} wird geladen`);
    this.log('I', 'GitHub-Update erfolgreich – Neustart');
    this.sim.version = this.sim.releaseTag.replace(/^v/, '');
    this.sim.releaseTag = 'v' + this.sim.version;
    this.sim.releaseAvailable = false;
    return { ok: true, tag: this.sim.releaseTag };
  }

  async uploadFirmware(_file: File, onProgress: (pct: number) => void): Promise<void> {
    this.log('I', `OTA-Upload gestartet (${_file.name})`);
    for (let p = 8; p <= 100; p += 8) {
      await sleep(110);
      onProgress(Math.min(100, p));
    }
    this.log('I', 'OTA-Abbild geprüft und geschrieben');
    this.log('I', 'OTA erfolgreich – Neustart in 1,2 s');
  }

  async reboot(): Promise<void> {
    await sleep(200);
    this.log('I', 'Neustart über Web-Oberfläche');
    this.startedAt = Date.now();
  }

  async factoryReset(): Promise<void> {
    await sleep(250);
    this.config = JSON.parse(JSON.stringify(DEFAULT_CONFIG));
    this.log('W', 'Werkseinstellungen wiederhergestellt');
  }
}
