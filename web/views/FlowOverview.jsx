import { useState } from "react";
import DeviceClock from "../components/DeviceClock.jsx";
import StatusChip from "../components/StatusChip.jsx";
import { useText, localeFor } from "../ui.js";

const sweep = 240;
const point = (index, radius) => {
  const angle = (index * sweep - sweep / 2) * Math.PI / 180;
  return [180 + radius * Math.sin(angle), 148 - radius * Math.cos(angle)];
};
const arc = `M ${point(0, 122).join(" ")} A 122 122 0 1 1 ${point(1, 122).join(" ")}`;
const hourSeconds = 3600;

function HourlyChart({ hourly }) {
  const { t, number, lang } = useText();
  const [hours, setHours] = useState(24);
  const values = hourly?.values.slice(-hours) || [];
  const known = values.filter(Number.isFinite);
  const max = Math.max(0, ...known);
  const step = 420 / hours;
  const formatter = new Intl.DateTimeFormat(localeFor(lang), {
    timeZone: "Asia/Jakarta", day: "numeric", month: "short", hour: "2-digit", minute: "2-digit", hourCycle: "h23",
  });
  const time = i => formatter.format((hourly.end - (hours - i) * hourSeconds) * 1000);
  return (
    <section className="panel gas-history" aria-labelledby="gas-hourly-heading">
      <header className="chart-header">
        <h2 id="gas-hourly-heading">{t("gas_hourly")} <small>Nm³</small></h2>
        <div className="segmented">
          {[24, 48].map(count => (
            <button key={count} type="button" aria-pressed={hours === count}
              onClick={() => setHours(count)}>{t("gas_hours", { hours: count })}</button>
          ))}
        </div>
      </header>
      {known.length ? (
        <div className="gas-chart">
          <div className="gas-chart-scale" aria-hidden="true"><span>{max > 0 ? number(max, 2) : ""}</span><span>0</span></div>
          <svg viewBox="0 0 420 100" preserveAspectRatio="none" role="img" aria-label={t("gas_hourly")}>
            {[5, 52, 99].map(y => <line key={y} x1="0" x2="420" y1={y} y2={y} className="gridline" />)}
            {values.map((value, i) => {
              if (!Number.isFinite(value)) return null;
              const height = value && max ? Math.max(1, 94 * value / max) : 1;
              return <rect key={i} x={i * step + 1} y={99 - height} width={step - 2}
                height={height} fill="currentColor"><title>{time(i)} WIB · {number(value, 3)} Nm³</title></rect>;
            })}
          </svg>
          <div className="gas-chart-time"><span>{time(0)}</span><span>{time(hours)} WIB</span></div>
        </div>
      ) : <p>{t("gas_hourly_empty")}</p>}
    </section>
  );
}

export default function FlowOverview({ device }) {
  const { t, number, lang } = useText();
  const scale = device.data.meterSource.gaugeMax;
  const sample = device.fresh ? device.data.gas?.sample : null;
  const alarms = device.fresh ? device.data.gas?.alarms : [];
  const flow = sample?.standard;
  const flowValid = Number.isFinite(flow);
  const fraction = flowValid ? Math.max(0, Math.min(1, flow / scale)) : 0;
  const state = !device.fresh ? "status_stale" : alarms?.length ? "status_alarm"
    : !sample ? "status_offline" : flowValid ? "status_live" : "status_unavailable";
  const format = (value, digits) => Number.isFinite(value) && Math.abs(value) >= 1e7
    ? value.toLocaleString(localeFor(lang), {
        notation: "scientific", minimumFractionDigits: digits, maximumFractionDigits: digits,
      })
    : number(value, digits);

  return (
    <div className="flow-dashboard" id="flow-overview">
      <section className="reading-panel flow-gauge" aria-labelledby="flow-heading">
        <header>
          <h2 id="flow-heading">{t("flow_standard")}</h2>
          <StatusChip state={state} />
        </header>
        <div className="flow-readout">
          <output id="flow-rate" aria-live="off">{format(flow, 2)}</output>
          <span>Nm³/h</span>
        </div>
        <svg viewBox="0 0 360 218" aria-hidden="true">
          <path d={arc} className="meter-dial-track" pathLength="100" />
          <path d={arc} className="flow-level" pathLength="100" strokeDasharray={`${fraction * 100} 100`} />
          {Array.from({ length: 13 }, (_, i) => {
            const [x1, y1] = point(i / 12, i % 3 ? 101 : 96);
            const [x2, y2] = point(i / 12, 109);
            return <line key={i} x1={x1} y1={y1} x2={x2} y2={y2} className={i % 3 ? "" : "major"} />;
          })}
          <text x="61" y="214" textAnchor="middle">0</text>
          <text x="299" y="214" textAnchor="middle">{number(scale, 0)}</text>
          <g className="flow-needle" visibility={flowValid ? "visible" : "hidden"}
            style={{ transform: `rotate(${fraction * sweep - sweep / 2}deg)` }}>
            <path d="M 176 155 L 180 46 L 184 155 Z" />
          </g>
          <circle cx="180" cy="148" r="8" />
        </svg>
        <div className="summary-bottom">
          <span>{sample ? t("sample", { seconds: Math.floor(sample.ageMs / 1000) }) : t("no_sample")}</span>
          {flow > scale && <span className="flow-caption">{t("flow_over_scale")}</span>}
        </div>
      </section>
      <section className="panel flow-process" aria-labelledby="flow-process-heading">
        <h2 id="flow-process-heading">{t("flow_process")}</h2>
        {alarms?.length > 0 && <ul className="gas-alarm-list" aria-label={t("gas_alarms")}>
          {alarms.map(alarm => <li key={alarm} className="status-chip status_alarm">{t(`gas_alarm_${alarm}`)}</li>)}
        </ul>}
        <dl>
          {[
            ["flow_total", sample?.total, "Nm³"],
            ["flow_actual", sample?.actual, "m³/h"],
            ["flow_pressure", sample?.pressure, "kPa"],
            ["flow_temperature", sample?.temperature, "°C"],
          ].map(([key, value, unit]) => (
            <div key={key}>
              <dt>{t(key)}</dt><dd>{format(value, 2)} <small>{unit}</small></dd>
            </div>
          ))}
        </dl>
        <div className="flow-time"><DeviceClock device={device} /> <small>WIB</small></div>
        <details className="inline-help"><summary>{t("flow_reference")}</summary><p>{t("flow_standard_conditions")}</p></details>
      </section>
      <HourlyChart hourly={device.data.gas?.hourly} />
    </div>
  );
}
