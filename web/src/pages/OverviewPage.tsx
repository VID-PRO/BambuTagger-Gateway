import { ArrowRight, Camera, Check, Copy, FileUp, Radio, Server } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow } from '../components/ui';
import { formatBytes, formatUptime } from '../lib/format';
import type { GatewayClient } from '../lib/types';
import { useGateway } from '../lib/store';

function formatClientAge(sec: number): string {
  const s = Math.max(0, Math.floor(sec));
  if (s < 60) return `${s} Sek`;
  const m = Math.floor(s / 60);
  if (m < 60) return `${m} Min`;
  const h = Math.floor(m / 60);
  return `${h} Std ${m % 60} Min`;
}

function StatTile({
  label,
  value,
  sub,
  tone,
}: {
  label: string;
  value: React.ReactNode;
  sub?: React.ReactNode;
  tone?: 'accent' | 'warning' | 'danger';
}) {
  return (
    <div className="stat-tile">
      <div className="stat-label">{label}</div>
      <div className={`stat-value ${tone ? `tone-text-${tone}` : ''}`}>{value}</div>
      {sub && <div className="stat-sub">{sub}</div>}
    </div>
  );
}

export function OverviewPage() {
  const k = useGateway();
  const s = k.status;
  if (!s) return <PageLoading />;

  const n = s.network;
  const g = s.gateway;
  const m = s.meta;
  const addr = n.staConnected ? n.ip : n.apIp || '';
  const host = addr || '192.168.4.1';

  const copy = async (text: string, label: string) => {
    try {
      await navigator.clipboard.writeText(text);
      k.toast(`${label} kopiert: ${text}`, 'ok');
    } catch {
      k.toast(`Kopieren nicht möglich – bitte manuell übernehmen: ${text}`, 'info');
    }
  };

  const linkBadge =
    g.printerLink === 'connected' ? (
      <Badge tone="accent" dot>Verbunden</Badge>
    ) : g.printerLink === 'connecting' ? (
      <Badge tone="warning" dot>Verbinde …</Badge>
    ) : (
      <Badge tone={g.printerConfigured ? 'danger' : 'muted'} dot>{g.printerConfigured ? 'Getrennt' : 'Nicht konfiguriert'}</Badge>
    );

  const services = [
    {
      icon: <Radio size={18} />,
      name: 'MQTT (Bambu Studio)',
      port: 8883,
      desc: 'TLS, vom Gateway terminiert; SSDP/mDNS-Discovery',
      value: `${host}:8883`,
    },
    {
      icon: <Radio size={18} />,
      name: 'MQTT (lokale Tools)',
      port: 1883,
      desc: 'Unverschlüsselt, bis zu 10 Slots über eine Upstream-Verbindung',
      value: `${host}:1883`,
    },
    {
      icon: <Camera size={18} />,
      name: 'Kamera',
      port: 6000,
      desc: 'Ein Upstream, Broadcast an alle lokalen Clients',
      value: `${host}:6000`,
    },
    {
      icon: <FileUp size={18} />,
      name: 'FTPS',
      port: 990,
      desc: 'TLS-Proxy inkl. Passiv-Datenkanal',
      value: `${host}:990`,
    },
  ];

  const clientLists = g.clients ?? { mqtt: [], cam: [], ftps: [] };
  const clientGroups: {
    key: string;
    title: string;
    max: number;
    icon: React.ReactNode;
    list: GatewayClient[];
  }[] = [
    { key: 'mqtt', title: 'MQTT', max: g.maxMqttClients, icon: <Radio size={16} />, list: clientLists.mqtt ?? [] },
    { key: 'cam', title: 'Kamera', max: g.maxTcpClients, icon: <Camera size={16} />, list: clientLists.cam ?? [] },
    { key: 'ftps', title: 'FTPS', max: g.maxTcpClients, icon: <FileUp size={16} />, list: clientLists.ftps ?? [] },
  ];

  return (
    <>
      <PageHeader
        eyebrow="ÜBERSICHT"
        title={
          <>
            Ein Gateway. <span className="accent">Alle Verbindungen im Griff.</span>
          </>
        }
        lead="Bündelt MQTT, Kamera und Dateiübertragung deines Bambu-Lab-Druckers – damit mehrere Clients gleichzeitig verbunden sein können."
      />

      {!n.staConnected && (
        <Callout tone="info" title="Hotspot-Modus aktiv">
          Verbinde dein Gerät mit dem WLAN <strong>{n.apSsid}</strong> (Passwort <code>987654321</code>) und öffne <code>http://{n.apIp || '192.168.4.1'}</code>. Unter{' '}
          <a className="inline-link" href="#/network">
            Netzwerk <ArrowRight size={13} />
          </a>{' '}
          richtest du dein Heim-WLAN ein.
        </Callout>
      )}

      <Card className="hero-status">
        <div className="hero-status-top">
          <div>
            <div className="eyebrow">GATEWAY</div>
            <h2 className="hero-name">BambuTagger-Gateway</h2>
            <div className="muted small">
              v{m.version} · SN {g.gatewaySerial} · {n.hostname}.local
            </div>
          </div>
          <div className="hero-status-right">{linkBadge}</div>
        </div>

        {!g.printerConfigured ? (
          <Callout tone="info" title="Noch kein Drucker eingerichtet">
            Trage auf der Drucker-Seite IP-Adresse, Seriennummer, Zugangscode und Modell deines Druckers ein.{' '}
            <a className="inline-link" href="#/printer">
              Drucker einrichten <ArrowRight size={13} />
            </a>
          </Callout>
        ) : g.printerLink === 'connected' ? (
          <Callout tone="success" title="Bridge ist verbunden">
            Das Gateway hält die Upstream-Verbindung zu <strong>{g.printerConfigured ? k.config?.printer.host : ''}</strong> ({g.printerModel}). Bambu Studio &amp; Co. können sich jetzt mit dem Gateway verbinden.
          </Callout>
        ) : (
          <Callout tone="warning" title={g.printerLink === 'connecting' ? 'Verbindung zum Drucker wird aufgebaut …' : 'Keine Verbindung zum Drucker'}>
            Prüfe, ob der Drucker eingeschaltet, im LAN-Modus und im selben Netzwerk erreichbar ist.{' '}
            <a className="inline-link" href="#/printer">
              Druckerdaten prüfen <ArrowRight size={13} />
            </a>
          </Callout>
        )}

        <div className="meta-grid">
          <MetaRow label="Drucker-Link" value={g.printerLink === 'connected' ? 'Verbunden' : g.printerLink === 'connecting' ? 'Verbinde …' : 'Getrennt'} />
          <MetaRow label="Fake-Printer-Modus" value={g.fakePrinter ? 'Aktiv (kein Drucker erreichbar)' : 'Inaktiv'} />
          <MetaRow label="Gateway-Name (Bambu Studio)" value={g.displayName} mono />
          <MetaRow label="Druckermodell" value={g.printerModel} />
        </div>
      </Card>

      <div className="stat-grid">
        <StatTile
          label="Lokale MQTT-Clients"
          value={`${g.mqttClients} / ${g.maxMqttClients}`}
          sub={`${g.mqttMessages} Nachrichten · TLS 8883 / 1883`}
          tone={g.mqttClients > 0 ? 'accent' : undefined}
        />
        <StatTile label="Kamera-Clients" value={`${g.camClients} / ${g.maxTcpClients}`} sub="Live-Stream geteilt" tone={g.camClients > 0 ? 'accent' : undefined} />
        <StatTile label="FTPS-Clients" value={`${g.ftpsClients} / ${g.maxTcpClients}`} sub="Dateiübertragung" tone={g.ftpsClients > 0 ? 'accent' : undefined} />
        <StatTile label="Firmware" value={`v${m.version}`} sub={m.build} />
        <StatTile label="Laufzeit" value={formatUptime(m.uptimeSec)} sub="Seit dem letzten Start" />
        <StatTile
          label="Freier Heap"
          value={formatBytes(m.heapFree)}
          sub={`von ${formatBytes(m.heapTotal)}`}
          tone={m.heapFree < 40000 ? 'warning' : undefined}
        />
        <StatTile label="WLAN-Signal" value={n.staConnected ? `${n.rssi} dBm` : '–'} sub={n.staConnected ? n.ssid : 'Kein Heim-WLAN'} />
        <StatTile label="Adresse" value={<span className="mono stat-mono">{addr || '–'}</span>} sub={n.staConnected ? 'Heimnetzwerk (STA)' : n.apActive ? 'Hotspot (AP)' : 'Offline'} />
      </div>

      <Card
        eyebrow="VERBUNDENE CLIENTS"
        title="Aktive Clients pro Dienst"
        subtitle="Wer gerade mit MQTT, Kamera oder FTPS verbunden ist – inklusive IP, Protokoll und Verbindungsdauer."
      >
        <div className="client-grid">
          {clientGroups.map((group) => (
            <div key={group.key} className="client-panel">
              <div className="client-panel-head">
                <span className="client-panel-title">
                  <span className="client-panel-icon">{group.icon}</span>
                  <span>{group.title}</span>
                </span>
                <Badge tone={group.list.length > 0 ? 'accent' : 'muted'} dot>
                  {group.list.length} / {group.max}
                </Badge>
              </div>
              {group.list.length === 0 ? (
                <div className="client-empty">Keine Clients verbunden</div>
              ) : (
                <ul className="client-list">
                  {group.list.map((c, idx) => {
                    const primaryName = group.key === 'mqtt' ? (c.name || c.hostname) : c.hostname;
                    const secondaryName = group.key === 'mqtt' && c.hostname && c.hostname !== c.name
                      ? c.hostname
                      : undefined;
                    return (
                      <li className="client-row" key={`${c.ip}-${c.port}-${idx}`}>
                        <div className="client-address">
                          {c.ip}
                          {c.port ? `:${c.port}` : ''}
                        </div>
                        {primaryName && <div className="client-hostname">{primaryName}</div>}
                        {secondaryName && <div className="client-dns">{secondaryName}</div>}
                        <div className="client-meta">
                          <span className={`client-chip ${c.tls ? 'is-tls' : ''}`}>{c.tls ? 'TLS' : 'Plain'}</span>
                          {group.key === 'ftps' && c.name && <span className="client-chip client-name">{c.name}</span>}
                          {c.subs !== undefined && <span className="client-chip">{c.subs} Subs</span>}
                          <span className="client-age">seit {formatClientAge(c.connectedSec)}</span>
                        </div>
                      </li>
                    );
                  })}
                </ul>
              )}
            </div>
          ))}
        </div>
      </Card>

      <Card
        eyebrow="DIENSTE & PORTS"
        title="Verbindungsdaten für Bambu Studio & lokale Tools"
        subtitle="Alle Dienste laufen auf derselben Adresse – einfach Host und Port übernehmen."
        action={
          addr ? (
            <Button variant="outline" size="sm" icon={<Copy size={14} />} onClick={() => void copy(addr, 'Gateway-Adresse')}>
              IP kopieren
            </Button>
          ) : undefined
        }
      >
        <div className="gw-port-grid">
          {services.map((svc) => (
            <div key={svc.port} className="gw-port-card">
              <span className="gw-port-icon">{svc.icon}</span>
              <div className="gw-port-copy">
                <strong>{svc.name}</strong>
                <span className="muted small">{svc.desc}</span>
                <code className="gw-port-value">{svc.value}</code>
              </div>
              <button type="button" className="icon-btn gw-copy-btn" aria-label={`${svc.name} kopieren`} onClick={() => void copy(svc.value, svc.name)}>
                <Copy size={14} />
              </button>
            </div>
          ))}
        </div>
        <p className="field-hint">
          <Check size={13} className="inline-icon" /> Port 8883 terminiert TLS im Gateway mit einer Bambu-ähnlichen Zertifikatskette (CA unter <code>/ca.pem</code>). Das Gateway wird per SSDP/mDNS als Bambu-Drucker erkannt; MQTT-Topics mit Gateway- oder Drucker-Seriennummer werden beide unterstützt. Der Zugangscode bleibt der deines Druckers.
        </p>
      </Card>

      <div className="two-col">
        <Card
          eyebrow="IDENTITÄT"
          title="Gateway-Identität"
          subtitle="Wird gegenüber Bambu Studio und im Netzwerk verwendet."
          action={
            <a className="inline-link" href="#/network">
              Netzwerk <ArrowRight size={14} />
            </a>
          }
        >
          <div className="meta-grid">
            <MetaRow label="Hostname" value={`${n.hostname}.local`} mono />
            <MetaRow label="IP-Adresse" value={addr || '—'} mono />
            <MetaRow label="Seriennummer" value={g.gatewaySerial} mono />
            <MetaRow label="Druckername" value={g.displayName} mono />
            <MetaRow label="Druckermodell" value={g.printerModel} />
            <MetaRow label="Web-Build" value={m.build} mono />
          </div>
        </Card>

        <Card
          eyebrow="SCHNELLZUGRIFF"
          title="Einrichtung & Updates"
          subtitle="In wenigen Schritten zu Bambu Studio – oder Firmware aktualisieren."
        >
          <p className="card-text">
            Die Anleitung führt dich durch das Verbinden von Bambu Studio bzw. OrcaSlicer über das Gateway. Firmware-Updates laufen direkt über die Weboberfläche.
          </p>
          <div className="hero-actions">
            <a className="btn btn-primary btn-md" href="#/guide">
              <span>Anleitung öffnen</span>
            </a>
            <a className="btn btn-ghost btn-md" href="#/firmware">
              <span>Firmware &amp; Update</span>
            </a>
            <a className="btn btn-ghost btn-md" href="#/printer">
              <span>Drucker-Einstellungen</span>
            </a>
          </div>
          {s.ota.error && (
            <Callout tone="danger" title="Letztes Update fehlgeschlagen">
              {s.ota.error}
            </Callout>
          )}
          <div className="help-grid">
            <div className="help-item">
              <span className="help-icon"><Server size={16} /></span>
              <div>
                <strong>Ein Drucker, viele Clients</strong>
                <span className="muted small">Das Gateway verbindet sich pro Dienst einmal mit dem Drucker und verteilt die Daten an bis zu {g.maxMqttClients} lokale MQTT-Clients.</span>
              </div>
            </div>
          </div>
        </Card>
      </div>
    </>
  );
}
