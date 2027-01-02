import { useEffect, useState } from 'react';
import { KeyRound, RotateCcw, Save, Server, ShieldCheck } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow, TextField } from '../components/ui';
import { useGateway } from '../lib/store';
import { PRINTER_MODELS } from '../lib/types';

const HOST_RE = /^[A-Za-z0-9][A-Za-z0-9.-]{0,62}$/;
const SERIAL_RE = /^[A-Za-z0-9]{3,31}$/;

function validPrinterHost(raw: string): boolean {
  const host = raw.trim();
  if (!host) return false;
  const ipv4 = /^\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3}$/.test(host);
  if (ipv4) return host.split('.').every((p) => Number(p) >= 0 && Number(p) <= 255);
  if (/^[\d.]+$/.test(host)) return false;
  return HOST_RE.test(host);
}

export function PrinterPage() {
  const k = useGateway();
  const s = k.status;
  const cfg = k.config?.printer;

  const [host, setHost] = useState('');
  const [serial, setSerial] = useState('');
  const [model, setModel] = useState('P1S');
  const [discoveryName, setDiscoveryName] = useState('BambuTagger');
  const [code, setCode] = useState('');
  const [touched, setTouched] = useState(false);
  const [saving, setSaving] = useState(false);

  useEffect(() => {
    if (!cfg) return;
    setHost(cfg.host);
    setSerial(cfg.serial);
    setModel(cfg.model);
    setDiscoveryName(cfg.discoveryName || 'BambuTagger');
  }, [cfg?.host, cfg?.serial, cfg?.model, cfg?.discoveryName]);

  if (!s || !cfg) return <PageLoading />;
  const g = s.gateway;

  const hostError = touched && !host.trim()
    ? 'Bitte IP-Adresse oder Hostname angeben.'
    : touched && !validPrinterHost(host)
      ? 'Ungültige Adresse: IPv4 (z. B. 192.168.1.50) oder Hostname (z. B. drucker.local).'
      : undefined;
  const serialError = touched && !serial.trim()
    ? 'Bitte die Seriennummer des Druckers angeben.'
    : touched && !SERIAL_RE.test(serial.trim())
      ? '3–31 Zeichen, nur Buchstaben und Ziffern.'
      : undefined;
  const canSave = Boolean(host.trim() && serial.trim() && model && !saving);

  const save = async () => {
    setTouched(true);
    if (!validPrinterHost(host) || !SERIAL_RE.test(serial.trim()) || !model) return;
    setSaving(true);
    try {
      const payload: Parameters<typeof k.updatePrinter>[0] = {
        host: host.trim(),
        serial: serial.trim(),
        model,
        discoveryName: discoveryName.trim() || 'BambuTagger',
      };
      if (code.trim()) payload.accessCode = code.trim();
      await k.updatePrinter(payload);
      setCode('');
    } catch {
      /* toast shown by store */
    } finally {
      setSaving(false);
    }
  };

  const resetForm = () => {
    setHost(cfg.host);
    setSerial(cfg.serial);
    setModel(cfg.model);
    setDiscoveryName(cfg.discoveryName || 'BambuTagger');
    setCode('');
    setTouched(false);
  };

  const linkBadge =
    g.printerLink === 'connected' ? (
      <Badge tone="accent" dot>Verbunden</Badge>
    ) : g.printerLink === 'connecting' ? (
      <Badge tone="warning" dot>Verbinde …</Badge>
    ) : (
      <Badge tone={g.printerConfigured ? 'danger' : 'muted'} dot>{g.printerConfigured ? 'Getrennt' : 'Nicht konfiguriert'}</Badge>
    );

  return (
    <>
      <PageHeader
        eyebrow="DRUCKER · LOKALER MQTT-BRIDGE"
        title={
          <>
            Drucker <span className="accent">verbinden.</span>
          </>
        }
        lead="Das LinkBuddy meldet sich als einzelner Client per TLS-MQTT am Drucker an und verteilt Statusdaten, Kamera und Dateiübertragung an alle lokalen Clients."
      />

      <Card
        eyebrow="VERBINDUNGSSTATUS"
        title={g.printerConfigured ? cfg.host || 'Drucker' : 'Noch kein Drucker eingerichtet'}
        action={linkBadge}
      >
        {g.printerConfigured ? (
          <>
            <div className="meta-grid">
              <MetaRow label="Drucker-Adresse" value={cfg.host} mono />
              <MetaRow label="Seriennummer" value={cfg.serial} mono />
              <MetaRow label="Modell" value={cfg.model} />
              <MetaRow label="Druckername (Discovery)" value={cfg.discoveryName || 'BambuTagger'} />
              <MetaRow label="Zugangscode" value={cfg.accessCodeSet ? 'Gespeichert' : 'Nicht gesetzt'} />
              <MetaRow label="Upstream-Link" value={g.printerLink === 'connected' ? 'Verbunden' : g.printerLink === 'connecting' ? 'Verbinde …' : 'Getrennt'} />
              <MetaRow label="Fake-Printer-Modus" value={g.fakePrinter ? 'Aktiv' : 'Inaktiv'} />
            </div>
            {g.printerLink === 'connecting' && (
              <Callout tone="info" title="Verbindung wird aufgebaut …">
                Das LinkBuddy verbindet sich per TLS-MQTT (Port 8883) mit dem Drucker. Das dauert normalerweise wenige Sekunden.
              </Callout>
            )}
            {g.printerLink === 'disconnected' && (
              <Callout tone="danger" title="Keine Verbindung zum Drucker">
                Prüfe IP-Adresse, Seriennummer und Zugangscode sowie den LAN-Only-Modus des Druckers. Bis eine Verbindung steht, antwortet das LinkBuddy im Fake-Printer-Modus auf Anfragen von Bambu Studio.
              </Callout>
            )}
          </>
        ) : (
          <Callout tone="info" title="So verbindet sich das LinkBuddy mit deinem Drucker">
            Trage unten die LAN-Daten deines Bambu-Lab-Druckers ein. Nach dem Speichern startet das LinkBuddy neu und baut die Verbindung selbstständig auf.
          </Callout>
        )}
      </Card>

      <Card
        eyebrow="MANUELLE EINGABE"
        title="Druckerdaten"
        subtitle="Der Zugangscode wird nur auf dem Gerät gespeichert und nie im Klartext an den Browser zurückgegeben."
      >
        <div className="form-grid">
          <TextField
            label="IP-Adresse oder Hostname"
            placeholder="z. B. 192.168.1.50 oder drucker.local"
            value={host}
            onChange={(e) => setHost(e.target.value)}
            error={hostError}
            autoComplete="off"
            spellCheck={false}
          />
          <TextField
            label="Seriennummer (SN)"
            placeholder="z. B. 01P00A123456789"
            value={serial}
            onChange={(e) => setSerial(e.target.value.toUpperCase())}
            error={serialError}
            autoComplete="off"
            spellCheck={false}
            className="mono-input"
          />
          <TextField
            label="Zugangscode"
            type="password"
            placeholder={cfg.accessCodeSet ? '•••••••• (gespeichert)' : '8-stelliger Zugangscode'}
            value={code}
            onChange={(e) => setCode(e.target.value)}
            autoComplete="new-password"
            hint="Leer lassen, um den gespeicherten Code nicht zu ändern."
          />
          <label className="field">
            <span className="field-label">Druckermodell</span>
            <select className="input" value={model} onChange={(e) => setModel(e.target.value)}>
              {PRINTER_MODELS.map((m) => (
                <option key={m} value={m}>
                  {m}
                </option>
              ))}
            </select>
            <span className="field-hint">Wird bei der Printer-Identität gegenüber Bambu Studio verwendet.</span>
          </label>
          <TextField
            label="Druckername für Discovery"
            placeholder="BambuTagger"
            value={discoveryName}
            onChange={(e) => setDiscoveryName(e.target.value)}
            hint="Name für SSDP/mDNS-Discovery (Standard: BambuTagger). Max. 31 druckbare Zeichen."
            autoComplete="off"
            spellCheck={false}
          />
        </div>
        <div className="hero-actions">
          <Button icon={<Save size={16} />} onClick={() => void save()} loading={saving} disabled={!canSave}>
            Speichern &amp; neu starten
          </Button>
          <Button variant="ghost" icon={<RotateCcw size={15} />} onClick={resetForm} disabled={saving}>
            Zurücksetzen
          </Button>
          <span className="muted small">Änderungen werden nach einem Neustart des LinkBuddy aktiv.</span>
        </div>

        <div className="help-grid">
          <div className="help-item">
            <span className="help-icon"><KeyRound size={16} /></span>
            <div>
              <strong>Wo finde ich den Zugangscode?</strong>
              <span className="muted small">Drucker: Einstellungen → Netzwerk → Zugangscode (8 Ziffern). Der LAN-Only-Modus muss aktiviert sein.</span>
            </div>
          </div>
          <div className="help-item">
            <span className="help-icon"><ShieldCheck size={16} /></span>
            <div>
              <strong>Bleibt alles im LAN?</strong>
              <span className="muted small">Ja. Das LinkBuddy spricht ausschließlich mit dem Drucker in deinem lokalen Netzwerk – keine Cloud-Anmeldung nötig.</span>
            </div>
          </div>
          <div className="help-item">
            <span className="help-icon"><Server size={16} /></span>
            <div>
              <strong>Seriennummer finden</strong>
              <span className="muted small">Drucker: Einstellungen → Allgemein → Geräteinfo oder auf dem Typenschild an der Rückseite.</span>
            </div>
          </div>
        </div>
      </Card>
    </>
  );
}
