import { ArrowLeftRight, Camera, Landmark, Printer, Radio, Server, Wifi, WifiOff } from 'lucide-react';
import { formatUptime, signalLevel } from '../lib/format';
import { useGateway } from '../lib/store';
import { Badge, Spinner } from './ui';

export function ConnectionPill() {
  const k = useGateway();
  if (k.mode === 'demo') return <Badge tone="warning" dot>DEMO-MODUS</Badge>;
  if (!k.connected) return <Badge tone="danger" dot>GETRENNT</Badge>;
  return <Badge tone="accent" dot>{k.mode === 'remote' ? 'REMOTE ONLINE' : 'LINKBUDDY ONLINE'}</Badge>;
}

function Bars({ rssi }: { rssi: number }) {
  const level = signalLevel(rssi);
  return (
    <span className="signal-bars" data-level={level} aria-label={`Signal ${rssi} dBm`}>
      {[1, 2, 3, 4].map((i) => (
        <i key={i} className={i <= level ? 'on' : ''} style={{ height: 4 + i * 3 }} />
      ))}
    </span>
  );
}

/** Sticky right-hand live status rail (also used in the mobile drawer). */
export function GatewayRail({ compact = false }: { compact?: boolean }) {
  const k = useGateway();
  const s = k.status;
  if (!s) {
    return (
      <aside className={`preview-card card ${compact ? 'is-compact' : ''}`} aria-label="LinkBuddy-Status">
        <div className="preview-placeholder">
          <Spinner size={26} />
        </div>
      </aside>
    );
  }

  const n = s.network;
  const g = s.gateway;
  const m = s.meta;
  const linkTone = g.printerLink === 'connected' ? 'accent' : g.printerLink === 'connecting' ? 'warning' : 'danger';
  const linkLabel = g.printerLink === 'connected' ? 'Verbunden' : g.printerLink === 'connecting' ? 'Verbinde …' : 'Getrennt';
  const addr = n.staConnected ? n.ip : n.apIp || '—';

  return (
    <aside className={`preview-card card ${compact ? 'is-compact' : ''}`} aria-label="LinkBuddy-Status">
      <header className="preview-head">
        <div>
          <div className="preview-kicker">LIVE-STATUS</div>
          <div className="preview-title">{compact ? 'Status' : 'LinkBuddy-Status'}</div>
        </div>
        <ConnectionPill />
      </header>

      <div className="gw-flow" aria-label="Verbindungsweg">
        <div className={`gw-node ${g.printerLink === 'connected' ? 'is-on' : g.printerLink === 'connecting' ? 'is-mid' : 'is-off'}`}>
          <span className="gw-node-icon"><Printer size={18} /></span>
          <span className="gw-node-copy">
            <strong>Drucker</strong>
            <span>{g.printerConfigured ? `${g.printerModel} · ${g.displayName}` : 'Nicht eingerichtet'}</span>
          </span>
        </div>
        <div className="gw-link-line" aria-hidden="true">
          <span className={`gw-link-dot ${g.printerLink === 'connected' ? 'is-on' : ''}`} />
          <ArrowLeftRight size={14} />
          <span className={`gw-link-dot ${g.printerLink === 'connected' ? 'is-on' : ''}`} />
        </div>
        <div className="gw-node is-on">
          <span className="gw-node-icon"><Server size={18} /></span>
          <span className="gw-node-copy">
            <strong>LinkBuddy</strong>
            <span>{addr}</span>
          </span>
        </div>
      </div>

      <div className="gw-status-row">
        <div className="gw-status-tile">
          <span className="gw-tile-label">WLAN</span>
          {n.staConnected ? (
            <>
              <strong className="gw-tile-value">{n.ssid}</strong>
              <span className="gw-tile-sub">
                <Bars rssi={n.rssi} /> {n.rssi} dBm
              </span>
            </>
          ) : (
            <>
              <strong className="gw-tile-value">{n.apActive ? 'Hotspot-Modus' : 'Getrennt'}</strong>
              <span className="gw-tile-sub">
                {n.apActive ? <Wifi size={13} /> : <WifiOff size={13} />} {n.apActive ? n.apSsid : 'Kein WLAN'}
              </span>
            </>
          )}
        </div>
        <div className="gw-status-tile">
          <span className="gw-tile-label">DRUCKER-LINK</span>
          <strong className={`gw-tile-value tone-text-${linkTone}`}>{linkLabel}</strong>
          <span className="gw-tile-sub">
            {g.fakePrinter ? <Radio size={13} /> : <Landmark size={13} />}
            {g.fakePrinter ? 'Fake-Printer aktiv' : 'MQTT-Bridge aktiv'}
          </span>
        </div>
      </div>

      <div className="preview-divider" />

      <div className="gw-service-list">
        <div className="gw-service-row">
          <span className="gw-service-icon"><Radio size={15} /></span>
          <span className="gw-service-copy">
            <strong>Lokale MQTT-Clients</strong>
            <span>TLS 8883 &amp; Klartext 1883</span>
          </span>
          <Badge tone={g.mqttClients > 0 ? 'accent' : 'neutral'}>
            {g.mqttClients} / {g.maxMqttClients}
          </Badge>
        </div>
        <div className="gw-service-row">
          <span className="gw-service-icon"><Camera size={15} /></span>
          <span className="gw-service-copy">
            <strong>Kamera</strong>
            <span>Port 6000</span>
          </span>
          <Badge tone={g.camClients > 0 ? 'accent' : 'neutral'}>
            {g.camClients} / {g.maxTcpClients}
          </Badge>
        </div>
        <div className="gw-service-row">
          <span className="gw-service-icon"><Server size={15} /></span>
          <span className="gw-service-copy">
            <strong>FTPS</strong>
            <span>Port 990</span>
          </span>
          <Badge tone={g.ftpsClients > 0 ? 'accent' : 'neutral'}>
            {g.ftpsClients} / {g.maxTcpClients}
          </Badge>
        </div>
      </div>

      <div className="preview-divider" />

      <div className="gw-mini-meta">
        <div>
          <span>Adresse</span>
          <strong className="mono">{addr}</strong>
        </div>
        <div>
          <span>Hostname</span>
          <strong className="mono">{n.hostname}.local</strong>
        </div>
        <div>
          <span>Firmware</span>
          <strong>v{m.version}</strong>
        </div>
        <div>
          <span>Laufzeit</span>
          <strong>{formatUptime(m.uptimeSec)}</strong>
        </div>
      </div>

      <p className="preview-note">
        {k.mode === 'demo'
          ? 'Live-Simulation im Browser. Über „Gerät verbinden“ spiegelst du ein echtes LinkBuddy.'
          : 'Spiegelt den Zustand deines BambuTagger-LinkBuddy in Echtzeit.'}
      </p>
    </aside>
  );
}
