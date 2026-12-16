// SPDX-License-Identifier: GPL-3.0-only
import Icon from "./Icon.jsx";
import { useEffect, useRef, useState } from "react";
import { catalog } from "../i18n.js";
import { useText } from "../ui.js";

const POLICIES = ["off", "https_offline", "always"];
const ok = v => v && ["v1", "adaptive"].includes(v.storedStack) && POLICIES.includes(v.telemetryPolicy) && v.credential && v.delivery && v.link;

export default function AdaptiveLoRaControls({ device }) {
  const { t, number } = useText();
  const v = ok(device.data?.adaptiveLora) ? device.data.adaptiveLora : null;
  const [draft, setDraft] = useState({ stack: "v1", telemetryPolicy: "https_offline", telemetryMinutes: 10 });
  const [note, setNote] = useState("");
  const [file, setFile] = useState(null);
  const [sure, setSure] = useState(false);
  const input = useRef(null), seen = useRef("");
  useEffect(() => {
    if (!v) return;
    const key = [v.storedStack, v.telemetryPolicy, v.telemetryMinutes, v.stackGeneration].join();
    if (seen.current === key) return;
    seen.current = key;
    setDraft({ stack: v.storedStack, telemetryPolicy: v.telemetryPolicy, telemetryMinutes: v.telemetryMinutes });
  }, [v]);
  const blocked = !v || !device.fresh || device.pending;
  const c = v?.credential, l = v?.link, d = v?.delivery;
  // Codes without a dedicated sentence are shown verbatim: they match docs/MANUAL.md#adaptive-lora.
  const say = code => setNote(catalog.en[code] ? t(code) : t("alora_error", { code }));
  const fail = r => say(r?.error || r?.body?.code || "request_failed");
  const set = (k, x) => setDraft(o => ({ ...o, [k]: x }));

  async function save(e) {
    e.preventDefault();
    const minutes = Number(draft.telemetryMinutes);
    if (blocked) return;
    if (!(minutes >= 10 && minutes <= 1440 && Number.isInteger(minutes))) return say("invalid_lora_stack");
    if (draft.stack === "adaptive" && !c.stored) return say("adaptive_credential_required");
    const r = await device.act("/api/lora/stack", { ...draft, telemetryMinutes: minutes });
    r?.ok ? say("alora_saved") : fail(r);
  }
  async function upload(e) {
    e.preventDefault();
    if (blocked) return;
    if (!file) return say("alora_file_required");
    if (/^gateway-/i.test(file.name)) return say("alora_file_gateway_name");
    const r = await device.act("/api/lora/adaptive/credential", { csv: await file.text() });
    if (!r?.ok) return fail(r);
    setFile(null);
    input.current.value = "";
    say("alora_credential_saved");
  }
  async function erase() {
    if (blocked || !window.confirm(t("alora_erase_confirm"))) return;
    const r = await device.act("/api/lora/adaptive/credential/erase", { confirm: "erase" });
    r?.ok ? say("alora_erased") : fail(r);
  }
  // Operator attestation; offered only before the first frame of this boot.
  async function waive() {
    const r = await device.act("/api/lora/adaptive/airtime/waive", { attestation: "SILENT_ONE_WINDOW" });
    r?.ok ? setSure(false) : fail(r);
  }
  const w = v?.active && l.airtimeLimited ? l.airtimeWaitS : 0;
  const stackName = s => t(s === "adaptive" ? "alora_stack_adaptive" : "alora_stack_v1");
  const gateway = l?.gatewaySeen ? [`${number(l.gatewayAgeMs / 1000, 1)} s`, Number.isFinite(l.rssi) ? `${number(l.rssi, 1)} dBm` : "—",
    Number.isFinite(l.snr) ? `${number(l.snr, 1)} dB` : "—", l.dataSf ? `SF${l.dataSf}` : "—"].join(" / ") : "—";
  const delivery = d ? `${d.cursorKnown ? `${d.cursorDay}/${d.cursorIndex}` : "—"} · ${d.offered} / ${d.accepted} / ${d.retried}` : "—";
  const deliveryError = v?.active && device.data?.storageRecovery?.mounted === false ? "storage_failed" : d?.error;
  const age = s => s == null ? "—" : `${number(s, 0)} s`;

  return <section className="panel" id="adaptive-lora-panel" aria-labelledby="adaptive-lora-title">
    <h2 id="adaptive-lora-title" className="panel-title"><Icon name="radio" size={23}/>{t("alora_title")}</h2>
    <p>{t("alora_intro")}</p>
    <div className="network-state" role="status">
      <strong id="adaptive-lora-active">{v ? stackName(v.activeStack) : "—"}</strong>
      <span>{t(`alora_phase_${v?.active ? l.phase : "off"}`)}</span>
    </div>
    {v?.rebootRequired && <p id="adaptive-lora-reboot" className="hint lora-warning" role="status">{t("alora_reboot_required")}</p>}
    {v?.stackCorrupt && <p className="hint lora-blocking">{t("alora_stack_corrupt")}</p>}
    {[v?.active && l.error, deliveryError].filter(Boolean).map(code =>
      <p key={code} id="adaptive-lora-error" className="hint lora-blocking" role="status">{catalog.en[code] ? t(code) : t("alora_error", { code })}</p>)}
    <dl className="metrics">
      <div><dt>{t("alora_transport")}</dt><dd>{d?.transport || "—"}</dd></div>
      <div><dt>{t("alora_receipts")}</dt><dd>HTTPS {age(d?.httpsAgeS)} · LoRa {age(d?.loraAgeS)}</dd></div>
      <div><dt>{t("alora_gateway")}</dt><dd>{gateway}</dd></div>
      <div><dt>{t("alora_delivery")}</dt><dd>{delivery}</dd></div>
      <div><dt>{t("alora_wait")}</dt><dd id="adaptive-lora-wait">{w ? `${w / 60 | 0}:${String(w % 60).padStart(2, "0")}` : "—"}</dd></div>
    </dl>
    {w > 0 && !l.airtimeWaived && !l.transmissions && <p id="adaptive-lora-waiver" className="small">
      <label><input id="adaptive-lora-waive-confirm" type="checkbox" checked={sure} onChange={e => setSure(e.target.checked)} /> {t("alora_waive_confirm")}</label>{" "}
      <button id="adaptive-lora-waive" type="button" className="button" disabled={blocked || !sure} onClick={waive}>{t("alora_waive")}</button></p>}
    <form id="adaptive-lora-stack-form" onSubmit={save} noValidate><div className="lora-grid">
      <label className="lora-field" htmlFor="adaptive-lora-stack"><span>{t("alora_stored_stack")}</span>
        <select id="adaptive-lora-stack" value={draft.stack} disabled={blocked} onChange={e => set("stack", e.target.value)}>
          <option value="v1">{t("alora_stack_v1")}</option>
          <option value="adaptive" disabled={!c?.stored}>{t("alora_stack_adaptive")}</option>
        </select></label>
      <label className="lora-field" htmlFor="adaptive-lora-policy"><span>{t("alora_policy")}</span>
        <select id="adaptive-lora-policy" value={draft.telemetryPolicy} disabled={blocked} onChange={e => set("telemetryPolicy", e.target.value)}>
          {POLICIES.map(p => <option key={p} value={p}>{t(`alora_policy_${p}`)}</option>)}
        </select></label>
      <label className="lora-field" htmlFor="adaptive-lora-minutes"><span>{t("alora_minutes")}</span>
        <input id="adaptive-lora-minutes" type="number" min="10" max="1440" step="1" disabled={blocked}
          value={draft.telemetryMinutes} onChange={e => set("telemetryMinutes", e.target.value)} /></label>
    </div><div className="lora-actions"><button id="adaptive-lora-save" className="button primary" disabled={blocked}>{t("alora_save_stack")}</button></div></form>
    <fieldset className="lora-section"><legend>{t("alora_credential")}</legend>
      <p id="adaptive-lora-identity" className="small">{c?.stored ? t("alora_identity", { network: c.networkId, gateway: c.gatewayId, node: c.nodeId, tag: c.tag }) : t("alora_credential_absent")}</p>
      <form id="adaptive-lora-credential-form" onSubmit={upload} noValidate>
        <input id="adaptive-lora-file" ref={input} type="file" accept=".csv,text/csv" disabled={blocked} aria-label={t("alora_credential")}
          onChange={e => { setFile(e.target.files?.[0] || null); setNote(""); }} />
        <div className="lora-key-actions">
          <button id="adaptive-lora-upload" className="button" disabled={blocked}>{t("alora_upload")}</button>
          <button id="adaptive-lora-erase" type="button" className="button" disabled={blocked || !c?.stored || v?.storedStack !== "v1" || v?.activeStack !== "v1"} onClick={erase}>{t("alora_erase")}</button>
        </div>
      </form>
    </fieldset>
    {note && <p id="adaptive-lora-feedback" className="hint" role="status" aria-live="polite">{note}</p>}
  </section>;
}
