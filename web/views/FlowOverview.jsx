import { useState } from "react";
import DeviceClock from "../components/DeviceClock.jsx";
import { useText } from "../ui.js";

const sweep = 240;
const point = (index, radius) => {
  const angle = (index * sweep - sweep / 2) * Math.PI / 180;
  return [180 + radius * Math.sin(angle), 148 - radius * Math.cos(angle)];
};
const arc = `M ${point(0, 122).join(" ")} A 122 122 0 1 1 ${point(1, 122).join(" ")}`;
const wib = (seconds) => new Date((seconds + 7 * 3600) * 1000).toISOString().slice(5, 16).replace("T", " ");

function HourlyChart({ hourly }) {
  const { t, number } = useText();
  const [hours, setHours] = useState(24);
  const values = hourly?.values.slice(-hours) || [];
  const max = Math.max(0, ...values);
  const step = 420 / hours;
  const time = i => wib(hourly.end - (hours - i) * 3600);
  return (
    <section className="panel gas-history" aria-labelledby="gas-hourly-heading">
      <header className="actions">
        <h2 id="gas-hourly-heading">{t("gas_hourly")} (Nm³)</h2>
        {[24, 48].map(count => (
          <button key={count} type="button" className="button secondary" aria-pressed={hours === count}
            onClick={() => setHours(count)}>{t("gas_hours", { hours: count })}</button>
        ))}
      </header>
      {values.length ? (
        <svg viewBox="0 0 448 130" role="img" aria-label={t("gas_hourly")}>
          <line x1="14" y1="101" x2="434" y2="101" stroke="currentColor" opacity=".35" />
          {values.map((value, i) => {
            if (!Number.isFinite(value)) return null;
            const height = value && max ? Math.max(1, 90 * value / max) : 1;
            return <rect key={i} x={14 + i * step} y={101 - height} width={step - 2}
              height={height} fill="currentColor"><title>{time(i)} WIB · {number(value, 3)} Nm³</title></rect>;
          })}
          {[0, hours / 2, hours].map(i => <text key={i} x={14 + i * step} y="120"
            textAnchor={i === 0 ? "start" : i === hours ? "end" : "middle"}>{time(i)} WIB</text>)}
        </svg>
      ) : <p>{t("gas_hourly_empty")}</p>}
    </section>
  );
}

export default function FlowOverview({ device }) {
  const { t, number } = useText();
  const scale = device.data.meterSource.gaugeMax;
  const sample = device.fresh ? device.data.gas?.sample : null;
  const alarms = device.fresh ? device.data.gas?.alarms : [];
  const flow = sample?.standard;
  const flowValid = Number.isFinite(flow);
  const fraction = flowValid ? Math.max(0, Math.min(1, flow / scale)) : 0;
  const format = (value, digits) => Number.isFinite(value) && Math.abs(value) >= 1e7
    ? value.toExponential(2) : number(value, digits);

  return (
    <div className="flow-dashboard" id="flow-overview">
      <section className="flow-gauge" aria-labelledby="flow-heading">
        <header>
          <h2 id="flow-heading">{t("flow_standard")}</h2>
          <span className="mono">Nm³/h</span>
        </header>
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
        <div className="flow-readout">
          <output id="flow-rate">{format(flow, 2)}</output>
          <span>Nm³/h</span>
        </div>
        <p className="flow-caption">{flow > scale ? t("flow_over_scale") : t("flow_standard_conditions")}</p>
      </section>
      <section className="panel flow-process" aria-labelledby="flow-process-heading">
        <h2 id="flow-process-heading">{t("flow_process")}</h2>
        {alarms?.length > 0 && <ul className="gas-alarm-list" aria-label={t("gas_alarms")}>
          {alarms.map(alarm => <li key={alarm} className="warning">{t(`gas_alarm_${alarm}`)}</li>)}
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
      </section>
      <HourlyChart hourly={device.data.gas?.hourly} />
    </div>
  );
}
