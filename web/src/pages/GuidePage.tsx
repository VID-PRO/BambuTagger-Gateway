import { ArrowRight, Check, CircleAlert, Copy, Info, Monitor, Printer, Router, ShieldCheck } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card } from '../components/ui';
import { useGateway } from '../lib/store';

export function GuidePage() {
  const k = useGateway();
  const s = k.status;
  if (!s) return <PageLoading />;

  const n = s.network;
  const g = s.gateway;
  const m = s.meta;
  const addr = n.staConnected ? n.ip : n.apIp || '192.168.4.1';

  const copy = async (text: string, label: string) => {
    try {
      await navigator.clipboard.writeText(text);
      k.toast(`${label} kopiert: ${text}`, 'ok');
    } catch {
      k.toast(`Kopieren nicht möglich: ${text}`, 'info');
    }
  };

  const steps = [
    {
      title: 'Mit dem Gateway verbinden',
      body: (
        <>
          Verbinde deinen Computer mit dem WLAN <strong>{n.apSsid}</strong> (Passwort <code>987654321</code>) – oder mit demselben Heimnetzwerk wie das Gateway. Öffne anschließend{' '}
          <code>http://{n.hostname}.local</code> oder <code>http://{addr}</code> im Browser.
        </>
      ),
    },
    {
      title: 'Druckerdaten eintragen',
      body: (
        <>
          Öffne die{' '}
          <a className="inline-link" href="#/printer">
            Drucker-Seite <ArrowRight size={13} />
          </a>{' '}
          und trage IP-Adresse, Zugangscode, Seriennummer und Modell deines Bambu-Lab-Druckers ein. Speichere – das Gateway startet danach neu.
        </>
      ),
    },
    {
      title: 'Gateway-Status prüfen',
      body: (
        <>
          Auf der{' '}
          <a className="inline-link" href="#/">
            Übersicht <ArrowRight size={13} />
          </a>{' '}
          sollte der Drucker-Link <strong>Verbunden</strong> anzeigen. Die LED am XIAO erlischt, sobald WLAN und Drucker-Verbindung stehen.
        </>
      ),
    },
    {
      title: 'Drucker in Bambu Studio hinzufügen',
      body: (
        <>
          Öffne Bambu Studio → <strong>Vorbereiten</strong> → Drucker-Symbol → <strong>Drucker hinzufügen</strong>. Wähle dein Modell, aktiviere <strong>LAN-Modus</strong> und trage als IP die Gateway-Adresse (<code>{addr}</code>) sowie den Zugangscode deines Druckers ein.
        </>
      ),
    },
    {
      title: 'Loslegen',
      body: (
        <>
          Der Drucker erscheint online. Sende einen Druckauftrag – das Gateway leitet MQTT, Kamera und Dateiübertragung transparent an den echten Drucker weiter.
        </>
      ),
    },
  ];

  return (
    <>
      <PageHeader
        eyebrow="ANLEITUNG · BAMBU STUDIO & ORCASLICER"
        title={
          <>
            In fünf Schritten <span className="accent">verbunden.</span>
          </>
        }
        lead="So richtest du Bambu Studio oder OrcaSlicer über das Gateway ein – ganz ohne Zertifikate oder Cloud-Konto."
      />

      <Card
        eyebrow="VERBINDUNGSDATEN"
        title="Parameter für Clients"
        subtitle="Diese Werte trägst du in Bambu Studio, OrcaSlicer oder lokalen Tools ein."
        action={
          <Button variant="outline" size="sm" icon={<Copy size={14} />} onClick={() => void copy(addr, 'Gateway-Adresse')}>
            Adresse kopieren
          </Button>
        }
      >
        <div className="gw-port-grid">
          <div className="gw-port-card">
            <span className="gw-port-icon"><Monitor size={18} /></span>
            <div className="gw-port-copy">
              <strong>MQTT für Bambu Studio</strong>
              <span className="muted small">TLS-Passthrough, Ende-zu-Ende mit dem Druckerzertifikat</span>
              <code className="gw-port-value">{addr}:8883</code>
            </div>
            <button type="button" className="icon-btn gw-copy-btn" aria-label="MQTT-TLS kopieren" onClick={() => void copy(`${addr}:8883`, 'MQTT-TLS')}>
              <Copy size={14} />
            </button>
          </div>
          <div className="gw-port-card">
            <span className="gw-port-icon"><ShieldCheck size={18} /></span>
            <div className="gw-port-copy">
              <strong>MQTT für lokale Tools</strong>
              <span className="muted small">Unverschlüsselt, gemultiplext über eine Upstream-Verbindung</span>
              <code className="gw-port-value">{addr}:1883</code>
            </div>
            <button type="button" className="icon-btn gw-copy-btn" aria-label="MQTT lokal kopieren" onClick={() => void copy(`${addr}:1883`, 'MQTT lokal')}>
              <Copy size={14} />
            </button>
          </div>
          <div className="gw-port-card">
            <span className="gw-port-icon"><Info size={18} /></span>
            <div className="gw-port-copy">
              <strong>Kamera-Stream</strong>
              <span className="muted small">Ein Upstream, Broadcast an alle lokalen Clients</span>
              <code className="gw-port-value">{addr}:6000</code>
            </div>
            <button type="button" className="icon-btn gw-copy-btn" aria-label="Kamera-Adresse kopieren" onClick={() => void copy(`${addr}:6000`, 'Kamera')}>
              <Copy size={14} />
            </button>
          </div>
          <div className="gw-port-card">
            <span className="gw-port-icon"><Router size={18} /></span>
            <div className="gw-port-copy">
              <strong>FTPS</strong>
              <span className="muted small">Weiterleitung der Dateiübertragung</span>
              <code className="gw-port-value">{addr}:990</code>
            </div>
            <button type="button" className="icon-btn gw-copy-btn" aria-label="FTPS-Adresse kopieren" onClick={() => void copy(`${addr}:990`, 'FTPS')}>
              <Copy size={14} />
            </button>
          </div>
        </div>
        <div className="gw-meta-strip">
          <span><strong>Hostname:</strong> <code>{n.hostname}.local</code></span>
          <span><strong>Modell:</strong> {g.printerModel}</span>
          <span><strong>Drucker-SN:</strong> <code>{g.fakePrinter && !g.printerConfigured ? '—' : k.config?.printer.serial || '—'}</code></span>
          <span><strong>Firmware:</strong> v{m.version}</span>
        </div>
      </Card>

      <div className="two-col">
        <Card eyebrow="EINRICHTUNG" title="Schritt für Schritt" subtitle="Vom ersten Verbinden bis zum ersten Druckauftrag.">
          <ol className="guide-steps">
            {steps.map((step, i) => (
              <li key={step.title} className="guide-step">
                <span className="guide-step-num">{i + 1}</span>
                <div className="guide-step-body">
                  <strong>{step.title}</strong>
                  <p>{step.body}</p>
                </div>
              </li>
            ))}
          </ol>
        </Card>

        <div className="stack-col">
          <Card eyebrow="HINWEIS" title="TLS-Passthrough" action={<Badge tone="accent">Ohne Zertifikat</Badge>}>
            <p className="card-text">
              Port <strong>8883</strong> ist eine transparente TCP-Weiterleitung. Die TLS-Verbindung wird direkt zwischen Bambu Studio und dem echten Drucker ausgehandelt – der Drucker zeigt sein eigenes, von Bambu Lab signiertes Zertifikat. Auf dem Gateway ist <strong>keine Zertifikatsinstallation</strong> nötig.
            </p>
            <Callout tone="info" title="Fake-Printer-Modus">
              Solange keine Verbindung zum echten Drucker besteht, beantwortet das Gateway MQTT-Anfragen von Bambu Studio mit einer Printer-Identität – so bleibt das Gerät in der Druckerliste sichtbar.
            </Callout>
          </Card>

          <Card eyebrow="FEHLERSUCHE" title="Verbindung klappt nicht?">
            <ul className="guide-checks">
              <li><CircleAlert size={14} /> <span><strong>LAN-Modus aktiv?</strong> Einstellungen → Netzwerk → LAN-Modus muss eingeschaltet sein.</span></li>
              <li><CircleAlert size={14} /> <span><strong>Gleiches Netzwerk?</strong> Gateway und Drucker müssen im selben 2,4-GHz-WLAN sein.</span></li>
              <li><CircleAlert size={14} /> <span><strong>Daten korrekt?</strong> Seriennummer und Zugangscode mit den Angaben am Drucker abgleichen.</span></li>
              <li><CircleAlert size={14} /> <span><strong>Falsche IP?</strong> Im Bambu Studio als IP die Gateway-Adresse <code>{addr}</code> eintragen – nicht die des Druckers.</span></li>
              <li><Check size={14} /> <span><strong>Zugangscode:</strong> Immer den Code des Druckers verwenden; das Gateway speichert ihn nur lokal.</span></li>
            </ul>
          </Card>

          <Card eyebrow="DRUCKER-EINSTELLUNGEN" title="Wo finde ich was?">
            <div className="gw-table-wrap">
              <table className="param-table">
                <thead>
                  <tr>
                    <th>Einstellung</th>
                    <th>Fundort am Drucker</th>
                  </tr>
                </thead>
                <tbody>
                  <tr><td>IP-Adresse</td><td>Einstellungen → Netzwerk → IP-Adresse</td></tr>
                  <tr><td>Zugangscode</td><td>Einstellungen → Netzwerk → Zugangscode</td></tr>
                  <tr><td>Seriennummer</td><td>Einstellungen → Allgemein → Geräteinfo</td></tr>
                  <tr><td>LAN-Modus</td><td>Einstellungen → Netzwerk → LAN-Modus (muss AN sein)</td></tr>
                </tbody>
              </table>
            </div>
            <div className="hero-actions">
              <a className="btn btn-primary btn-md" href="#/printer">
                <Printer size={16} />
                <span>Zu den Druckerdaten</span>
              </a>
            </div>
          </Card>
        </div>
      </div>
    </>
  );
}
