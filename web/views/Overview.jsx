import MeterMeasurements from "../components/MeterMeasurements.jsx";
import { meterProfile, directEnergy } from "../meter-profile.js";
import CheckpointRecords from "../components/CheckpointRecords.jsx";
import EnergyCounter from "../components/EnergyCounter.jsx";
import DeviceClock from "../components/DeviceClock.jsx";
import { useState } from "react";
import Icon from "../components/Icon.jsx";
import StatusChip from "../components/StatusChip.jsx";
import { useText, isNumber, qualityOf, timeOf } from "../ui.js";

function IntervalChart({ rows }) {
  const { t, number } = useText();
  const known = rows.filter((row) => isNumber(row.kwh));
  const max = Math.max(1, ...known.map((row) => row.kwh));
  const width = 400,
    left = 32,
    plot = 350,
    baseline = 156,
    height = 118;
  const step = plot / rows.length,
    barWidth = Math.min(33, step * 0.5);
  const completed = rows.filter(
    (row) => qualityOf(row) === "complete_estimated" && isNumber(row.kwh),
  );
  const total = completed.length
    ? completed.reduce((sum, row) => sum + row.kwh, 0)
    : null;
  return (
    <div className="chart-panel">
      <div className="chart-heading">
        <div>
          {t("completed_total")}
          <div className="shift-total">
            {number(total)} <small>kWh</small>
          </div>
        </div>
        <span className="mono">kWh / 30 min</span>
      </div>
      <svg
        className="chart"
        viewBox={`0 0 ${width} 196`}
        role="img"
        aria-label={t("chart_label")}
      >
        {[0, 0.5, 1].map((fraction) => (
          <g key={fraction}>
            <line
              className="gridline"
              x1={left}
              x2={width - 9}
              y1={baseline - height * fraction}
              y2={baseline - height * fraction}
            />
            <text x="0" y={baseline - height * fraction + 4}>
              {number(max * fraction, 0)}
            </text>
          </g>
        ))}
        {rows.map((row, i) => {
          const knownValue = isNumber(row.kwh);
          const barHeight = knownValue
            ? Math.max(2, (row.kwh / max) * height)
            : 5;
          const x = left + i * step + step / 2;
          const quality = qualityOf(row);
          return (
            <g key={row.start}>
              <title>
                {timeOf(row.start)}:{" "}
                {knownValue
                  ? number(row.kwh) + " kWh"
                  : t(`quality_${quality}`)}
              </title>
              <rect
                className={
                  !knownValue
                    ? "bar-missing"
                    : quality === "complete_estimated"
                      ? "bar-fill"
                      : "bar-active"
                }
                x={x - barWidth / 2}
                y={baseline - barHeight}
                width={barWidth}
                height={barHeight}
                rx="3"
              />
              <text x={x} y="180" textAnchor="middle">
                {timeOf(row.start)}
              </text>
            </g>
          );
        })}
        {!known.length && (
          <text x="212" y="91" textAnchor="middle">
            {t("no_intervals")}
          </text>
        )}
      </svg>
      <div className="legend">
        <span>
          <i />
          {t("complete_legend")}
        </span>
        <span>
          <i className="estimated" />
          {t("active_legend")}
        </span>
      </div>
    </div>
  );
}

