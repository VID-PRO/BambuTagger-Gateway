import { useEffect, useState } from 'react';
import { ArrowRight, Check, CircleAlert, Copy, Download, Info, Monitor, Printer, Router, ShieldCheck } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, Slider } from '../components/ui';
import { useGateway } from '../lib/store';

export function GuidePage() {
  const k = useGateway();
  const s = k.status;
  const [ledBrightness, setLedBrightness] = useState(k.config?.led?.brightness ?? 20);
  const [savingLed, setSavingLed] = useState(false);

  useEffect(() => {
    if (k.config?.led) setLedBrightness(k.config.led.brightness);
  }, [k.config?.led?.brightness]);

  if (!s) return <PageLoading />;

  const n = s.network;
  const g = s.gateway;
  const m = s.meta;
  const addr = n.staConnected ? n.ip : n.apIp || '192.168.4.1';

  const ledStates = [
    {
      label: 'Orange',
      pattern: 'Dauerlicht',
      meaning: 'Startphase / Boot',
      colorClass: 'led-orange',
      patternClass: '',
    },
    {
      label: 'Blau',
      pattern: 'Atmen (langsamer Puls)',
      meaning: 'Hotspot-/Einrichtungsmodus – kein Heim-WLAN konfiguriert',
      colorClass: 'led-blue',
      patternClass: 'led-breath',
    },
    {
      label: 'Bernstein',
      pattern: 'Langsames Blinken (500 ms)',
      meaning: 'Heim-WLAN konfiguriert, Verbindung wird aufgebaut',
      colorClass: 'led-amber',
      patternClass: 'led-blink-slow',
    },
    {
      label: 'Cyan',
      pattern: 'Dauerlicht',
      meaning: 'WLAN verbunden, Drucker noch nicht konfiguriert',
      colorClass: 'led-cyan',
      patternClass: '',
    },
    {
      label: 'Blau',
      pattern: 'Schnelles Blinken (120 ms)',
      meaning: 'WLAN steht, MQTT-Verbindung zum Drucker wird aufgebaut',
      colorClass: 'led-blue',
      patternClass: 'led-blink-fast',
    },
    {
      label: 'Violett',
      pattern: 'Langsames Blinken (500 ms)',
      meaning: 'Drucker nicht erreichbar – Fake-Printer-Modus aktiv',
      colorClass: 'led-purple',
      patternClass: 'led-blink-slow',
    },
    {
      label: 'Weiß',
      pattern: 'Schnelles Blinken (150 ms)',
      meaning: 'Firmware-Update (OTA) läuft',
      colorClass: 'led-white',
      patternClass: 'led-blink-ota',
    },
    {
      label: 'Grün',
      pattern: 'Dauerlicht',
      meaning: 'Alles verbunden: WLAN und Drucker-MQTT',
      colorClass: 'led-green',
      patternClass: '',
    },
  ];

  const copy = async (text: string, label: string) => {
    try {
      await navigator.clipboard.writeText(text);
      k.toast(`${label} kopiert: ${text}`, 'ok');
    } catch {
      k.toast(`Kopieren nicht möglich: ${text}`, 'info');
    }
  };

  const saveLed = async () => {
    if (savingLed) return;
    setSavingLed(true);
    try {
      await k.updateLed({ brightness: ledBrightness });
    } catch {
      /* toast shown by store */
    } finally {
      setSavingLed(false);
    }
  };

  const steps = [
    {
      title: 'Mit dem LinkBuddy verbinden',
      body: (
        <>
          Verbinde deinen Computer mit dem WLAN <strong>{n.apSsid}</strong> (Passwort <code>987654321</code>) – oder mit demselben Heimnetzwerk wie das LinkBuddy. Öffne anschließend{' '}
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
          und trage IP-Adresse, Zugangscode, Seriennummer und Modell deines Bambu-Lab-Druckers ein. Speichere – das LinkBuddy startet danach neu.
        </>
      ),
    },
    {
      title: 'LinkBuddy-Status prüfen',
      body: (
        <>
          Auf der{' '}
          <a className="inline-link" href="#/">
            Übersicht <ArrowRight size={13} />
          </a>{' '}
          sollte der Drucker-Link <strong>Verbunden</strong> anzeigen. Die Status-LED leuchtet grün, sobald WLAN und Drucker-Verbindung stehen. Alle Farb- und Blinkcodes findest du unten.
        </>
      ),
    },
    {
      title: 'Drucker in Bambu Studio hinzufügen',
      body: (
        <>
          Öffne Bambu Studio → <strong>Vorbereiten</strong> → Drucker-Symbol → <strong>Drucker hinzufügen</strong>. Das LinkBuddy wird per SSDP/mDNS als Bambu-Drucker erkannt. Alternativ wählst du dein Modell, aktivierst den <strong>LAN-Modus</strong> und trägst als IP die LinkBuddy-Adresse (<code>{addr}</code>) sowie den Zugangscode deines Druckers ein. Als Seriennummer funktionieren sowohl die LinkBuddy- als auch die Drucker-Seriennummer. Falls Studio die Verbindung mit <code>code=-1</code> abbricht, führe zuerst das <strong>Zertifikat-Skript</strong> rechts aus und starte Bambu Studio neu.
        </>
      ),
    },
    {
      title: 'Loslegen',
      body: (
        <>
          Der Drucker erscheint online. Sende einen Druckauftrag – das LinkBuddy bündelt MQTT über eine gemeinsame Upstream-Verbindung und leitet Kamera sowie Dateiübertragung an den echten Drucker weiter.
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
        lead="So richtest du Bambu Studio oder OrcaSlicer über das LinkBuddy ein – ganz ohne Cloud-Konto. Das LinkBuddy wird per SSDP/mDNS als Bambu-Drucker erkannt."
      />

      <Card
        eyebrow="VERBINDUNGSDATEN"
        title="Parameter für Clients"
        subtitle="Diese Werte trägst du in Bambu Studio, OrcaSlicer oder lokalen Tools ein."
        action={
          <Button variant="outline" size="sm" icon={<Copy size={14} />} onClick={() => void copy(addr, 'LinkBuddy-Adresse')}>
            Adresse kopieren
          </Button>
        }
      >
        <div className="gw-port-grid">
          <div className="gw-port-card">
            <span className="gw-port-icon"><Monitor size={18} /></span>
            <div className="gw-port-copy">
              <strong>MQTT für Bambu Studio</strong>
              <span className="muted small">TLS, vom LinkBuddy terminiert (eigenes Bambu-Zertifikat)</span>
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
              <span className="muted small">TLS-Proxy inkl. Passiv-Datenkanal</span>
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
          <Card
            eyebrow="ZERTIFIKAT"
            title="LinkBuddy-Vertrauen automatisch einrichten"
            subtitle="Bambu Studio prüft das TLS-Zertifikat des LinkBuddy."
            action={
              <Badge tone="accent">
                <Download size={12} /> Download
              </Badge>
            }
          >
            <p className="card-text">
              Das Windows-Skript lädt die LinkBuddy-CA von <code>http://{addr}/ca.pem</code> und trägt sie automatisch in
              Bambu Studio und OrcaSlicer ein. Vorhandene <code>printer.cer</code>-Dateien werden vorher gesichert.
            </p>
            <div className="hero-actions">
              <a className="btn btn-primary btn-md" href="/trust-linkbuddy.cmd" download="trust-linkbuddy.cmd">
                <Download size={16} />
                <span>Windows-Skript herunterladen (.cmd)</span>
              </a>
              <a className="inline-link" href="/trust-linkbuddy.ps1" download="trust-linkbuddy.ps1">
                PowerShell-Skript (.ps1) <ArrowRight size={13} />
              </a>
            </div>
            <p className="muted small" style={{ marginTop: 10 }}>
              Heruntergeladene <code>.cmd</code>-Datei per Doppelklick starten und die UAC-Abfrage bestätigen. Danach
              Bambu Studio bzw. OrcaSlicer vollständig neu starten und erneut mit dem LinkBuddy verbinden.
            </p>
          </Card>

          <Card eyebrow="HINWEIS" title="TLS, Discovery & Topics" action={<Badge tone="accent">LinkBuddy-Zertifikat</Badge>}>
            <p className="card-text">
              Port <strong>8883</strong> terminiert TLS direkt im LinkBuddy mit einer beim ersten Start erzeugten, Bambu-ähnlichen Zertifikatskette (CA unter <code>/ca.pem</code>). Port <strong>1883</strong> ist unverschlüsselt für lokale Tools. Das LinkBuddy meldet sich per SSDP und mDNS als Bambu-Drucker an; in MQTT-Topics (<code>device/&lt;SN&gt;/report</code>) werden sowohl LinkBuddy- als auch Drucker-Seriennummer akzeptiert.
            </p>
            <Callout tone="info" title="Fake-Printer-Modus">
              Solange keine Verbindung zum echten Drucker besteht, beantwortet das LinkBuddy MQTT-Anfragen von Bambu Studio mit einer Printer-Identität – so bleibt das Gerät in der Druckerliste sichtbar. Die Status-LED blinkt dann violett.
            </Callout>
          </Card>

          <Card eyebrow="FEHLERSUCHE" title="Verbindung klappt nicht?">
            <ul className="guide-checks">
              <li><CircleAlert size={14} /> <span><strong>LAN-Modus aktiv?</strong> Einstellungen → Netzwerk → LAN-Modus muss eingeschaltet sein.</span></li>
              <li><CircleAlert size={14} /> <span><strong>Gleiches Netzwerk?</strong> LinkBuddy und Drucker müssen im selben 2,4-GHz-WLAN sein.</span></li>
              <li><CircleAlert size={14} /> <span><strong>Daten korrekt?</strong> Seriennummer und Zugangscode mit den Angaben am Drucker abgleichen.</span></li>
              <li><CircleAlert size={14} /> <span><strong>Falsche IP?</strong> Im Bambu Studio als IP die LinkBuddy-Adresse <code>{addr}</code> eintragen – nicht die des Druckers.</span></li>
              <li><CircleAlert size={14} /> <span><strong>Fehler code=-1?</strong> Das LinkBuddy-Zertifikat muss einmal in Bambu Studio eingetragen sein – dafür das Zertifikat-Skript herunterladen, ausführen und Studio neu starten.</span></li>
              <li><Check size={14} /> <span><strong>Zugangscode:</strong> Immer den Code des Druckers verwenden; das LinkBuddy speichert ihn nur lokal.</span></li>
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

      <Card
        eyebrow="STATUS-LED"
        title="RGB-LED-Codes"
        subtitle="Farbe und Blinkmuster der Onboard-LED zeigen jederzeit den LinkBuddy-Zustand."
      >
        <div className="led-code-grid">
          {ledStates.map((led) => (
            <div className="led-code-item" key={`${led.label}-${led.pattern}`}>
              <span className={`led-swatch ${led.colorClass} ${led.patternClass}`} aria-hidden="true" />
              <div className="led-code-copy">
                <strong>{led.label}</strong>
                <span className="led-pattern">{led.pattern}</span>
                <span className="led-meaning">{led.meaning}</span>
              </div>
            </div>
          ))}
        </div>
        <div className="led-brightness">
          <Slider
            label="Helligkeit der Status-LED"
            value={ledBrightness}
            min={0}
            max={100}
            format={(v) => `${v} %`}
            onChange={setLedBrightness}
            hint="0 % schaltet die LED aus. Die Änderung wird sofort ohne Neustart übernommen."
          />
          <div className="hero-actions">
            <Button icon={<Check size={15} />} onClick={() => void saveLed()} loading={savingLed}>
              Helligkeit speichern
            </Button>
            <span className="muted small">Gespeichert: {k.config?.led?.brightness ?? 20} %</span>
          </div>
        </div>
        <p className="led-footnote">
          Die WS2812-LED sitzt standardmäßig auf GPIO48. Die Helligkeit stellst du hier direkt im Web-UI ein (0–100 %, sofort wirksam, ohne Neustart); Pin und Standardwert stehen in <code>src/config.h</code>.
        </p>
      </Card>
    </>
  );
}
