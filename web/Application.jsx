import { useEffect, useMemo, useState } from "react";
import UartFlow from "./components/UartFlow.jsx";
import NavTabs from "./components/NavTabs.jsx";
import Icon from "./components/Icon.jsx";
import MideaLogo from "./components/MideaLogo.jsx";
import StatusChip from "./components/StatusChip.jsx";
import Overview from "./views/Overview.jsx";
import MeterSetup from "./views/MeterSetup.jsx";
import FlowOverview from "./views/FlowOverview.jsx";
import MeterSource from "./components/MeterSource.jsx";
import RawTrace from "./components/RawTrace.jsx";
import DeviceRecords from "./views/DeviceRecords.jsx";
import useDevice from "./device.js";
import { catalog } from "./i18n.js";
import { Language, localeFor, useText, isNumber } from "./ui.js";

function Health({ device }) {
  const { t } = useText();
  const s = device.data;
  const mismatch = device.fresh && s?.iot?.bindingProfile && s?.iot?.activeProfile;
  // Same threshold as firmware clock_skew.h; the RTC is never set automatically.
  const skew = device.fresh && Number.isInteger(s?.iot?.clockSkewSeconds) &&
    Math.abs(s.iot.clockSkewSeconds) > 10 ? s.iot.clockSkewSeconds : null;
  let key = "connecting";
  if (s && device.fresh && s.meterSource && !s.meterSource.ready) {
    key = "meter_source_storage_failed";
  } else if (s && device.fresh && s.meterSource?.mode === "flow") {
    key = !s.storage ? "health_storage" : !s.rtc ? "health_rtc" : s.gas?.sample ? "gas_live" : "gas_waiting";
  } else if (s)
    key = !device.fresh
      ? "health_stale"
      : s.diagnosticActive
        ? "health_diagnostic"
        : s.discoveryRunning || s.scan?.phase === "running"
          ? "health_scan"
          : !s.storage
            ? "health_storage"
            : !s.rtc
              ? "health_rtc"
              : !s.online
                ? s.error_code === "modbus_timeout" ? "health_silent" : "health_offline"
                : !s.ratios || s.energy == null || s.age > 15
                ? "health_profile"
                : "health_ok";
  const warning = mismatch || skew !== null || !["health_ok", "gas_live", "connecting"].includes(key);
  return (
    <div id="health" role="status" className="health warning" hidden={!warning}>
      <span className="dot" />
      <span>{t(key)}{mismatch && <> · {t("iot_profile_mismatch", {
        binding: s.iot.bindingProfile, active: s.iot.activeProfile,
      })}</>}{skew !== null && <> · {t("iot_clock_skew", { seconds: skew })}</>}</span>
    </div>
  );
}
export default function Application() {
  const [lang, setLang] = useState(() => {
    try {
      return localStorage.getItem("fort.language") === "id" ? "id" : "en";
    } catch {
      return "en";
    }
  });
  const [view, setView] = useState(() =>
    ["setup", "device"].includes(location.hash.slice(1))
      ? location.hash.slice(1)
      : "overview",
  );
  const [transportOpen, setTransportOpen] = useState(false);
  const device = useDevice();
  const text = useMemo(
    () => ({
      lang,
      t: (key, values = {}) => {
        const template = catalog[lang][key] || catalog.en[key] || key;
        return template.replace(/\{(\w+)\}/g, (_, field) =>
          String(values[field] ?? "—"),
        );
      },
      number: (value, digits = 3) =>
        isNumber(value)
          ? value.toLocaleString(localeFor(lang), {
              minimumFractionDigits: digits,
              maximumFractionDigits: digits,
            })
          : "—",
    }),
    [lang],
  );
  const { t } = text;
  useEffect(() => {
    document.documentElement.lang = lang;
    document.title = `${t("title")} | Midea`;
    try {
      localStorage.setItem("fort.language", lang);
    } catch {}
  }, [lang, text]);
  useEffect(() => {
    const change = () =>
      setView(
        ["setup", "device"].includes(location.hash.slice(1))
          ? location.hash.slice(1)
          : "overview",
      );
    window.addEventListener("hashchange", change);
    return () => window.removeEventListener("hashchange", change);
  }, []);
  const s = device.data;
  const status = !s
    ? "connecting"
    : device.fresh ? "status_connected" : "status_offline";
  const flow = s?.meterSource?.ready && s.meterSource.mode === "flow";
  const sourceReady = !s?.meterSource || s.meterSource.ready;
  const content =
    view === "setup" ? (
      <>
        {s?.meterSource && <MeterSource device={device} />}
        {sourceReady && (flow ? <RawTrace device={device} /> : <MeterSetup device={device} />)}
      </>
    ) : view === "device" ? (
      <DeviceRecords device={device} />
    ) : flow ? (
      <FlowOverview device={device} />
    ) : (
      <Overview device={device} />
    );
  const navigate = (next) => {
    if (next === view) return;
    setView(next);
    history.pushState(null, "", `#${next}`);
    window.scrollTo(0, 0);
  };
  return (
    <Language.Provider value={text}>
      <header className="topbar">
        <div className="shell topbar-inner">
          <div className="identity">
            <span className="brand-logo"><MideaLogo /></span>
            <span className="brand-copy">Energy Station</span>
          </div>
          <div className="top-actions">
            <div role="status" aria-label={t("device_connection")}>
              <StatusChip id="connection" state={status} />
            </div>
            <button
              id="refresh"
              className="button text"
              title={lang === "id" ? "Segarkan" : "Refresh"}
              aria-label={lang === "id" ? "Segarkan" : "Refresh"}
              onClick={device.poll}
            >
              <Icon name="refresh" />
            </button>
            <select
              id="language"
              className="language"
              aria-label={t("language")}
              value={lang}
              onChange={(event) => setLang(event.target.value)}
            >
              <option value="en">EN</option>
              <option value="id">ID</option>
            </select>
          </div>
        </div>
      </header>
      <main className="shell">
        <div className="page-heading">
          <div>
            <h1>{t(view === "overview" ? flow ? "reader_flow" : "title" : view)}</h1>
          </div>
          <div className="device-id mono">
            <span>{s?.hardwareTarget === "heltec-v3.4" ? "Heltec V3.4" : "ESP32-S3"}</span>
            <span>{typeof s?.network?.address === "string" && s.network.address ? s.network.address : location.hostname}</span>
          </div>
        </div>
        <NavTabs view={view} onNavigate={navigate} />
        <Health device={device} />
        <div className="page-content" key={view}>{content}</div>
        <details id="transport-details" className="disclosure" onToggle={event => setTransportOpen(event.currentTarget.open)}>
          <summary>{t("transport_details")}</summary>
          {transportOpen && <UartFlow device={device} />}
        </details>
        {device.notice && (
          <div id="message" className="notice" role="status" aria-live="polite">
            {device.notice.key ? t(device.notice.key) : device.notice.text}
            <button
              id="dismiss"
              className="dismiss"
              aria-label={lang === "id" ? "Tutup pesan" : "Dismiss message"}
              onClick={() => device.setNotice(null)}
            >
              ×
            </button>
          </div>
        )}
        <footer>
          <div>
            <span id="version">Firmware {s?.version || "—"}</span> · {s?.hardwareTarget === "heltec-v3.4" ? "Heltec V3.4" : "ESP32-S3"} ·
            Modbus RTU
          </div>
          <a href="/assets/third-party.txt" target="_blank" rel="noopener">
            {t("licenses")}
          </a>
        </footer>
      </main>
    </Language.Provider>
  );
}
