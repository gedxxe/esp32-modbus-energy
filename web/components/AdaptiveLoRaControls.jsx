// SPDX-License-Identifier: GPL-3.0-only
import Icon from "./Icon.jsx";
import { useEffect, useRef, useState } from "react";
import { useText } from "../ui.js";

const POLICIES = ["off", "https_offline", "always"];
const valid = v => v && typeof v === "object" && ["v1", "adaptive"].includes(v.activeStack) &&
  ["v1", "adaptive"].includes(v.storedStack) && POLICIES.includes(v.telemetryPolicy) &&
  Number.isInteger(v.telemetryMinutes) && v.credential && typeof v.credential.stored === "boolean" &&
  v.delivery && v.link;

export default function AdaptiveLoRaControls({ device }) {
  const { t, number } = useText();
  const v = valid(device.data?.adaptiveLora) ? device.data.adaptiveLora : null;
  const [draft, setDraft] = useState({ stack: "v1", telemetryPolicy: "https_offline", telemetryMinutes: 10 });
  const [feedback, setFeedback] = useState(null);
  const [file, setFile] = useState(null);
  const fileInput = useRef(null);
  const signature = useRef("");
  useEffect(() => {
    if (!v) return;
    const next = JSON.stringify([v.storedStack, v.telemetryPolicy, v.telemetryMinutes, v.stackGeneration]);
    if (signature.current === next) return;
    signature.current = next;
    setDraft({ stack: v.storedStack, telemetryPolicy: v.telemetryPolicy, telemetryMinutes: v.telemetryMinutes });
  }, [v]);

  const blocked = !v || !device.fresh || device.pending;
  const c = v?.credential;
  const link = v?.link;
  const d = v?.delivery;
  const say = key => setFeedback({ key });
  const failure = result => result?.error || result?.body?.code || "request_failed";

  async function saveStack(event) {
    event.preventDefault();
    if (blocked) return;
    const minutes = Number(draft.telemetryMinutes);
    if (!Number.isInteger(minutes) || minutes < 10 || minutes > 1440) { say("invalid_lora_stack"); return; }
    if (draft.stack === "adaptive" && !c?.stored) { say("adaptive_credential_required"); return; }
    say("alora_working");
    const result = await device.act("/api/lora/stack", { ...draft, telemetryMinutes: minutes });
    say(result?.ok ? "alora_saved" : failure(result));
  }
  async function upload(event) {
    event.preventDefault();
    if (blocked) return;
    if (!file) { say("alora_file_required"); return; }
    if (/^gateway-/i.test(file.name)) { say("alora_file_gateway_name"); return; }
    if (file.size > 6000) { say("credential_too_large"); return; }
    const csv = await file.text();
    say("alora_working");
    const result = await device.act("/api/lora/adaptive/credential", { csv });
    if (result?.ok) { setFile(null); if (fileInput.current) fileInput.current.value = ""; }
    say(result?.ok ? "alora_credential_saved" : failure(result));
  }
  async function erase() {
    if (blocked || !window.confirm(t("alora_erase_confirm"))) return;
    say("alora_working");
    const result = await device.act("/api/lora/adaptive/credential/erase", { confirm: "erase" });
    say(result?.ok ? "alora_erased" : failure(result));
  }
  const stackLabel = stack => t(stack === "adaptive" ? "alora_stack_adaptive" : "alora_stack_v1");
  const cursor = d?.cursorKnown ? `${d.cursorDay} / ${d.cursorIndex}` : t("alora_cursor_none");
  const age = link?.gatewaySeen ? `${number(link.gatewayAgeMs / 1000, 1)} s` : "—";
  const signal = link?.gatewaySeen && Number.isFinite(link.rssi) ? `${number(link.rssi, 1)} dBm / ${number(link.snr, 1)} dB` : "—";

  return <section className="panel" id="adaptive-lora-panel" aria-labelledby="adaptive-lora-title">
    <h2 id="adaptive-lora-title" className="panel-title"><Icon name="radio" size={23}/>{t("alora_title")}</h2>
    <p>{t("alora_intro")}</p>
    <div className="network-state" role="status">
      <strong id="adaptive-lora-active">{v ? stackLabel(v.activeStack) : "—"}</strong>
      <span>{v?.active ? t(`alora_phase_${link.phase}`) : t("alora_phase_off")}</span>
    </div>
    {v?.rebootRequired && <p id="adaptive-lora-reboot" className="hint lora-warning" role="status">{t("alora_reboot_required")}</p>}
    {v?.stackCorrupt && <p className="hint lora-blocking" role="status">{t("alora_stack_corrupt")}</p>}
    {v?.active && link?.error && <p id="adaptive-lora-link-error" className="hint lora-blocking" role="status">{t(link.error)}</p>}
    {d?.error && <p id="adaptive-lora-delivery-error" className="hint lora-blocking" role="status">{t(d.error)}</p>}
    <dl className="metrics">
      <div><dt>{t("alora_stored_stack")}</dt><dd>{v ? stackLabel(v.storedStack) : "—"}</dd></div>
      <div><dt>{t("alora_gateway_age")}</dt><dd>{age}</dd></div>
      <div><dt>{t("alora_signal")}</dt><dd>{signal}</dd></div>
      <div><dt>{t("alora_data_sf")}</dt><dd>{link?.dataSf ? `SF${link.dataSf}` : "—"}</dd></div>
      <div><dt>{t("alora_delivery")}</dt><dd>{d ? t(`alora_stream_${d.stream}`) : "—"}</dd></div>
      <div><dt>{t("alora_cursor")}</dt><dd>{d ? cursor : "—"}</dd></div>
      <div><dt>{t("alora_counts")}</dt><dd>{d ? `${d.offered} / ${d.accepted} / ${d.retried}` : "—"}</dd></div>
      <div><dt>{t("alora_telemetry_counts")}</dt><dd>{d ? `${d.telemetrySent} / ${d.telemetryDropped}` : "—"}</dd></div>
      <div><dt>{t("alora_last_result")}</dt><dd>{d?.lastResult ?? "—"}</dd></div>
    </dl>
    <form id="adaptive-lora-stack-form" onSubmit={saveStack} onChange={() => setFeedback(null)} noValidate>
      <div className="lora-grid">
        <label className="lora-field" htmlFor="adaptive-lora-stack"><span>{t("alora_stored_stack")}</span>
          <select id="adaptive-lora-stack" value={draft.stack} disabled={blocked} onChange={e => setDraft(x => ({ ...x, stack: e.target.value }))}>
            <option value="v1">{t("alora_stack_v1")}</option>
            <option value="adaptive" disabled={!c?.stored}>{t("alora_stack_adaptive")}</option>
          </select></label>
        <label className="lora-field" htmlFor="adaptive-lora-policy"><span>{t("alora_policy")}</span>
          <select id="adaptive-lora-policy" value={draft.telemetryPolicy} disabled={blocked} onChange={e => setDraft(x => ({ ...x, telemetryPolicy: e.target.value }))}>
            {POLICIES.map(p => <option key={p} value={p}>{t(`alora_policy_${p}`)}</option>)}
          </select></label>
        <label className="lora-field" htmlFor="adaptive-lora-minutes"><span>{t("alora_minutes")}</span>
          <input id="adaptive-lora-minutes" type="number" min="10" max="1440" step="1" required disabled={blocked}
            value={draft.telemetryMinutes} onChange={e => setDraft(x => ({ ...x, telemetryMinutes: e.target.value === "" ? "" : Number(e.target.value) }))} /></label>
      </div>
      <p className="small muted">{t("alora_fixed_phy")}</p>
      <div className="lora-actions"><button id="adaptive-lora-save" className="button primary" disabled={blocked}>{t("alora_save_stack")}</button></div>
    </form>
    <fieldset className="lora-section"><legend>{t("alora_credential")}</legend>
      <p id="adaptive-lora-identity" className="small">{c?.stored ? t("alora_identity", {
        network: c.networkId, gateway: c.gatewayId, node: c.nodeId, registered: c.registered, tag: c.tag,
      }) : t("alora_credential_absent")}</p>
      {c?.error && c.error !== "credential_absent" && <p className="hint lora-blocking" role="status">{t(c.error)}</p>}
      <form id="adaptive-lora-credential-form" onSubmit={upload} noValidate>
        <label className="lora-field" htmlFor="adaptive-lora-file"><span>{t("alora_file")}</span>
          <input id="adaptive-lora-file" ref={fileInput} type="file" accept=".csv,text/csv" disabled={blocked}
            onChange={e => { setFile(e.target.files?.[0] || null); setFeedback(null); }} /></label>
        <p className="small muted">{t("alora_credential_note")}</p>
        <p className="hint lora-warning">{t("alora_gateway_warning")}</p>
        <div className="lora-key-actions">
          <button id="adaptive-lora-upload" className="button" disabled={blocked}>{t("alora_upload")}</button>
          <button id="adaptive-lora-erase" type="button" className="button" disabled={blocked || !c?.stored || v?.storedStack !== "v1"} onClick={erase}>{t("alora_erase")}</button>
        </div>
      </form>
    </fieldset>
    {feedback && <p id="adaptive-lora-feedback" className="hint" role="status" aria-live="polite">{t(feedback.key)}</p>}
  </section>;
}
