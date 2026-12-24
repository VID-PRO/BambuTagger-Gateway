export interface DeviceInfo {
  name: string;
  version: string;
  build: string;
  chip: string;
  mac: string;
  uptimeSec: number;
  heapFree: number;
  heapTotal: number;
  psramFree: number;
  psramTotal: number;
  flashUsed: number;
  flashTotal: number;
}

export interface NetworkInfo {
  mode: 'sta' | 'ap' | 'ap_sta' | 'offline';
  staConnected: boolean;
  ssid: string;
  ip: string;
  rssi: number;
  hostname: string;
  apActive: boolean;
  apSsid: string;
  apIp: string;
  apClients: number;
  stationConfigured: boolean;
}

export type PrinterLink = 'connected' | 'connecting' | 'disconnected';

export interface GatewayClient {
  ip: string;
  port: number;
  tls: boolean;
  name?: string;
  hostname?: string;
  connectedSec: number;
  subs?: number;
}

export interface GatewayClientLists {
  mqtt: GatewayClient[];
  cam: GatewayClient[];
  ftps: GatewayClient[];
}

export interface GatewayLive {
  printerLink: PrinterLink;
  printerConfigured: boolean;
  gatewaySerial: string;
  displayName: string;
  printerModel: string;
  fakePrinter: boolean;
  mqttClients: number;
  mqttMessages: number;
  camClients: number;
  ftpsClients: number;
  maxMqttClients: number;
  maxTcpClients: number;
  clients?: GatewayClientLists;
}

export interface OtaInfo {
  active: boolean;
  progress: number;
  error: string;
}

export interface StatusResponse {
  meta: DeviceInfo;
  network: NetworkInfo;
  gateway: GatewayLive;
  ota: OtaInfo;
}

export interface PrinterConfig {
  host: string;
  serial: string;
  model: string;
  discoveryName: string;
  accessCodeSet: boolean;
}

export interface WifiConfig {
  ssid: string;
  passSet: boolean;
  hostname: string;
}

export interface ConfigResponse {
  printer: PrinterConfig;
  wifi: WifiConfig;
  led: LedConfig;
}

export interface LedConfig {
  brightness: number;
}

export interface LedUpdate {
  brightness: number;
}

export interface PrinterUpdate {
  host: string;
  serial: string;
  model: string;
  discoveryName?: string;
  accessCode?: string;
}

export interface WifiUpdate {
  ssid?: string;
  pass?: string;
  hostname?: string;
}

export interface WifiNetwork {
  ssid: string;
  rssi: number;
  auth: number;
  channel: number;
}

export interface LogLine {
  t: number;
  level: 'I' | 'W' | 'E';
  msg: string;
}

export interface ReleaseInfo {
  tag: string;
  update: boolean;
  error?: string;
}

export interface GithubUpdateResponse {
  ok: boolean;
  tag?: string;
}

export const PRINTER_MODELS = ['P1S', 'P1P', 'P2S', 'X1C', 'X1E', 'A1', 'A1 Mini', 'A2L'] as const;

export interface DemoState {
  link: PrinterLink;
  wifiConnected: boolean;
  apActive: boolean;
  version: string;
  releaseTag: string;
  releaseAvailable: boolean;
  mqttClients: number;
  camClients: number;
  ftpsClients: number;
  mqttMessages: number;
}
