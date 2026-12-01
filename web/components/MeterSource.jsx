import { useEffect, useState } from "react";
import { useText } from "../ui.js";

export default function MeterSource({ device }) {
  const { t } = useText();
  const saved = device.data?.meterSource;
  const [mode, setMode] = useState("power");
  const [gaugeMax, setGaugeMax] = useState(50);
  useEffect(() => {
    if (saved) {
      setMode(saved.mode);
      setGaugeMax(saved.gaugeMax);
    }
  }, [saved?.mode, saved?.gaugeMax, saved?.ready]);
  const blocked = !device.fresh || device.pending || device.priorityPending ||
    device.data?.diagnosticActive || device.data?.discoveryRunning ||
    device.data?.scan?.phase === "running";
  const changed = !saved?.ready || saved.degraded ||
    mode !== saved.mode || Number(gaugeMax) !== saved.gaugeMax;

  return (
    <form className="panel" id="meter-source" onSubmit={(event) => {
      event.preventDefault();
      if (!blocked && changed) device.act("/api/meter-source", { mode, gaugeMax: Number(gaugeMax) });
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
          <p className="small mono">UNILAND · ID 1 · 9600 8N1 · FC03 · CDAB</p>
          <label htmlFor="gauge-max">{t("flow_scale")} (Nm³/h)</label>
          <input id="gauge-max" type="number" min="1" max="10000000" step="1" required
            value={gaugeMax} onChange={(event) => setGaugeMax(event.target.value)} />
        </>}
        <div className="actions">
          <button type="submit" className="button primary" disabled={!changed}>{t("reader_save")}</button>
        </div>
      </fieldset>
    </form>
  );
}
