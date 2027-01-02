import { useEffect, useRef, useState } from 'react';
import { ExternalLink, Globe, Lock, RefreshCw, Router, Save, Wifi, WifiOff } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow, TextField } from '../components/ui';
import { authLabel, signalLevel } from '../lib/format';
import { useGateway } from '../lib/store';
import type { WifiNetwork } from '../lib/types';

function SignalBars({ rssi }: { rssi: number }) {
  const level = signalLevel(rssi);
  return (
    <span className="signal-bars" data-level={level} aria-label={`Signal ${rssi} dBm`}>
      {[1, 2, 3, 4].map((i) => (
        <i key={i} className={i <= level ? 'on' : ''} style={{ height: 4 + i * 3 }} />
      ))}
    </span>
  );
}

const HOST_RE = /^[A-Za-z][A-Za-z0-9-]{2,31}$/;

export function NetworkPage() {
  const k = useGateway();
  const s = k.status;
  const w = k.config?.wifi;

  const [ssid, setSsid] = useState('');
  const [pass, setPass] = useState('');
  const [hostname, setHostname] = useState('');
  const [savingWifi, setSavingWifi] = useState(false);
  const [savingHost, setSavingHost] = useState(false);
  const [hostTouched, setHostTouched] = useState(false);
  const [scanning, setScanning] = useState(false);
  const [networks, setNetworks] = useState<WifiNetwork[] | null>(null);
  const [scanError, setScanError] = useState<string | null>(null);
  const passRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    if (!w) return;
    setSsid(w.ssid);
    setHostname(w.hostname);
  }, [w?.ssid, w?.hostname]);

  if (!s || !w) return <PageLoading />;
  const n = s.network;

  const hostError = !hostname.trim()
    ? 'Hostname darf nicht leer sein.'
    : !HOST_RE.test(hostname.trim())
      ? '3–32 Zeichen: Buchstaben, Ziffern und Bindestriche; muss mit einem Buchstaben beginnen.'
      : undefined;

  const scan = async () => {
    setScanning(true);
    setScanError(null);
    try {
      const list = await k.scanWifi();
      setNetworks(list);
    } catch (e) {
      setScanError(e instanceof Error ? e.message : String(e));
    } finally {
      setScanning(false);
    }
  };

  const saveWifi = async () => {
    if (savingWifi) return;
    setSavingWifi(true);
    try {
      const payload: Parameters<typeof k.updateWifi>[0] = { ssid: ssid.trim() };
      if (pass.length > 0) payload.pass = pass;
      const res = await k.updateWifi(payload);
      setPass('');
      if (!res.rebootRequired) k.toast('Keine Änderungen an den WLAN-Einstellungen.', 'info');
    } catch {
      /* toast shown by store */
    } finally {
      setSavingWifi(false);
    }
  };

  const saveHost = async () => {
    setHostTouched(true);
    if (hostError || savingHost) return;
    setSavingHost(true);
    try {
      await k.updateWifi({ ssid: w.ssid, hostname: hostname.trim() });
    } catch {
      /* toast shown by store */
    } finally {
      setSavingHost(false);
    }
  };

  return (
    <>
      <PageHeader
        eyebrow="NETZWERK · WLAN & HOSTNAME"
        title={
          <>
            Verbunden. <span className="accent">Und immer erreichbar.</span>
          </>
        }
        lead="Das LinkBuddy verbindet sich mit deinem 2,4-GHz-WLAN und bleibt über den eigenen Hotspot erreichbar, falls kein Heimnetz konfiguriert oder erreichbar ist."
      />

      <Card
        eyebrow="AKTUELLER STATUS"
        title={n.staConnected ? n.ssid || 'WLAN verbunden' : n.mode === 'ap' || n.mode === 'ap_sta' ? 'Hotspot-Modus' : 'Kein WLAN verbunden'}
        action={
          n.staConnected ? (
            <Badge tone="accent" dot>WLAN verbunden</Badge>
          ) : n.apActive ? (
            <Badge tone="warning" dot>Hotspot aktiv</Badge>
          ) : (
            <Badge tone="danger" dot>Offline</Badge>
          )
        }
      >
        <div className="meta-grid">
          <MetaRow label="WLAN" value={n.staConnected ? n.ssid : '—'} />
          <MetaRow label="IP-Adresse" value={n.staConnected ? n.ip : '—'} mono />
          <MetaRow label="Signal" value={n.staConnected ? <span className="inline-flex"><SignalBars rssi={n.rssi} /> {n.rssi} dBm</span> : '—'} />
          <MetaRow
            label="Hostname"
            value={
              n.staConnected ? (
                <a className="inline-link" href={`http://${n.hostname}.local`} target="_blank" rel="noreferrer">
                  http://{n.hostname}.local <ExternalLink size={12} />
                </a>
              ) : (
                `${n.hostname}.local`
              )
            }
          />
          <MetaRow label="Hotspot" value={n.apActive ? `Aktiv · ${n.apSsid}` : 'Inaktiv'} />
          <MetaRow label="Hotspot-IP" value={n.apActive ? n.apIp : '192.168.4.1'} mono />
          <MetaRow label="Hotspot-Clients" value={String(n.apClients)} />
          <MetaRow
            label="Modus"
            value={n.mode === 'sta' ? 'Nur WLAN (STA)' : n.mode === 'ap_sta' ? 'WLAN + Hotspot (AP+STA)' : n.mode === 'ap' ? 'Nur Hotspot (AP)' : 'Offline'}
          />
        </div>
        {!n.staConnected && n.apActive && (
          <Callout tone="info" title="So erreichst du das LinkBuddy im Hotspot-Modus">
            Verbinde dein Gerät mit dem WLAN <strong>{n.apSsid}</strong> (Passwort <code>987654321</code>) und öffne <code>http://{n.apIp || '192.168.4.1'}</code> im Browser.
          </Callout>
        )}
      </Card>

      <div className="stack-col">
        <Card
          eyebrow="WLAN WECHSELN"
          title="Heimnetzwerk"
          subtitle="Wähle das 2,4-GHz-Netzwerk, in dem auch dein Drucker hängt. Leer lassen für reinen Hotspot-Betrieb."
          action={
            <Button variant="outline" size="sm" icon={<RefreshCw size={14} />} onClick={() => void scan()} loading={scanning}>
              {scanning ? 'Suche …' : 'Netzwerke scannen'}
            </Button>
          }
        >
          {scanError && (
            <Callout tone="danger" title="WLAN-Scan fehlgeschlagen">
              {scanError}
            </Callout>
          )}
          {networks && (
            <div className="wifi-list">
              {networks.length === 0 && <span className="muted small">Keine Netzwerke gefunden. Versuche es erneut.</span>}
              {networks.map((net) => (
                <button
                  key={`${net.ssid}-${net.channel}`}
                  type="button"
                  className={`wifi-item ${ssid === net.ssid ? 'is-active' : ''}`}
                  onClick={() => {
                    setSsid(net.ssid);
                    if (net.auth !== 0) passRef.current?.focus();
                  }}
                >
                  <span className="wifi-item-icon">{net.auth === 0 ? <Wifi size={16} /> : <Lock size={15} />}</span>
                  <span className="wifi-item-copy">
                    <strong>{net.ssid}</strong>
                    <span className="muted small">
                      {authLabel(net.auth)} · Kanal {net.channel}
                    </span>
                  </span>
                  <span className="wifi-item-signal">
                    <SignalBars rssi={net.rssi} />
                    <span className="muted small">{net.rssi}</span>
                  </span>
                </button>
              ))}
            </div>
          )}

          <div className="form-grid">
            <TextField
              label="Netzwerkname (SSID)"
              value={ssid}
              onChange={(e) => setSsid(e.target.value)}
              placeholder="Name deines WLANs – leer = nur Hotspot"
              autoComplete="off"
              spellCheck={false}
            />
            <TextField
              ref={passRef}
              label="WLAN-Passwort"
              type="password"
              value={pass}
              onChange={(e) => setPass(e.target.value)}
              placeholder={w.passSet ? '•••••••• (gespeichert)' : 'Passwort eingeben'}
              autoComplete="new-password"
              hint="Nur 2,4 GHz wird unterstützt. Leer lassen, um das gespeicherte Passwort zu behalten."
            />
          </div>
          <div className="hero-actions">
            <Button icon={<Wifi size={16} />} onClick={() => void saveWifi()} loading={savingWifi}>
              Speichern &amp; neu starten
            </Button>
            <span className="muted small">Die Änderung wird nach einem Neustart des LinkBuddy aktiv.</span>
          </div>
        </Card>

        <Card eyebrow="HOSTNAME" title="Name im Netzwerk" subtitle="Unter diesem Namen erreichst du das LinkBuddy per mDNS im Browser, per DHCP und für OTA-Updates.">
          <TextField
            label="Hostname"
            value={hostname}
            onChange={(e) => setHostname(e.target.value.toLowerCase())}
            error={hostTouched ? hostError : undefined}
            hint={`Aufrufbar unter http://${hostname || 'bambutagger-linkbuddy'}.local`}
            autoComplete="off"
            spellCheck={false}
          />
          <div className="hero-actions">
            <Button variant="outline" icon={<Globe size={16} />} onClick={() => void saveHost()} loading={savingHost} disabled={Boolean(hostError)}>
              Hostname speichern
            </Button>
            <span className="muted small">Standard: bambutagger-linkbuddy</span>
          </div>
          <Callout tone="info" title="Hinweis">
            Nach einer Hostname-Änderung startet das LinkBuddy neu. Die Web-Oberfläche ist danach unter dem neuen Namen erreichbar.
          </Callout>
        </Card>
      </div>

      <Card
        eyebrow="HOTSPOT"
        title="Eigener Access Point"
        subtitle="Der Hotspot dient zur Ersteinrichtung und als Rettungsnetz, wenn das Heim-WLAN nicht erreichbar ist."
        action={<Badge tone={n.apActive ? 'accent' : 'neutral'} dot>{n.apActive ? 'Aktiv' : 'Inaktiv'}</Badge>}
      >
        <div className="meta-grid">
          <MetaRow label="Hotspot-Name (SSID)" value={n.apSsid} mono />
          <MetaRow label="Verschlüsselung" value="WPA2 (Passwort 987654321)" />
          <MetaRow label="Adresse" value="http://192.168.4.1" mono />
          <MetaRow label="Verhalten" value="Automatisch aktiv, solange kein Heim-WLAN verbunden ist" />
        </div>
        <div className="ap-preview">
          <Router size={16} />
          <span>
            Hotspot: <strong>{n.apSsid}</strong> · Passwort <code>987654321</code> · IP <code>192.168.4.1</code> · {n.apActive ? 'aktuell aktiv' : 'wird bei Verbindungsverlust automatisch aktiviert'}
          </span>
        </div>
        <div className="inline-flex gap-sm muted small">
          <WifiOff size={14} /> Tipp: Bei Gastnetzwerken muss die Geräte-Kommunikation erlaubt sein, damit das LinkBuddy den Drucker erreicht.
        </div>
      </Card>
    </>
  );
}
