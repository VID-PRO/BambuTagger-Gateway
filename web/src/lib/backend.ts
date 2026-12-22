import type {
  ConfigResponse,
  DeviceInfo,
  GithubUpdateResponse,
  LogLine,
  PrinterUpdate,
  ReleaseInfo,
  StatusResponse,
  WifiNetwork,
  WifiUpdate,
  LedUpdate,
} from './types';

export interface Backend {
  kind: 'live' | 'remote' | 'demo';
  baseUrl: string;
  getStatus(): Promise<StatusResponse>;
  getConfig(): Promise<ConfigResponse>;
  getLogs(): Promise<LogLine[]>;
  updatePrinter(update: PrinterUpdate): Promise<{ config: ConfigResponse; rebootRequired: boolean }>;
  updateWifi(update: WifiUpdate): Promise<{ config: ConfigResponse; rebootRequired: boolean }>;
  updateLed(update: LedUpdate): Promise<{ config: ConfigResponse; rebootRequired: boolean }>;
  scanWifi(): Promise<WifiNetwork[]>;
  checkRelease(): Promise<ReleaseInfo>;
  updateFromGithub(): Promise<GithubUpdateResponse>;
  uploadFirmware(file: File, onProgress: (pct: number) => void): Promise<void>;
  reboot(): Promise<void>;
  factoryReset(): Promise<void>;
}

export class ApiError extends Error {
  status: number;
  constructor(message: string, status = 0) {
    super(message);
    this.status = status;
  }
}

async function httpJson<T>(base: string, path: string, init: RequestInit = {}, timeoutMs = 9000): Promise<T> {
  const ctrl = new AbortController();
  const timer = window.setTimeout(() => ctrl.abort(), timeoutMs);
  const headers: Record<string, string> = { ...(init.headers as Record<string, string> | undefined) };
  if (typeof init.body === 'string' && !headers['Content-Type']) headers['Content-Type'] = 'application/json';
  try {
    const res = await fetch(base + path, { ...init, headers, signal: ctrl.signal, cache: 'no-store' });
    const text = await res.text();
    let data: unknown = null;
    try {
      data = text ? JSON.parse(text) : null;
    } catch {
      /* not json */
    }
    if (!res.ok) {
      const msg = (data as { error?: string } | null)?.error || `${res.status} ${res.statusText}`;
      throw new ApiError(msg, res.status);
    }
    return data as T;
  } catch (err) {
    if (err instanceof ApiError) throw err;
    if ((err as Error).name === 'AbortError') throw new ApiError('Zeitüberschreitung – Gerät antwortet nicht.');
    throw new ApiError((err as Error).message || 'Netzwerkfehler');
  } finally {
    window.clearTimeout(timer);
  }
}

export async function probeDevice(base: string, timeoutMs = 1500): Promise<DeviceInfo | null> {
  try {
    return await httpJson<DeviceInfo>(base, '/api/meta', {}, timeoutMs);
  } catch {
    return null;
  }
}

export class HttpBackend implements Backend {
  kind: 'live' | 'remote';
  baseUrl: string;

  constructor(baseUrl: string, kind: 'live' | 'remote') {
    this.baseUrl = baseUrl.replace(/\/+$/, '');
    this.kind = kind;
  }

  getStatus() {
    return httpJson<StatusResponse>(this.baseUrl, '/api/status', {}, 4000);
  }
  getConfig() {
    return httpJson<ConfigResponse>(this.baseUrl, '/api/config');
  }
  async getLogs() {
    const r = await httpJson<{ lines: LogLine[] }>(this.baseUrl, '/api/logs');
    return r.lines ?? [];
  }
  updatePrinter(update: PrinterUpdate) {
    return httpJson<{ config: ConfigResponse; rebootRequired: boolean }>(this.baseUrl, '/api/config/printer', {
      method: 'PUT',
      body: JSON.stringify(update),
    });
  }
  updateWifi(update: WifiUpdate) {
    return httpJson<{ config: ConfigResponse; rebootRequired: boolean }>(this.baseUrl, '/api/config/wifi', {
      method: 'PUT',
      body: JSON.stringify(update),
    });
  }
  updateLed(update: LedUpdate) {
    return httpJson<{ config: ConfigResponse; rebootRequired: boolean }>(this.baseUrl, '/api/config/led', {
      method: 'PUT',
      body: JSON.stringify(update),
    });
  }
  async scanWifi() {
    const r = await httpJson<{ networks: WifiNetwork[] }>(this.baseUrl, '/api/wifi/scan', { method: 'POST' }, 20000);
    return r.networks ?? [];
  }
  checkRelease() {
    return httpJson<ReleaseInfo>(this.baseUrl, '/api/release', {}, 20000);
  }
  updateFromGithub() {
    return httpJson<GithubUpdateResponse>(this.baseUrl, '/api/update/github', { method: 'POST' }, 30000);
  }
  uploadFirmware(file: File, onProgress: (pct: number) => void) {
    return new Promise<void>((resolve, reject) => {
      const xhr = new XMLHttpRequest();
      xhr.open('POST', `${this.baseUrl}/api/ota`);
      xhr.timeout = 180000;
      xhr.upload.onprogress = (e) => {
        if (e.lengthComputable) onProgress(Math.round((e.loaded / e.total) * 100));
      };
      xhr.onload = () => {
        let data: { error?: string } = {};
        try {
          data = JSON.parse(xhr.responseText || '{}');
        } catch {
          /* ignore */
        }
        if (xhr.status >= 200 && xhr.status < 300) resolve();
        else reject(new ApiError(data.error || `Update fehlgeschlagen (${xhr.status})`, xhr.status));
      };
      xhr.onerror = () => reject(new ApiError('Verbindung während des Updates unterbrochen.'));
      xhr.ontimeout = () => reject(new ApiError('Zeitüberschreitung beim Update.'));
      const form = new FormData();
      form.append('firmware', file, file.name);
      xhr.send(form);
    });
  }
  async reboot() {
    await httpJson(this.baseUrl, '/api/system/reboot', { method: 'POST' }, 4000);
  }
  async factoryReset() {
    await httpJson(this.baseUrl, '/api/system/reset', { method: 'POST', body: JSON.stringify({ confirm: 'RESET' }) }, 8000);
  }
}
