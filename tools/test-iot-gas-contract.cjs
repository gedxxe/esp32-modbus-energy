// SPDX-License-Identifier: GPL-3.0-only
// Run after PlatformIO has installed the pinned ArduinoJson headers.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const { spawnSync } = require("node:child_process");
const { createHash } = require("node:crypto");
const { pathToFileURL } = require("node:url");

const websitePath = process.env.IOT_WEB_CONTRACT_PATH;
if (!websitePath) {
  console.log("SKIP: set IOT_WEB_CONTRACT_PATH to the website's iot-contract.js to cross-check gas uplink.");
  process.exit(0);
}

const root = path.resolve(__dirname, "..");
const jsonInclude = path.resolve(process.env.ARDUINOJSON_INCLUDE ||
  path.join(root, "firmware/.pio/libdeps/heltec_v3/ArduinoJson/src"));
const fixturesPath = path.join(root, "firmware/test/fixtures/iot-gas.json");

async function main() {
  const contract = path.resolve(websitePath);
  const { iotNodeConfig, validateIotHeartbeat, validateIotGasEvent, validateIotEvent,
    validateIotGasTrendEvent } =
    await import(pathToFileURL(contract));
  const { iotIngestHandler } = await import(pathToFileURL(path.join(path.dirname(contract), "server/iot.js")));
  assert.ok(fs.existsSync(path.join(jsonInclude, "ArduinoJson.h")), "Install the pinned firmware dependencies with PlatformIO first");

  const device = { device_id: "gas_test_source", meter_id: "gas_test_meter", meter_profile: "gas-turbine" };
  const key = "A".repeat(43);
  const header = iotNodeConfig(device, key, "https://synthetic.invalid/api/iot-ingest");
  assert.ok(header);
  const temporary = path.join(root, "tmp");
  fs.mkdirSync(temporary, { recursive: true });
  const work = fs.mkdtempSync(path.join(temporary, "gas-contract-"));
  const headerPath = path.join(work, "iot_gas_test_credentials.h");
  const executable = path.join(work, process.platform === "win32" ? "probe.exe" : "probe");
  function buildProbe(syntheticHeader) {
    fs.writeFileSync(headerPath, syntheticHeader);
    const build = spawnSync(process.env.CXX || "g++", [
      "-std=c++11", "-Wall", "-Wextra", "-Werror", "-I", work, "-I", jsonInclude,
      "-I", path.join(root, "firmware/include"),
      path.join(root, "firmware/test/gas_wire_probe.cpp"), "-o", executable,
    ], { encoding: "utf8" });
    if (build.error) throw build.error;
    assert.equal(build.status, 0, build.stderr);
  }

  try {
    buildProbe(header);
    const generated = spawnSync(executable, [], { encoding: "utf8" });
    assert.equal(generated.status, 0, generated.stderr);
    const fixtures = generated.stdout.trim().split(/\r?\n/).map(line => JSON.parse(line));
    if (process.argv.includes("--write-fixtures")) {
      fs.mkdirSync(path.dirname(fixturesPath), { recursive: true });
      fs.writeFileSync(fixturesPath, JSON.stringify(fixtures, null, 2) + "\n");
    }
    assert.deepEqual(fixtures, JSON.parse(fs.readFileSync(fixturesPath, "utf8")));
    const [heartbeat, hourly, live, alarm, trend] = fixtures;
    assert.deepEqual(validateIotHeartbeat(heartbeat), heartbeat);
    for (const value of [hourly, live, alarm])
      assert.equal(validateIotGasEvent(value).event_type, value.event_type);
    assert.equal(hourly.readings.pressure_kpa, "290.818000");
    assert.equal(alarm.readings.pressure_kpa, undefined);
    assert.equal(live.alarms, undefined);
    assert.deepEqual(alarm.alarms, ["pressure_low", "link_lost"]);
    assert.throws(() => validateIotGasEvent({ ...live, readings: { ...live.readings, active_energy_kwh: "1" } }),
      /INVALID_IOT_EVENT/);
    assert.throws(() => validateIotGasEvent({ ...hourly, captured_at: "2025-12-01T05:00:06Z" }),
      /INVALID_IOT_EVENT/);
    assert.throws(() => validateIotEvent(hourly), /INVALID_IOT_EVENT/);
    if (typeof validateIotGasTrendEvent === "function") {
      const now = Date.parse(trend.captured_at);
      assert.deepEqual(validateIotGasTrendEvent(trend, now), trend);
      assert.throws(() => validateIotGasTrendEvent({
        ...trend, readings: { standard_volume_nm3: trend.readings.standard_volume_nm3 },
      }, now), /INVALID_IOT_EVENT/);
      assert.throws(() => validateIotGasTrendEvent({ ...trend, alarms: [] }, now), /INVALID_IOT_EVENT/);
      console.log("PASS: firmware gas trend body accepted by the website validator");
    } else {
      console.log("contract check pending C1");
    }

    // Exercise the actual website ingest response with a stub at the database boundary.
    const watchUntil = 1764565245;
    async function ingest(body, watched, hits = 1) {
      const client = {
        async query(sql) {
          if (sql.startsWith("SELECT d.*")) return { rows: [device] };
          if (sql.includes("RETURNING hits")) return { rows: [{ hits }] };
          if (sql.includes("has_table_privilege")) return { rows: [{ ready: true }] };
          if (sql.includes("AS deadline")) return { rows: watched ? [{ deadline: String(watchUntil) }] : [] };
          if (sql.includes("RETURNING last_received_at")) return { rows: [{ last_received_at: "2025-12-01T05:00:03Z" }] };
          if (sql.startsWith("INSERT INTO meter_app.iot_gas_live") || /^(BEGIN|COMMIT|ROLLBACK)/.test(sql))
            return { rows: [] };
          assert.fail("Unexpected ingest fixture query");
        },
        release() {},
      };
      const response = { setHeader() {}, end(body) { this.body = body; } };
      await iotIngestHandler(() => ({ connect: async () => client }), { IOT_ENABLED: "1", IOT_GAS_ENABLED: "1" })({
        method: "POST", body, headers: {
          "x-device-id": device.device_id, "content-type": "application/json", authorization: "Bearer " + key,
        },
      }, response);
      return response;
    }
    function decode(response, kind, expected) {
      const parsed = spawnSync(executable, [kind, String(response.statusCode)], {
        input: response.body + "\n", encoding: "utf8",
      });
      assert.equal(parsed.status, expected ? 0 : 2, parsed.stderr);
      if (expected) assert.deepEqual(JSON.parse(parsed.stdout), expected);
    }
    decode(await ingest(heartbeat, false), "heartbeat", [15, 2, 0]);
    const watched = await ingest(heartbeat, true);
    decode(watched, "heartbeat", [15, 2, watchUntil]);
    decode(await ingest(alarm, true), "live", [15, 2, watchUntil]);
    decode(await ingest(live, false), "live", [15, 2, 0]);
    decode(await ingest(live, true, 121), "live", null);
    const reply = JSON.parse(watched.body);
    decode({statusCode: 200, body: JSON.stringify({...reply, heartbeat_interval_seconds: 1})},
      "heartbeat", [10, 2, watchUntil]);
    decode({statusCode: 200, body: JSON.stringify({...reply, heartbeat_interval_seconds: 90})},
      "heartbeat", [60, 2, watchUntil]);
    decode({statusCode: 200, body: JSON.stringify({...reply, device_id: "another_source"})},
      "heartbeat", null);
    console.log("PASS: website-generated gas header, firmware gas bodies and decimal precision, mixed/late body rejection, actual heartbeat/live ACKs and 429");

    const longDevice = {...device, device_id: "a".repeat(64)};
    const longHeader = iotNodeConfig(longDevice, key, "https://synthetic.invalid/api/iot-ingest");
    assert.ok(longHeader);
    buildProbe(longHeader);
    const longAck = JSON.stringify({
      event_type: "heartbeat",
      device_id: longDevice.device_id,
      server_time: "2026-12-01T17:15:27.901Z",
      live_until_utc: 1796145372,
      heartbeat_interval_seconds: 15,
      live_interval_seconds: 2,
    });
    const longAckBytes = Buffer.byteLength(longAck);
    assert.ok(longAckBytes < 511);
    decode({statusCode: 200, body: longAck}, "heartbeat", [15, 2, 1796145372]);
    console.log(`PASS: ${longAckBytes}-byte gas heartbeat ACK with a 64-character device ID`);

    if (typeof validateIotGasTrendEvent === "function") {
      buildProbe(header);
      // 4.2.0-rc.12: 120-second capture window and resends from the flash ring.
      function trendWindow(offset) {
        const run = spawnSync(executable, ["trend-window", String(offset)], { encoding: "utf8" });
        return { status: run.status, body: run.status === 0 ? JSON.parse(run.stdout) : null };
      }
      const at0 = trendWindow(0), at120 = trendWindow(120);
      assert.equal(at0.status, 0);
      assert.equal(at120.status, 0);
      assert.equal(at120.body.captured_at, "2025-12-01T05:02:00Z");
      assert.equal(at120.body.event_id, "gast_20251201T0500Z");
      assert.equal(trendWindow(121).status, 7);
      const captured = Date.parse(at120.body.captured_at);
      assert.deepEqual(validateIotGasTrendEvent(at0.body, Date.parse(at0.body.captured_at)), at0.body);
      assert.deepEqual(validateIotGasTrendEvent(at120.body, captured), at120.body);
      assert.throws(() => validateIotGasTrendEvent({ ...at120.body, captured_at: "2025-12-01T05:02:01Z" }, captured),
        /INVALID_IOT_EVENT/);
      // A resend 13 days later carries the same body and is still a valid event.
      assert.deepEqual(validateIotGasTrendEvent(at120.body, captured + 13 * 86400000), at120.body);

      // Actual website trend receipts, classified by the firmware's retire rule.
      const trend = at120.body;
      const hash = createHash("sha256").update(JSON.stringify(validateIotGasTrendEvent(trend, captured))).digest("hex");
      async function ingestTrend({ ready = true, expired = false, previous = null, hits = 1 } = {}) {
        const client = {
          async query(sql) {
            if (sql.startsWith("SELECT d.*")) return { rows: [device] };
            if (sql.includes("RETURNING hits")) return { rows: [{ hits }] };
            if (sql.includes("has_table_privilege")) return { rows: [{ ready }] };
            if (sql.includes("AS expired")) return { rows: [{ expired }] };
            if (sql.startsWith("SELECT payload_hash FROM meter_app.iot_gas_trend"))
              return { rows: previous ? [{ payload_hash: previous }] : [] };
            if (sql.includes("RETURNING last_received_at")) return { rows: [{ last_received_at: "2025-12-01T05:02:03Z" }] };
            if (/^\s*(INSERT INTO|DELETE FROM) meter_app\.iot_gas_trend/.test(sql) || /^(BEGIN|COMMIT|ROLLBACK)/.test(sql))
              return { rows: [] };
            assert.fail("Unexpected trend ingest fixture query");
          },
          release() {},
        };
        const response = { setHeader() {}, end(body) { this.body = body; } };
        await iotIngestHandler(() => ({ connect: async () => client }), { IOT_ENABLED: "1", IOT_GAS_ENABLED: "1" })({
          method: "POST", body: trend, headers: {
            "x-device-id": device.device_id, "content-type": "application/json", authorization: "Bearer " + key,
          },
        }, response);
        return response;
      }
      function retire(response, expected, status) {
        assert.equal(response.statusCode, status);
        const parsed = spawnSync(executable, ["trend-reply", String(response.statusCode), trend.event_id], {
          input: response.body + "\n", encoding: "utf8",
        });
        assert.equal(parsed.status, 0, parsed.stderr);
        assert.equal(parsed.stdout.trim(), expected);
      }
      retire(await ingestTrend(), "accepted", 201);
      retire(await ingestTrend({ previous: hash }), "accepted", 200);
      retire(await ingestTrend({ previous: "0".repeat(64) }), "rejected", 409);
      retire(await ingestTrend({ expired: true }), "rejected", 409);
      retire(await ingestTrend({ ready: false }), "retry", 503);
      retire(await ingestTrend({ hits: 121 }), "retry", 429);
      console.log("PASS: 0/120 s trend window, 121 s refused, byte-identical resend from a stored record, and website new/duplicate/conflict/expired/not-ready/429 trend replies classified for retirement");
    }
  } finally {
    for (const target of [headerPath, executable]) if (fs.existsSync(target)) fs.unlinkSync(target);
    fs.rmdirSync(work);
  }
}

main().catch(error => { console.error(error); process.exitCode = 1; });