export default function Overview({ device }) {
  const { t, number } = useText();
  const [shift, setShift] = useState(0);
  const s = device.data;
  const profile = meterProfile(s);
  const rows = s?.slots.filter((_, i) => (shift === 0 ? i < 6 : i >= 6)) || [];
  const live = device.fresh && s?.online;
  const energyFresh = live && s.ratios && isNumber(s.energy) && s.age != null && s.age <= 15;
  const energyState = !s ? "connecting" : !device.fresh ? "status_stale"
    : s.diagnosticActive || s.discoveryRunning || s.scan?.phase === "running" ? "status_paused"
    : !s.online ? "status_offline" : energyFresh ? "status_live" : "status_stale";
  let energyLabel = directEnergy(profile) ? "meter_active_energy" : "energy";
  if (profile.adl400) energyLabel = "adl400_total_energy";
  if (profile.key === "schneider-pm5100-dr") energyLabel = "pm5110_dr_energy";
  const readingLength = Math.max(9, number(s?.energy).length);
  return (
    <>
      <div className="summary">
        <section className="reading-panel energy-surface" aria-labelledby="energy-heading">
          <div className="summary-top">
            <h2 id="energy-heading">{t(energyLabel)}</h2>
            <StatusChip state={energyState} />
          </div>
          <div className="reading" style={{ "--reading-length": readingLength }}>
            <EnergyCounter value={s?.energy} />
            <span className="unit">kWh</span>
          </div>
          <div className="summary-bottom">
            <span id="age">
              {s?.age == null
                ? t("no_sample")
                : t("sample", { seconds: s.age })}
            </span>
            <span className="path-label">
              {s?.meterName||profile.name} / {String(s?.slave || 1).padStart(2, "0")}
            </span>
          </div>
        </section>
        <div className="secondary-readings">
          {profile.currentA && <div>
            <div className="secondary-label">
              {t("current_a")}
              <div className="secondary-number">{live ? number(s.currentA) : "—"}<small>A</small></div>
              {live && isNumber(s.currentA) && isNumber(s.currentAge) &&
                <small className="secondary-age">{t("sample", { seconds: Math.floor(s.currentAge) })}</small>}
            </div>
          </div>}
          <div>
            <div className="secondary-label">
              {t(profile.power?"power":"power_factor")}
              <div className="secondary-number">
                <span id={profile.power?"power":"power-factor"}>{live ? number(profile.power?s?.power:s?.powerFactor, profile.power?2:3) : "—"}</span>
                <small>{profile.power?"kW":"cos φ"}</small>
              </div>
            </div>
          </div>
          <div>
            <div className="secondary-label">
              {t("rtc_clock")}
              <div className="secondary-number mono" id="clock">
                <DeviceClock device={device} />
              </div>
            </div>
            <span className="small muted" id="date">
              {s?.date || t("date_unset")}
            </span>
          </div>
        </div>
      </div>
      {profile.commissioningRequired && !s?.profileReady &&
        <p id="commissioning-note" className="hint" role="status">{t("commissioning_required")}</p>}
      <CheckpointRecords device={device} />
      <details id="meter-details" className="disclosure">
        <summary>{t("meter_details")}</summary>
        <MeterMeasurements profile={profile} status={s} live={live} />
        <div className="status-strip">
          <span>{t("rtc")} <b className={s?.rtc ? "good" : "bad"}>{t(s?.rtc ? "ok" : "attention")}</b></span>
          <span>{t("storage")} <b className={s?.storage ? "good" : "bad"}>{t(s?.storage ? "ok" : "attention")}</b></span>
          <span>{t(directEnergy(profile) ? "energy_conversion" : "ratio")} <b>{directEnergy(profile) ? t("no_extra_ratio") : s?.ratios ? number(s.ratio, 0) : "—"}</b></span>
          <span className="mono">ID {s?.slave || "—"} / {s?.baud || "—"} / 8{s?.parity || "N"}{s?.stopBits ?? 1}</span>
          <span className="mono">{s?.dayDate || "—"}</span>
        </div>
      </details>
      <details id="legacy-intervals" className="disclosure"><summary>{t("cp_legacy")}</summary>
      <section aria-labelledby="interval-title">
        <div className="section-heading">
          <div>
            <h2 id="interval-title">{t("intervals")}</h2>
            <p>{t("interval_sub")}</p>
          </div>
          <div className="segmented">
            {[0, 1].map((value) => (
              <button
                key={value}
                data-shift={value}
                aria-pressed={shift === value}
                onClick={() => setShift(value)}
              >
                {t(value ? "evening" : "morning")}
              </button>
            ))}
          </div>
        </div>
        <div className="interval-panel">
          <div className="interval-grid">
            <IntervalChart rows={rows} />
            <table className="data-table">
              <thead>
                <tr>
                  <th>{t("interval")}</th>
                  <th className="amount">{t("consumption")}</th>
                  <th>{t("quality")}</th>
                </tr>
              </thead>
              <tbody id="intervals">
                {rows.map((row) => (
                  <tr key={row.start}>
                    <td>
                      {timeOf(row.start)} – {timeOf(row.start + 30)}
                    </td>
                    <td className="amount">{number(row.kwh)}</td>
                    <td>
                      <span className={`quality ${qualityOf(row)}`}>
                        {t(`quality_${qualityOf(row)}`)}
                      </span>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
          <div className="panel-foot">
            <p>{t("interval_note")}</p>
            <a className="button" href="/api/export">
              <Icon name="download" />
              {t("export_today")}
            </a>
          </div>
        </div>
      </section>
      </details>
    </>
  );
}
