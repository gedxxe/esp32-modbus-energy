import { useEffect, useState } from "react";
import { useText } from "../ui.js";

const fields = [
  ["slave", 1, 247],
  ["baud", 1200, 9600],
  ["pollMs", 1000, 60000],
  ["rollover", 1, 1000000000],
  ["debounce", 1, 30],
  ["linkLostMs", 3500, 3600000],
  ["pressureLow", 0, 50000, "any"],
  ["pressureLowHysteresis", 0, 50000, "any"],
  ["pressureHigh", 0, 50000, "any"],
  ["pressureHighHysteresis", 0, 50000, "any"],
  ["flowHigh", 0, 10000000, "any"],
  ["flowHighHysteresis", 0, 10000000, "any"],
];
const alarms = ["pressure_low", "pressure_high", "flow_high", "link_lost"];

export default function MeterSource({ device }) {
  const { t } = useText();
  const saved = device.data?.meterSource;
  // Start from the saved values so the form never shows Power for a
  // flow device before the effect below has synchronised the draft.
  const [mode, setMode] = useState(() => saved?.mode ?? "power");
  const [gaugeMax, setGaugeMax] = useState(() => saved?.gaugeMax ?? 50);
  const [settings, setSettings] = useState(() => (saved?.flow ? { ...saved.flow } : {}));
  const savedFlow = JSON.stringify(saved?.flow);
  useEffect(() => {
    if (saved) {
      setMode(saved.mode);
      setGaugeMax(saved.gaugeMax);
      setSettings(savedFlow ? JSON.parse(savedFlow) : {});
    }
  }, [saved?.mode, saved?.gaugeMax, saved?.ready, savedFlow]);
  const blocked = !device.fresh || device.pending || device.priorityPending ||
    device.data?.diagnosticActive || device.data?.discoveryRunning ||
    device.data?.scan?.phase === "running";
  const changed = !saved?.ready || saved.degraded ||
    mode !== saved.mode || Number(gaugeMax) !== saved.gaugeMax ||
    (mode === "flow" && saved.flow &&
      Object.keys(saved.flow).some(key => Number(settings[key]) !== saved.flow[key]));
  const change = (key, value) => setSettings(current => ({ ...current, [key]: value }));
  const input = ([key, min, max, step = 1]) => (
    <label key={key}>{t(`gas_setting_${key}`)}
      {key === "baud" ? (
        <select value={settings.baud ?? ""} onChange={event => change(key, event.target.value)}>
          {[1200, 2400, 4800, 9600].map(baud => <option key={baud}>{baud}</option>)}
        </select>
      ) : (
        <input name={key} type="number" min={min} max={max} step={step} required
          value={settings[key] ?? ""} onChange={event => change(key, event.target.value)} />
      )}
    </label>
  );

  return (
    <form className="panel" id="meter-source" onInvalidCapture={event => {
      const details = event.target.closest("details");
      if (details) details.open = true;
    }} onSubmit={(event) => {
      event.preventDefault();
      if (!blocked && changed) {
        const payload = { mode, gaugeMax: Number(gaugeMax) };
        if (mode === "flow" && saved.flow) Object.assign(payload, settings);
        device.act("/api/meter-source", payload);
      }
    }}>
      <fieldset className="reader-options" disabled={blocked || !saved}>
        <legend className="panel-title">{t("reader_mode")}</legend>
        <div className="reader-choices">
          {["power", "flow"].map((kind) => (
            <label key={kind}>
              <input type="radio" name="reader" value={kind} checked={mode === kind}
                onChange={() => {
                  setMode(kind);
                  if (kind === "power") setGaugeMax(saved.gaugeMax);
                }} />
              <span>{t(`reader_${kind}`)}</span>
            </label>
          ))}
        </div>
        <p className="small">{t("reader_active", {
          mode: saved?.ready ? t(`reader_${saved.mode}`) : "—",
        })}</p>
        {saved?.degraded && <p className="hint">{t("reader_repair")}</p>}
        {mode === "flow" && <>
          <label htmlFor="gauge-max">{t("flow_scale")} (Nm³/h)</label>
          <input id="gauge-max" type="number" min="1" max="10000000" step="1" required
            value={gaugeMax} onChange={(event) => setGaugeMax(event.target.value)} />
          {saved?.flow && <>
            <div className="gas-settings">{fields.slice(0, 4).map(input)}</div>
            <details className="inline-help gas-alarm-settings">
              <summary>{t("gas_alarms")}</summary>
              <div className="gas-settings">
                {alarms.map((key, i) => <label className="checkbox-line" key={key}>
                  <input type="checkbox" checked={Boolean(settings.alarmMask & (1 << i))}
                    onChange={() => change("alarmMask", settings.alarmMask ^ (1 << i))} />
                  {t(`gas_alarm_${key}`)}
                </label>)}
                {fields.slice(4).map(input)}
              </div>
            </details>
          </>}
        </>}
        <div className="actions">
          <button type="submit" className="button primary" disabled={!changed}>{t("reader_save")}</button>
        </div>
      </fieldset>
    </form>
  );
}
