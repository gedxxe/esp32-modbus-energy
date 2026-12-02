import LoRaControls from "../components/LoRaControls.jsx";
import AdaptiveLoRaControls from "../components/AdaptiveLoRaControls.jsx";
// ESP-IDF esp_reset_reason_t names, shown next to the numeric code.
const RESET_NAMES=["unknown","power-on","external pin","software restart","panic","interrupt watchdog","task watchdog","watchdog","deep sleep","brownout","SDIO","USB","JTAG","eFuse","power glitch","CPU lockup"];
import { deviceFetch } from "../request.js";
import DeviceClock from "../components/DeviceClock.jsx";
import { useEffect, useState } from "react";
import ProcessMonitor from "../components/ProcessMonitor.jsx";
import DisplayControls from "../components/DisplayControls.jsx";
import NetworkControls from "../components/NetworkControls.jsx";
import LedControls from "../components/LedControls.jsx";
import Icon from "../components/Icon.jsx";
import { useText } from "../ui.js";
import { validHistory, validRecoveryView, validUnitView } from "../validation.js";

export default function DeviceRecords({ device }) {
  const { t, number } = useText();
  const s = device.data;
  const flow = s?.meterSource?.ready && s.meterSource.mode === "flow";
  const [history, setHistory] = useState([]);
  const [selected, setSelected] = useState("");
  const [historyError, setHistoryError] = useState(false);
  const [storageReport, setStorageReport] = useState("");
  const [storageReportStatus, setStorageReportStatus] = useState("");
  const [inspectingStorage, setInspectingStorage] = useState(false);
  async function copyStorageReport() {
    setInspectingStorage(true);
    setStorageReport("");
    setStorageReportStatus("");
    try {
      const response = await deviceFetch(`/api/storage/inspect?token=${encodeURIComponent(s.token)}`, { cache: "no-store" });
      if (!response.ok) throw new Error("inspect");
      const report = JSON.stringify(await response.json(), null, 2);
      try {
        await navigator.clipboard.writeText(report);
        setStorageReportStatus("storage_report_copied");
      } catch {
        setStorageReport(report);
      }
    } catch {
      setStorageReportStatus("storage_inspect_failed");
    } finally {
      setInspectingStorage(false);
    }
  }
  useEffect(() => {
    let alive = true;
    let controller;
    const load = async () => {
      controller = new AbortController();

      try {
        const response = await deviceFetch("/api/history", {
          cache: "no-store",
          signal: controller.signal,
        });
        if (!response.ok) throw new Error("history");
        const rows = await response.json();
        if (!validHistory(rows)) throw new Error("history");
        if (alive) {
          setHistory(rows);
          setHistoryError(false);
          setSelected((value) =>
            rows.some((row) => String(row.day) === value)
              ? value
              : String(rows[0]?.day || ""),
          );
        }
      } catch {
        if (alive) setHistoryError(true);
      }
    };
    load();
    const timer = setInterval(load, 60000);
    return () => {
      alive = false;
      clearInterval(timer);
      controller?.abort();
    };
  }, []);
  const blocked = device.pending || !device.fresh;
  const storage = s?.storageRecovery;
  const formatting = storage?.formatting === true || storage?.retryResult === "formatting";
  const storageUnavailable = storage?.mounted === false && storage.partitionFound;
  const stats = [
    ["crc_errors", s?.crcErrors],
    ["timeouts", s?.timeouts],
    ["rejected", s?.rejected],
    ["heap", s ? `${number(s.heap / 1024, 0)} KB` : null],
    ...(flow ? [] : [["ratio_label", s?.ratios ? number(s.ratio) : null]]),
    [
      "uptime",
      s
        ? `${Math.floor(s.uptime / 3600)}h ${Math.floor(s.uptime / 60) % 60}m`
        : null,
    ],
  ];
  return (
    <div className="device-columns">
      <section className="panel">
        <h2 className="panel-title"><Icon name="device" size={23}/>{t("diagnostics")}</h2>
        {validUnitView(s?.unit)&&<div id="unit-info" className="hint"><h3 className="panel-title"><Icon name="device" size={20}/>{t("unit_title")}</h3>
          <dl className="metrics"><div><dt>{t("unit_id")}</dt><dd className="mono">{s.unit.id||t("unit_unavailable")}</dd></div><div><dt>{t("unit_hostname")}</dt><dd>{s.unit.hostname}</dd></div></dl>
          {(s.unit.meterSettingsDegraded||s.unit.networkSettingsDegraded)&&<p id="unit-settings-warning">{t("unit_settings_degraded")}</p>}
          <p>{flow ? t("reader_active", { mode: t("reader_flow") }) : t(s.unit.meterConfigured?"unit_config_saved":"config_required")}</p><p className="small mono">{t("unit_generations",{meter:s.unit.meterConfigGeneration,network:s.unit.networkConfigGeneration})}</p>
        </div>}
        <dl className="metrics">
          {stats.map(([key, value]) => (
            <div key={key}>
              <dt>{t(key)}</dt>
              <dd>{value ?? "—"}</dd>
            </div>
          ))}
        </dl>
        {validRecoveryView(s?.recovery)&&<div className="hint"><h3 className="panel-title"><Icon name="shield" size={20}/>{t("recovery_title")}</h3><p>{t("recovery_summary",{code:`${s.recovery.resetCode} (${RESET_NAMES[s.recovery.resetCode]||"?"})`,source:s.recovery.source,nvs:t(s.recovery.nvsVerified?"recovery_yes":"recovery_no"),fs:t(s.recovery.fsVerified?"recovery_yes":"recovery_no")})}</p><p><a id="boot-history" href="/api/crash" target="_blank" rel="noopener">{t("crash_history")}</a></p></div>}
        {s?.recovery?.crash&&<div className="hint" id="crash-report"><h3 className="panel-title"><Icon name="shield" size={20}/>{t("crash_title")}</h3>
          <p>{t("crash_summary",{task:s.recovery.crash.task||"?",pc:s.recovery.crash.pc,reason:s.recovery.crash.reason||""})}</p>
          {s.recovery.crash.backtrace&&<><p>{t("crash_trace_hint",{elf:s.recovery.crash.elf||"?"})}</p><code className="crash-trace">{s.recovery.crash.backtrace}</code></>}
          <p>{t("crash_ap_note")}</p>
          <div className="actions">
            <a id="crash-download" className="button" href={`/api/crash/download?token=${encodeURIComponent(s.token||"")}`} download>{t("crash_download")}</a>
            <button id="crash-erase" className="button" disabled={blocked}
              onClick={() => window.confirm(t("crash_erase_confirm")) && device.act("/api/crash/erase", { confirm: "erase" })}>{t("crash_erase")}</button>
          </div>
        </div>}
        <div className="error-detail">
          {t("last_error")}
          <code>{s?.error_code ? t(s.error_code) : s?.error || "—"}</code>
        </div>
        <div className="actions">
          <button
            id="mute"
            className="button"
            disabled={blocked}
            onClick={() => device.act("/api/mute")}
          >
            {t(s?.muted ? "unmute" : "mute")}
          </button>
        </div>
        <div className="hint">
          <h3 className="panel-title"><Icon name="storage" size={20}/>{t("format_help")}</h3>
          <p id="storage-state" style={{ marginTop: 8 }}><strong>{t(storage?.mounted === false ? "storage_failed" : "storage_ok")}</strong>
            {formatting || storage?.retryAttempts > 0 ? ` · ${t(formatting ? "formatting" : storage.retryResult)}` : ""}</p>
          <p>{t("format_note")}</p>
          <div className="actions">
            {storageUnavailable && !storage.retrySucceeded && <>
              <button id="storage-remount" className="button" disabled={blocked || formatting} onClick={() => device.act("/api/storage/retry")}>{t("storage_remount")}</button>
              {(formatting || storage.retryResult === "mount_probe_failed") && <button id="storage-format" className="button" disabled={blocked || formatting}
                onClick={() => window.prompt(t("storage_format_prompt")) === "FORMAT" && device.act("/api/storage/format", { confirm: "FORMAT" })}>{t("storage_format")}</button>}
            </>}
            {storageUnavailable && <button id="storage-copy-report" className="button" disabled={blocked || formatting || inspectingStorage || !s.token}
              onClick={copyStorageReport}>{t("storage_copy_report")}</button>}
            <button id="device-restart" className="button" disabled={blocked || formatting}
              onClick={() => window.confirm(t("storage_restart_confirm")) && device.act("/api/device/restart", { confirm: "restart" })}>{t("storage_restart")}</button>
          </div>
          {storageReportStatus && <p role="status">{t(storageReportStatus)}</p>}
          {storageReport && <pre id="storage-report" style={{ whiteSpace: "pre-wrap" }} tabIndex={0}>{storageReport}</pre>}
        </div>
      </section>
      <div className="device-right">
        <NetworkControls device={device} />
        <AdaptiveLoRaControls device={device} />
        <LoRaControls device={device} />
        <DisplayControls device={device} />
        {s?.led?.available && <LedControls device={device} />}
        <section className="panel">
          <h2>{t("clock_title")}</h2>
          <p>{t("clock_intro")}</p>
          <div className="secondary-number mono">
            <DeviceClock device={device} /> <small>WIB</small>
          </div>
          <div className="actions">
            <button
              id="sync"
              className="button primary"
              disabled={blocked || Boolean(s?.diagnosticActive||s?.discoveryRunning)}
              onClick={() =>
                device.act("/api/time", {
                  epoch: Math.floor(Date.now() / 1000),
                })
              }
            >
              {t("sync")}
            </button>
          </div>
          <div className="hint">{t("clock_warning")}</div>
        </section>
        <section className="panel">
          <h2>{t("records")}</h2>
          <p>{t("records_intro")}</p>
          <label htmlFor="history">{t("archive_date")}</label>
          <select
            id="history"
            value={selected}
            disabled={!history.length || !device.fresh}
            onChange={(event) => setSelected(event.target.value)}
          >
            {!history.length && <option value="">{t("no_archives")}</option>}
            {history.map((row) => (
              <option key={row.day} value={row.day}>
                {row.date}
              </option>
            ))}
          </select>
          <div className="actions">
            <button
              id="download"
              className="button"
              disabled={!selected || !device.fresh}
              onClick={() => {
                location.href = `/api/export?day=${encodeURIComponent(selected)}`;
              }}
            >
              <Icon name="download" />
              {t("download_archive")}
            </button>
          </div>
          {historyError && <p className="hint">{t("history_failed")}</p>}
        </section>
      </div>
      <ProcessMonitor />
    </div>
  );
}
