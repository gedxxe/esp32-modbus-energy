// SPDX-License-Identifier: GPL-3.0-only
// Browser checks for the Adaptive-LoRa v7 panel against the localhost mock.
// Synthetic credential bytes only; the simulated device is not hardware evidence.
const assert = require("node:assert/strict");

const CLIENT_CSV = [
  "key,type,encoding,value",
  "alora_v7cfg,namespace,,",
  "device,data,hex2bin,4d464443030002000100030001002000b80b00009c0f0e000a01010000000000cbc49f0a",
  "alora_sec,namespace,,",
  "v7,data,hex2bin,414c3038020100010003000411111111111111111111111111111111" +
    "04" + "22".repeat(64) + "33".repeat(16) + "41c283ab22706255d447846c2f803e8ced5f4670619b9202b9579afcd7a7c72e",
  "",
].join("\r\n");
const GATEWAY_CSV = CLIENT_CSV.replace("4d464443030002000100030001002000b80b00009c0f0e000a01010000000000cbc49f0a",
  "4d464443030001000100010001002000b80b00009c0f0e000a01010000000000564b7a77");

module.exports = async ({ page, origin, state, calls }) => {
  const errors = [];
  page.on("pageerror", e => errors.push(e.message));
  const count = url => calls.filter(x => x.url === url).length;
  await page.goto(origin + "/#device");
  await page.waitForFunction(() => document.querySelector("#adaptive-lora-save") && !document.querySelector("#adaptive-lora-save").disabled);
  const panel = page.locator("#adaptive-lora-panel");
  assert((await panel.innerText()).includes("schedule 4"), "Schedule compatibility must be stated");
  assert((await page.locator("#adaptive-lora-identity").innerText()).includes("No client credential"));
  const optionState = await page.locator('#adaptive-lora-stack option[value="adaptive"]').evaluate(o => ({ disabled: o.disabled, html: o.outerHTML, panel: !!document.querySelector("#adaptive-lora-identity") }));
  assert(optionState.disabled, "Adaptive needs a stored credential: " + JSON.stringify(optionState));
  assert(await page.locator("#adaptive-lora-erase").isDisabled());

  // A file named like a gateway file is stopped in the browser; no request is sent.
  const before = count("/api/lora/adaptive/credential");
  await page.locator("#adaptive-lora-file").setInputFiles({ name: "gateway-1.csv", mimeType: "text/csv", buffer: Buffer.from(GATEWAY_CSV) });
  await page.locator("#adaptive-lora-upload").click();
  await page.waitForFunction(() => document.querySelector("#adaptive-lora-feedback")?.innerText.includes("gateway file"));
  assert.equal(count("/api/lora/adaptive/credential"), before);
  // A renamed gateway file still reaches the device, which refuses it by role.
  await page.locator("#adaptive-lora-file").setInputFiles({ name: "renamed.csv", mimeType: "text/csv", buffer: Buffer.from(GATEWAY_CSV) });
  await page.locator("#adaptive-lora-upload").click();
  await page.waitForFunction(() => document.querySelector("#adaptive-lora-feedback")?.innerText.toLowerCase().includes("gateway credential"));
  assert(!state.adaptiveLora.credential.stored);

  await page.locator("#adaptive-lora-file").setInputFiles({ name: "client-3.csv", mimeType: "text/csv", buffer: Buffer.from(CLIENT_CSV) });
  await page.locator("#adaptive-lora-upload").click();
  await page.waitForFunction(() => document.querySelector("#adaptive-lora-identity")?.innerText.includes("node 3"));
  const upload = calls.filter(x => x.url === "/api/lora/adaptive/credential").at(-1).data;
  assert.equal(upload.get("csv"), CLIENT_CSV, "The CSV must be sent unchanged");
  assert(!JSON.stringify(state).includes("3333333333"), "The device status must never echo key bytes");
  assert(!(await page.evaluate(() => JSON.stringify({ ...localStorage }))).includes("hex2bin"), "Credential must not reach localStorage");
  assert.equal(await page.locator("#adaptive-lora-file").inputValue(), "", "The file input is cleared after upload");

  await page.locator("#adaptive-lora-minutes").fill("5");
  const stackBefore = count("/api/lora/stack");
  await page.locator("#adaptive-lora-save").click();
  await page.waitForFunction(() => document.querySelector("#adaptive-lora-feedback")?.innerText.includes("1440"));
  assert.equal(count("/api/lora/stack"), stackBefore, "An invalid interval is not sent");
  await page.locator("#adaptive-lora-minutes").fill("15");
  await page.locator("#adaptive-lora-stack").selectOption("adaptive");
  await page.locator("#adaptive-lora-save").click();
  await page.waitForSelector("#adaptive-lora-reboot");
  const stack = calls.filter(x => x.url === "/api/lora/stack").at(-1).data;
  assert.equal(stack.get("stack"), "adaptive");
  assert.equal(stack.get("telemetryPolicy"), "https_offline");
  assert.equal(stack.get("telemetryMinutes"), "15");
  assert(await page.locator("#adaptive-lora-erase").isDisabled(), "Erase requires wire v1 first");

  // Simulated running link after the reset.
  Object.assign(state.adaptiveLora, { activeStack: "adaptive", rebootRequired: false, active: true });
  Object.assign(state.adaptiveLora.link, { started: true, phase: "online", gatewaySeen: true, gatewayAgeMs: 4200, rssi: -97.5, snr: 6.25, dataSf: 8 });
  Object.assign(state.adaptiveLora.delivery, { cursorKnown: true, cursorDay: 20789, cursorIndex: 4, offered: 6, accepted: 5, retried: 1, lastResult: "accepted" });
  await page.waitForFunction(() => document.querySelector("#adaptive-lora-panel")?.innerText.includes("Synchronised"));
  for (const transport of ["HTTPS", "LoRa", "HTTPS", ""]) {
    Object.assign(state.adaptiveLora.delivery, { transport, httpsAgeS: 12, loraAgeS: 0 });
    await panel.locator("dl div").filter({ hasText: "Active transport" }).getByText(transport || "—", { exact: true }).waitFor();
    await panel.getByText("HTTPS 12 s · LoRa 0 s", { exact: true }).waitFor();
  }
  // First-boot duty wait: countdown and an operator waiver gated by the attestation box.
  Object.assign(state.adaptiveLora.link, { airtimeLimited: true, airtimeWaitS: 3599, transmissions: 0, airtimeWaived: false, airtimeCheckpoints: 1 });
  await page.waitForFunction(() => document.querySelector("#adaptive-lora-wait")?.innerText === "59:59");
  assert(await page.locator("#adaptive-lora-waive").isDisabled(), "The waiver needs the attestation first");
  await page.locator("#adaptive-lora-waive-confirm").check();
  await page.locator("#adaptive-lora-waive").click();
  await page.waitForFunction(() => document.querySelector("#adaptive-lora-wait")?.innerText === "—");
  assert.equal(calls.filter(x => x.url === "/api/lora/adaptive/airtime/waive").at(-1).data.get("attestation"), "SILENT_ONE_WINDOW");
  assert.equal(await page.locator("#adaptive-lora-waiver").count(), 0, "No waiver once applied");
  Object.assign(state.adaptiveLora.link, { airtimeWaived: false, airtimeWaitS: 120, transmissions: 4 });
  await page.waitForFunction(() => document.querySelector("#adaptive-lora-wait")?.innerText === "2:00");
  assert.equal(await page.locator("#adaptive-lora-waiver").count(), 0, "No waiver after a transmission in this boot");
  state.adaptiveLora.link.airtimeWaitS = 0;
  assert((await panel.innerText()).includes("SF8"));
  assert.equal(await page.locator("#adaptive-lora-reboot").count(), 0);
  assert.equal(await page.locator("#lora-enabled").count(), 0, "Wire v1 cannot be enabled while Adaptive-LoRa owns the radio");
  assert((await page.locator("#lora-panel").innerText()).includes("Adaptive-LoRa v7 owns the radio"));
  Object.assign(state.adaptiveLora, {storedStack: "v1", rebootRequired: true});
  await page.waitForSelector("#adaptive-lora-reboot");
  assert(await page.locator("#adaptive-lora-erase").isDisabled(), "A saved switch cannot erase the running Client");
  state.adaptiveLora.delivery.error = "payload_not_admitted";
  await page.waitForSelector("#adaptive-lora-error");

  await page.locator("#language").selectOption("id");
  assert((await panel.innerText()).includes("Tersinkron dengan gateway"));
  await panel.getByText("Jalur aktif").waitFor();
  await panel.getByText("Berhasil terakhir").waitFor();
  for (const width of [320, 390, 768, 1440]) {
    await page.setViewportSize({ width, height: 1000 });
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), `Horizontal overflow at ${width}px`);
  }
  await page.locator("#language").selectOption("en");
  assert.deepEqual(errors, [], "Adaptive-LoRa UI JavaScript errors");
  console.log("PASS: Adaptive-LoRa panel gates the protocol on a stored credential, refuses gateway files by name and by device role, sends the CSV unchanged without echoing keys, validates the interval, shows reset-required and simulated link/delivery state, and fits 320 to 1440 px in both languages");
};
