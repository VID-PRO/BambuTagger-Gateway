import { useCallback, useEffect, useRef, useState } from 'react';
import {
  CloudDownload,
  Cpu,
  FileUp,
  HardDrive,
  RefreshCw,
  RotateCcw,
  ShieldAlert,
  Terminal,
  UploadCloud,
} from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow, Modal, ProgressBar, TextField, Toggle } from '../components/ui';
import { formatBytes, formatUptime } from '../lib/format';
import { useGateway } from '../lib/store';
import type { LogLine, ReleaseInfo } from '../lib/types';

const sleep = (ms: number) => new Promise<void>((r) => window.setTimeout(r, ms));
const MAX_FW_BYTES = 3 * 1024 * 1024;

type OtaPhase = 'idle' | 'uploading' | 'installing' | 'done' | 'error';
type GhPhase = 'idle' | 'checking' | 'starting' | 'installing' | 'done' | 'error';

export function FirmwarePage() {
  const k = useGateway();
  const s = k.status;

  const [file, setFile] = useState<File | null>(null);
  const [fileError, setFileError] = useState<string | null>(null);
  const [phase, setPhase] = useState<OtaPhase>('idle');
  const [progress, setProgress] = useState(0);
  const [otaError, setOtaError] = useState<string | null>(null);
  const [dragging, setDragging] = useState(false);
  const fileRef = useRef<HTMLInputElement>(null);

  const [release, setRelease] = useState<ReleaseInfo | null>(null);
  const [ghPhase, setGhPhase] = useState<GhPhase>('idle');
  const [ghError, setGhError] = useState<string | null>(null);

  const [rebootOpen, setRebootOpen] = useState(false);
  const [resetOpen, setResetOpen] = useState(false);
  const [resetText, setResetText] = useState('');
  const [resetting, setResetting] = useState(false);

  const [logs, setLogs] = useState<LogLine[] | null>(null);
  const [logsLoading, setLogsLoading] = useState(false);
  const [logsAuto, setLogsAuto] = useState(true);
  const [logsError, setLogsError] = useState<string | null>(null);
  const logBoxRef = useRef<HTMLPreElement>(null);

  const loadLogs = useCallback(async () => {
    setLogsLoading(true);
    setLogsError(null);
    try {
      const lines = await k.getLogs();
      setLogs(lines);
    } catch (e) {
      setLogsError(e instanceof Error ? e.message : String(e));
    } finally {
      setLogsLoading(false);
    }
  }, [k]);

  const checkRelease = useCallback(
    async (silent = false) => {
      if (!silent) setGhError(null);
      setGhPhase((p) => (p === 'installing' || p === 'starting' ? p : 'checking'));
      try {
        const r = await k.checkRelease();
        setRelease(r);
        if (r.tag === '?') {
          const reason = r.error ? `: ${r.error}` : '';
          if (!silent) setGhError(`GitHub-Release konnte nicht abgefragt werden${reason}`);
          else setGhError(`Release-Prüfung nicht möglich${reason}`);
        } else {
          setGhError(null);
        }
        setGhPhase((p) => (p === 'installing' || p === 'starting' ? p : 'idle'));
      } catch (e) {
        setGhError(e instanceof Error ? e.message : String(e));
        setGhPhase((p) => (p === 'installing' || p === 'starting' ? p : 'error'));
      }
    },
    [k],
  );

  useEffect(() => {
    void loadLogs();
    void checkRelease(true);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  useEffect(() => {
    if (!logsAuto) return;
    const t = window.setInterval(() => {
      if (!document.hidden) void loadLogs();
    }, 3000);
    return () => window.clearInterval(t);
  }, [logsAuto, loadLogs]);

  useEffect(() => {
    if (logBoxRef.current) logBoxRef.current.scrollTop = logBoxRef.current.scrollHeight;
  }, [logs]);

  if (!s) return <PageLoading />;
  const m = s.meta;
  const heapUsed = m.heapTotal - m.heapFree;
  const psramUsed = m.psramTotal - m.psramFree;
  const busy = phase === 'uploading' || phase === 'installing' || ghPhase === 'starting' || ghPhase === 'installing';

  const pickFile = (f: File | null | undefined) => {
    setOtaError(null);
    setFileError(null);
    if (!f) return;
    if (!f.name.toLowerCase().endsWith('.bin')) {
      setFile(null);
      setFileError('Bitte eine Firmware-Datei im .bin-Format auswählen.');
      return;
    }
    if (f.size > MAX_FW_BYTES) {
      setFile(null);
      setFileError(`Die Datei ist ${formatBytes(f.size)} groß – maximal ${formatBytes(MAX_FW_BYTES)} sind möglich.`);
      return;
    }
    setFile(f);
    if (phase === 'done' || phase === 'error') {
      setPhase('idle');
      setProgress(0);
    }
  };

  const waitForDevice = async (minWaitMs: number): Promise<void> => {
    const backend = k.backend;
    if (!backend) throw new Error('Backend nicht bereit');
    const t0 = Date.now();
    let sawOffline = false;
    let deviceError: string | null = null;
    await sleep(1200);
    while (Date.now() - t0 < 120000) {
      try {
        const st = await backend.getStatus();
        if (st.ota.error) {
          deviceError = st.ota.error;
          break;
        }
        if (sawOffline || k.mode === 'demo' || Date.now() - t0 > minWaitMs) break;
      } catch {
        sawOffline = true;
      }
      await sleep(800);
    }
    if (deviceError) throw new Error(deviceError);
    if (Date.now() - t0 >= 120000) {
      throw new Error('Das LinkBuddy hat sich nach dem Update nicht wieder gemeldet. Bitte Strom prüfen und die Seite neu laden.');
    }
    await k.refresh();
  };

  const startOta = async () => {
    if (!file || !k.backend) return;
    setPhase('uploading');
    setProgress(0);
    setOtaError(null);
    try {
      await k.uploadFirmware(file, (p) => setProgress(p));
      setProgress(100);
      setPhase('installing');
      await waitForDevice(6500);
      setPhase('done');
      setFile(null);
      k.toast('Firmware-Update erfolgreich abgeschlossen', 'ok');
      void loadLogs();
    } catch (e) {
      setOtaError(e instanceof Error ? e.message : String(e));
      setPhase('error');
    }
  };

  const installFromGithub = async () => {
    setGhError(null);
    setGhPhase('starting');
    try {
      await k.updateFromGithub();
      setGhPhase('installing');
      await waitForDevice(12000);
      setGhPhase('done');
      setRelease((r) => (r ? { ...r, update: false } : r));
      k.toast('Firmware-Update von GitHub erfolgreich abgeschlossen', 'ok');
      void loadLogs();
    } catch (e) {
      setGhError(e instanceof Error ? e.message : String(e));
      setGhPhase('error');
      void k.refresh();
      void loadLogs();
    }
  };

  const doReset = async () => {
    if (resetText.trim().toUpperCase() !== 'RESET') return;
    setResetting(true);
    try {
      await k.factoryReset();
      setResetOpen(false);
      setResetText('');
    } finally {
      setResetting(false);
    }
  };

  const ghStatusText =
    ghPhase === 'starting'
      ? 'Verbindung zu GitHub wird aufgebaut …'
      : ghPhase === 'installing'
        ? 'Update wird geladen und geschrieben, LinkBuddy startet neu …'
        : '';

  return (
    <>
      <PageHeader
        eyebrow="FIRMWARE · OTA & DIAGNOSE"
        title={
          <>
            Aktuell bleiben. <span className="accent">Ohne USB-Kabel.</span>
          </>
        }
        lead="Aktualisiere die Firmware direkt aus GitHub oder lade eine .bin-Datei hoch. Prüfe Speicher und Laufzeit oder starte das LinkBuddy neu."
      />

      <div className="two-col">
        <Card eyebrow="SYSTEM" title="Gerät & Version" action={<Badge tone="accent">v{m.version}</Badge>}>
          <div className="meta-grid">
            <MetaRow label="Firmware" value={`BambuTagger-LinkBuddy ${m.version}`} />
            <MetaRow label="Build" value={m.build} mono />
            <MetaRow label="Prozessor" value={m.chip} />
            <MetaRow label="MAC-Adresse" value={m.mac} mono />
            <MetaRow label="Laufzeit" value={formatUptime(m.uptimeSec)} />
            <MetaRow label="Hostname" value={`${s.network.hostname}.local`} />
          </div>
        </Card>

        <Card eyebrow="RESSOURCEN" title="Speicher">
          <div className="res-list">
            <div className="res-row">
              <div className="res-head">
                <span><Cpu size={14} /> Interner RAM</span>
                <span className="mono small">{formatBytes(heapUsed)} / {formatBytes(m.heapTotal)}</span>
              </div>
              <ProgressBar value={heapUsed} max={m.heapTotal} tone={heapUsed / m.heapTotal > 0.85 ? 'warning' : 'accent'} />
            </div>
            <div className="res-row">
              <div className="res-head">
                <span><HardDrive size={14} /> PSRAM</span>
                <span className="mono small">{formatBytes(psramUsed)} / {formatBytes(m.psramTotal)}</span>
              </div>
              <ProgressBar value={psramUsed} max={m.psramTotal} tone={psramUsed / m.psramTotal > 0.85 ? 'warning' : 'accent'} />
            </div>
            <div className="res-row">
              <div className="res-head">
                <span><FileUp size={14} /> App-Partition</span>
                <span className="mono small">{formatBytes(m.flashUsed)} / {formatBytes(m.flashTotal)}</span>
              </div>
              <ProgressBar value={m.flashUsed} max={m.flashTotal} tone="accent" />
            </div>
          </div>
        </Card>
      </div>

      <Card
        eyebrow="GITHUB-RELEASE"
        title="Ein-Klick-Update"
        subtitle="Prüft das neueste Release auf GitHub und installiert die Firmware direkt auf dem LinkBuddy."
        action={
          <Button
            variant="outline"
            size="sm"
            icon={<RefreshCw size={14} />}
            onClick={() => void checkRelease()}
            loading={ghPhase === 'checking'}
            disabled={busy}
          >
            Erneut prüfen
          </Button>
        }
      >
        <div className="rel-row">
          <div className="rel-versions">
            <div className="rel-version">
              <span className="field-label">Installiert</span>
              <strong>v{m.version}</strong>
            </div>
            <div className="rel-version">
              <span className="field-label">Neuestes Release</span>
              <strong className="tone-text-accent">{release && release.tag !== '?' ? release.tag : ghPhase === 'checking' ? 'Prüfe …' : '—'}</strong>
            </div>
            {release && release.tag !== '?' && ghPhase !== 'checking' && (
              <Badge tone={release.update ? 'warning' : 'accent'} dot>
                {release.update ? 'Update verfügbar' : 'Aktuell'}
              </Badge>
            )}
          </div>
          {ghStatusText && (
            <div className="ota-progress">
              <div className="slider-head">
                <span className="field-label">{ghStatusText}</span>
                <span className="slider-value">Bitte warten</span>
              </div>
              <ProgressBar value={100} tone="accent" />
            </div>
          )}
          {ghError && (
            <Callout tone={ghPhase === 'error' ? 'danger' : 'warning'} title="GitHub-Update nicht möglich">
              {ghError}
            </Callout>
          )}
          {ghPhase === 'error' && (
            <Callout tone="warning" title="Update fehlgeschlagen">
              Prüfe die WLAN-Verbindung und versuche es erneut – oder lade eine Firmware-Datei manuell hoch.
            </Callout>
          )}
          {ghPhase === 'done' && (
            <Callout tone="success" title="Update abgeschlossen">
              Das LinkBuddy läuft mit der neuen Firmware. Deine Einstellungen bleiben erhalten.
            </Callout>
          )}
        </div>
        <div className="hero-actions">
          <Button
            icon={<CloudDownload size={16} />}
            onClick={() => void installFromGithub()}
            loading={ghPhase === 'starting' || ghPhase === 'installing'}
            disabled={busy || !release || release.tag === '?' || !release.update}
          >
            {ghPhase === 'starting' || ghPhase === 'installing'
              ? 'Update läuft …'
              : release?.update && release.tag !== '?'
                ? `Version ${release.tag} installieren`
                : 'Kein Update verfügbar'}
          </Button>
          <span className="muted small">Nur mit verbundenem WLAN möglich. Ein Downgrade ist nicht vorgesehen.</span>
        </div>
        <div className="callout callout-info">
          <span className="callout-icon"><ShieldAlert size={16} /></span>
          <div className="callout-body">
            <div className="callout-text">
              Das Update wird von GitHub (<code>VID-PRO/BambuTagger-LinkBuddy</code>) geladen, geprüft und in die freie OTA-Partition geschrieben. Das LinkBuddy startet danach automatisch neu.
            </div>
          </div>
        </div>
      </Card>

      <Card
        eyebrow="FIRMWARE-UPDATE"
        title="Manuelles OTA-Update"
        subtitle="Lade eine passende firmware.bin (z. B. aus einem GitHub-Release) hoch. Das Gerät prüft das Abbild, schreibt es in die freie Partition und startet neu."
        className={dragging ? 'is-dragging' : ''}
        onDragOver={(e) => {
          e.preventDefault();
          setDragging(true);
        }}
        onDragLeave={() => setDragging(false)}
        onDrop={(e) => {
          e.preventDefault();
          setDragging(false);
          pickFile(e.dataTransfer.files?.[0]);
        }}
      >
        <input
          ref={fileRef}
          type="file"
          accept=".bin,application/octet-stream"
          hidden
          onChange={(e) => {
            pickFile(e.target.files?.[0]);
            e.target.value = '';
          }}
        />
        <div className="ota-layout">
          <div className="ota-drop">
            <UploadCloud size={26} />
            <strong>{file ? file.name : 'Firmware-Datei hierher ziehen'}</strong>
            <span className="muted small">{file ? formatBytes(file.size) : 'oder auswählen (.bin, max. 3 MB)'}</span>
            <Button variant="outline" size="sm" onClick={() => fileRef.current?.click()} disabled={busy}>
              {file ? 'Andere Datei wählen' : 'Datei auswählen'}
            </Button>
          </div>
          <div className="ota-side">
            {fileError && (
              <Callout tone="danger" title="Datei nicht geeignet">
                {fileError}
              </Callout>
            )}
            {otaError && (
              <Callout tone="danger" title="Update fehlgeschlagen">
                {otaError}
              </Callout>
            )}
            {phase === 'done' && (
              <Callout tone="success" title="Update abgeschlossen">
                Das LinkBuddy läuft mit der neuen Firmware. Deine Einstellungen bleiben erhalten.
              </Callout>
            )}
            {(phase === 'uploading' || phase === 'installing') && (
              <div className="ota-progress">
                <div className="slider-head">
                  <span className="field-label">{phase === 'uploading' ? 'Wird übertragen …' : 'Wird installiert, LinkBuddy startet neu …'}</span>
                  <span className="slider-value">{phase === 'uploading' ? `${progress}%` : 'Bitte warten'}</span>
                </div>
                <ProgressBar value={phase === 'uploading' ? progress : 100} tone="accent" />
              </div>
            )}
            <ul className="ota-notes">
              <li>Das LinkBuddy während des Updates nicht vom Strom trennen.</li>
              <li>Die Firmware wird vor dem Schreiben geprüft; ein beschädigtes Abbild wird abgelehnt.</li>
              <li>Nach dem Neustart ist das LinkBuddy unter derselben Adresse erreichbar.</li>
            </ul>
            <Button
              icon={<FileUp size={16} />}
              onClick={() => void startOta()}
              loading={phase === 'uploading' || phase === 'installing'}
              disabled={!file || busy}
            >
              {phase === 'uploading' ? 'Übertrage …' : phase === 'installing' ? 'Installiere …' : 'Firmware installieren'}
            </Button>
          </div>
        </div>
        {dragging && (
          <div className="drop-overlay">
            <UploadCloud size={22} /> Firmware hier ablegen
          </div>
        )}
      </Card>

      <div className="two-col">
        <Card eyebrow="NEUSTART" title="Gerät neu starten" subtitle="Beendet alle Verbindungen und startet das LinkBuddy neu. Einstellungen bleiben erhalten.">
          <div className="danger-actions">
            <Button variant="outline" icon={<RotateCcw size={16} />} onClick={() => setRebootOpen(true)}>
              Neustart
            </Button>
            <Button variant="danger-ghost" icon={<ShieldAlert size={16} />} onClick={() => setResetOpen(true)}>
              Werkseinstellungen
            </Button>
          </div>
          <p className="field-hint">
            Ein Werksreset löscht WLAN- und Druckerdaten. Danach startet das LinkBuddy im Hotspot-Modus mit der Adresse <code>192.168.4.1</code>.
          </p>
        </Card>

        <Card
          eyebrow="PROTOKOLL"
          title="Systemprotokoll"
          subtitle="Die letzten Ereignisse seit dem Start – hilfreich bei der Fehlersuche."
          action={
            <Button variant="ghost" size="sm" icon={<RefreshCw size={14} />} onClick={() => void loadLogs()} loading={logsLoading}>
              Aktualisieren
            </Button>
          }
        >
          <div className="log-toolbar">
            <Toggle label="Automatisch aktualisieren" checked={logsAuto} onChange={setLogsAuto} />
            <span className="muted small inline-flex gap-xs"><Terminal size={13} /> {logs ? `${logs.length} Zeilen` : '–'}</span>
          </div>
          {logsError && <Callout tone="danger" title="Protokoll nicht verfügbar">{logsError}</Callout>}
          <pre className="log-view" ref={logBoxRef}>
            {logs === null
              ? 'Lade Protokoll …'
              : logs.length === 0
                ? 'Noch keine Einträge.'
                : logs
                    .map((l) => `[${String(Math.floor(l.t)).padStart(5, ' ')}s] ${l.level}  ${l.msg}`)
                    .join('\n')}
          </pre>
        </Card>
      </div>

      <Modal
        open={rebootOpen}
        title="LinkBuddy neu starten?"
        onClose={() => setRebootOpen(false)}
        footer={
          <>
            <Button variant="ghost" onClick={() => setRebootOpen(false)}>
              Abbrechen
            </Button>
            <Button
              icon={<RotateCcw size={16} />}
              onClick={() => {
                setRebootOpen(false);
                void k.reboot();
              }}
            >
              Jetzt neu starten
            </Button>
          </>
        }
      >
        <p>Das LinkBuddy ist für einige Sekunden nicht erreichbar. Die Web-Oberfläche verbindet sich danach automatisch wieder.</p>
      </Modal>

      <Modal
        open={resetOpen}
        title="Auf Werkseinstellungen zurücksetzen?"
        onClose={() => {
          setResetOpen(false);
          setResetText('');
        }}
        footer={
          <>
            <Button
              variant="ghost"
              onClick={() => {
                setResetOpen(false);
                setResetText('');
              }}
            >
              Abbrechen
            </Button>
            <Button variant="danger" icon={<ShieldAlert size={16} />} disabled={resetText.trim().toUpperCase() !== 'RESET'} loading={resetting} onClick={() => void doReset()}>
              Alles löschen &amp; zurücksetzen
            </Button>
          </>
        }
      >
        <p>
          Dabei werden <strong>WLAN-Zugang, Druckerdaten und Hostname</strong> unwiderruflich gelöscht. Das LinkBuddy startet anschließend im Hotspot-Modus mit dem Standard-Hostnamen <code>bambutagger-linkbuddy</code>.
        </p>
        <TextField
          label="Zur Bestätigung RESET eingeben"
          placeholder="RESET"
          value={resetText}
          onChange={(e) => setResetText(e.target.value)}
          autoComplete="off"
          spellCheck={false}
        />
      </Modal>
    </>
  );
}
