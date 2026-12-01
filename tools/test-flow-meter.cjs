const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

module.exports = async function testFlowMeter({ page, origin, state, calls, out }) {
  const sample = {
    standard: 18.212661743164, actual: 6.655, total: 16094.288414001465,
    temperature: 34.326, pressure: 290.82, ageMs: 120,
  };
  const readout = page.locator("#flow-rate");
  const needle = page.locator(".flow-needle");
  const save = page.locator("#meter-source button[type=submit]");
  const refresh = () => page.locator("#refresh").click();
  const waitReading = (text) => page.waitForFunction(
    (value) => document.querySelector("#flow-rate")?.textContent === value, text,
  );
  await page.goto(origin);
  await page.locator("#nav-setup").click();
  await page.locator("#meter-source").waitFor();
  assert(await page.locator('input[name=reader][value=power]').isChecked());
  await page.locator('input[name=reader][value=flow]').check();
  assert.match(await page.locator("#meter-source").innerText(), /Active on device · Power meter/);
  await page.locator("#gauge-max").fill("0");
  await save.click();
  assert.equal(calls.filter(({ url }) => url === "/api/meter-source").length, 0);
  await page.locator("#gauge-max").fill("5e1");
  await page.locator("#meter-source input[name=slave]").fill("7");
  await page.locator("#meter-source").getByRole("combobox").selectOption("2400");
  await page.locator("#meter-source input[name=pollMs]").fill("1250");
  await page.locator("#meter-source summary").click();
  await page.getByLabel("Low pressure", { exact: true }).check();
  await page.locator("#meter-source input[name=pressureLow]").fill("100.5");
  await page.locator("#meter-source input[name=pressureLowHysteresis]").fill("2.25");
  await save.click();
  await page.waitForFunction(() => document.querySelector("#meter-source")?.textContent.includes("Active on device · Gas turbine flow meter"));
  const payload = calls.find(({ url }) => url === "/api/meter-source").data;
  for (const [key, value] of Object.entries({gaugeMax: "50", slave: "7", baud: "2400",
    pollMs: "1250", alarmMask: "1", pressureLow: "100.5", pressureLowHysteresis: "2.25"}))
    assert.equal(payload.get(key), value);
  assert.equal(await page.locator("#scanstart").count(), 0);
  assert.equal(await page.locator("#diagnostic-console").count(), 0);
  await page.locator("#raw-trace").waitFor();
  await page.locator("#nav-overview").click();
  await waitReading("—");
  assert.equal(await needle.getAttribute("visibility"), "hidden");
  assert.equal(await page.locator("#checkpoints").count(), 0);
  state.iot = { error: "active_meter_profile_mismatch", bindingProfile: "fort", activeProfile: "gas-turbine" };
  await refresh();
  await page.getByText(/The header is for fort and the active profile is gas-turbine/).waitFor();
  state.iot = { clockSkewSeconds: -73 };
  await refresh();
  await page.getByText(/differs from the website by -73 s/).waitFor();
  state.iot = { clockSkewSeconds: 4 };
  await refresh();
  await page.waitForFunction(() => !document.querySelector("#health")?.textContent.includes("differs from the website"));
  delete state.iot;
  state.gas.sample = { ...sample };
  state.gas.alarms = ["pressure_low"];
  const values = Array(48).fill(null);
  values[2] = 1.25;
  values[45] = 0;
  values[47] = 2.75;
  state.gas.hourly = { end: 1793840400, values };
  await refresh();
  await waitReading("18.21");
  assert.match(await page.locator(".flow-process").innerText(), /16,094.29 Nm³/);
  assert.match(await page.locator(".gas-alarm-list").innerText(), /Low pressure/);
  assert.equal(await page.locator(".gas-history rect").count(), 2);
  assert.match(await page.locator(".gas-chart-time").innerText(), /5 Nov.*08:00 WIB/);
  assert.equal(await page.locator(".flow-gauge .status-chip").innerText(), "Alarm");
  await page.getByRole("button",{name:"48 hours"}).click();
  assert.equal(await page.locator(".gas-history rect").count(), 3);
  const allMissing = Array(48).fill(null);
  state.gas.hourly = { ...state.gas.hourly, values: allMissing };
  await refresh();
  await page.locator(".gas-history svg").waitFor({ state: "hidden" });
  state.gas.hourly = { ...state.gas.hourly, values };
  await refresh();
  await page.locator(".gas-history svg").waitFor();
  assert.equal(await needle.evaluate((element) => getComputedStyle(element).transitionDuration), "0.55s");
  await page.waitForFunction(() => !document.querySelector(".flow-needle")?.getAnimations().length);
  await page.locator("#flow-overview").screenshot({ path: path.join(out, "flow-gauge-desktop.png"), style: ".main-nav{visibility:hidden}" });

  state.gas.sample = { ...sample, standard: 72.5 };
  await refresh();
  await waitReading("72.50");
  assert.match(await needle.getAttribute("style"), /rotate\(120deg\)/);
  assert.match(await page.locator(".flow-caption").innerText(), /exceeds/);
  state.gas.sample = { ...sample, standard: 0 };
  await refresh();
  await waitReading("0.00");
  assert.equal(await needle.getAttribute("visibility"), "visible");
  state.gas.sample = { ...sample, standard: null };
  await refresh();
  await waitReading("—");
  assert.equal(await needle.getAttribute("visibility"), "hidden");
  assert.match(await page.locator(".flow-process").innerText(), /16,094.29 Nm³/);
  state.gas.sample = { ...sample, ageMs: 3501 };
  await refresh();
  await waitReading("—");
  assert.equal(await needle.getAttribute("visibility"), "hidden");
  state.gas.sample = null;
  await refresh();
  await page.getByText("Waiting for a valid flow reading").waitFor();

  if (process.argv.includes("--record-gas")) {
    const frames = path.join(out, "gas-frames");
    fs.mkdirSync(frames, { recursive: true });
    await page.setViewportSize({ width: 1000, height: 700 });
    state.gas.sample = { ...sample, standard: 9 };
    await refresh();
    await waitReading("9.00");
    await page.waitForFunction(() => !document.querySelector(".flow-needle")?.getAnimations().length);
    const gauge = page.locator(".flow-gauge");
    await gauge.screenshot({ path: path.join(frames, "frame-00.png") });
    state.gas.sample = { ...sample, standard: 42.7 };
    await refresh();
    await waitReading("42.70");
    for (let i = 1; i <= 16; i++) {
      await gauge.screenshot({ path: path.join(frames, `frame-${String(i).padStart(2, "0")}.png`) });
    }
  }

  await page.emulateMedia({ reducedMotion: "reduce" });
  assert.equal(await needle.evaluate((element) => getComputedStyle(element).transitionDuration), "0s");
  state.gas.sample = { ...sample };
  await refresh();
  await page.locator("#language").selectOption("id");
  await waitReading("18,21");
  for (const width of [320, 390]) {
    await page.setViewportSize({ width, height: 900 });
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
  }
  await page.locator("#flow-overview").screenshot({ path: path.join(out, "flow-gauge-mobile.png"), style: ".main-nav{visibility:hidden}" });
  await page.reload();
  await waitReading("18,21");
  await page.locator("#nav-setup").click();
  await page.locator('input[name=reader][value=power]').check();
  await save.click();
  await page.locator("#scanstart").waitFor();
  assert.match(await page.locator("#meter-source").innerText(), /Aktif di perangkat · Meter listrik/);
  await page.locator("#nav-overview").click();
  await page.locator("#checkpoints").waitFor();
  assert.equal(await readout.count(), 0);
  console.log("PASS: saved flow serial and alarm settings, live dial, 24/48-hour WIB chart and gaps, alarm badge, HTTPS profile warning, EN/ID, reduced motion, mobile and power checkpoint return");
};
