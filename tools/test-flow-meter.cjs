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
  await save.click();
  await page.waitForFunction(() => document.querySelector("#meter-source")?.textContent.includes("Active on device · Gas flow meter"));
  assert.equal(calls.find(({ url }) => url === "/api/meter-source").data.get("gaugeMax"), "50");
  assert.equal(await page.locator("#scanstart").count(), 0);
  assert.equal(await page.locator("#diagnostic-console").count(), 0);
  await page.locator("#raw-trace").waitFor();
  await page.locator("#nav-overview").click();
  await waitReading("—");
  assert.equal(await needle.getAttribute("visibility"), "hidden");
  assert.equal(await page.locator("#checkpoints").count(), 0);
  state.gas.sample = { ...sample };
  await refresh();
  await waitReading("18.21");
  assert.match(await page.locator(".flow-process").innerText(), /16,094.29 Nm³/);
  assert.equal(await needle.evaluate((element) => getComputedStyle(element).transitionDuration), "0.55s");
  await page.waitForFunction(() => !document.querySelector(".flow-needle")?.getAnimations().length);
  await page.locator("#flow-overview").screenshot({ path: path.join(out, "flow-gauge-desktop.png") });

  state.gas.sample = { ...sample, standard: 72.5 };
  await refresh();
  await waitReading("72.50");
  assert.match(await needle.getAttribute("style"), /rotate\(120deg\)/);
  assert.match(await page.locator(".flow-caption").innerText(), /exceeds/);
  state.gas.sample = { ...sample, standard: 0 };
  await refresh();
  await waitReading("0.00");
  assert.equal(await needle.getAttribute("visibility"), "visible");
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
  await page.locator("#flow-overview").screenshot({ path: path.join(out, "flow-gauge-mobile.png") });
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
  console.log("PASS: saved power/flow switch, invalid scale, zero/over-range/stale readings, EN/ID, reduced motion, mobile and power checkpoint return");
};
