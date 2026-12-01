// Reject incomplete API payloads before they reach render paths. A failed refresh
// retains the last accepted snapshot and is reported by the caller as stale.
const object = (value) => value !== null && typeof value === "object";
const uint = (value, max = 0xffffffff) =>
  Number.isInteger(value) && value >= 0 && value <= max;
const serial = (value) =>
  object(value) &&
  uint(value.slave, 247) && value.slave > 0 &&
  uint(value.baud, 1000000) && value.baud > 0 &&
  ["N", "E", "O"].includes(value.parity);
const hex = (value) =>
  typeof value === "string" && /^(?:[0-9A-Fa-f]{2}(?: [0-9A-Fa-f]{2})*)?$/.test(value);
const result = (value) =>
  ["valid", "echo", "timeout", "short", "overflow", "crc", "exception", "invalid"].includes(value);
const frame = (value) =>
  serial(value) && uint(value.address, 65535) && uint(value.words, 125);

const profileKey=value=>typeof value==="string"&&/^[a-z][a-z0-9-]{0,31}$/.test(value);
const registerInfo=value=>object(value)&&uint(value.address,65535)&&[1,2].includes(value.words);
const profileInfo=value=>object(value)&&(value.profileDiscovery===undefined||typeof value.profileDiscovery==="boolean")&&(value.commissioningRequired===undefined||typeof value.commissioningRequired==="boolean")&&profileKey(value.key)&&typeof value.name==="string"&&typeof value.terminals==="string"&&uint(value.maxBaud,1000000)&&value.maxBaud>0&&Number.isFinite(value.energyScale)&&value.energyScale>0&&uint(value.ratios,65535)&&[0,2,3].includes(value.ratioWords)&&
  (value.ratioWords!==0||value.energyBasis==="meter-total")&&registerInfo(value.meterEnergy||value.secondaryEnergy)&&registerInfo(value.probe||value.currentA)&&
  ["currentA","voltageA","power","frequency","powerFactor","reactiveEnergy"].every(key=>value[key]===undefined||value[key]===null||registerInfo(value[key]));
export const validUnitView=v=>object(v)&&[v.identityValid,v.uniqueAP,v.meterConfigured,v.meterSettingsDegraded,v.networkSettingsDegraded].every(x=>typeof x==="boolean")&&
  typeof v.id==="string"&&(v.identityValid?/^[0-9A-F]{12}$/.test(v.id):v.id==="")&&
  typeof v.hostname==="string"&&/^[a-z0-9-]{1,23}$/.test(v.hostname)&&[v.meterConfigGeneration,v.networkConfigGeneration].every(x=>uint(x));
function validMeterSource(status) {
  const source = status.meterSource;
  if (source === undefined) return status.gas === undefined;
  if (!object(source) || !["power", "flow"].includes(source.mode) ||
      typeof source.ready !== "boolean" || typeof source.degraded !== "boolean" ||
      !uint(source.gaugeMax, 10000000) || source.gaugeMax === 0) return false;
  if (source.flow !== undefined && (!object(source.flow) ||
      !["slave","baud","pollMs","rollover","debounce","linkLostMs","alarmMask",
        "pressureLow","pressureHigh","flowHigh","pressureLowHysteresis",
        "pressureHighHysteresis","flowHighHysteresis"].every(key => Number.isFinite(source.flow[key])))) return false;
  if (!source.ready || source.mode === "power") return status.gas === undefined;
  if (!object(status.gas)) return false;
  const { alarms, hourly } = status.gas;
  if (alarms !== undefined && (!Array.isArray(alarms) || alarms.length > 4 ||
      !alarms.every(value => ["pressure_low", "pressure_high", "flow_high", "link_lost"].includes(value)))) return false;
  if (hourly != null && (!object(hourly) || !uint(hourly.end) || hourly.end < 1704067200 ||
      hourly.end % 3600 || !Array.isArray(hourly.values) || hourly.values.length !== 48 ||
      !hourly.values.every(value => value === null || (Number.isFinite(value) && value >= 0)))) return false;
  const sample = status.gas.sample;
  if (sample === null) return status.online === false;
  return status.online === true && object(sample) && uint(sample.ageMs, 3499) &&
    [sample.standard, sample.actual, sample.temperature, sample.pressure].every(value => value === null || Number.isFinite(value)) &&
    Number.isFinite(sample.total) && sample.total >= 0 && sample.total <= 1000000100;
}
export function validStatus(value) {
  return (
    serial(value) && validMeterSource(value) && (value.unit===undefined||validUnitView(value.unit)) && (value.profileReady===undefined||typeof value.profileReady==="boolean") && ["manual", "auto"].includes(value.direction) && (value.discoveryRunning===undefined||typeof value.discoveryRunning==="boolean") &&
    (value.profile===undefined||(profileKey(value.profile)&&profileInfo(value.meter)&&value.meter.key===value.profile&&Array.isArray(value.meterProfiles)&&value.meterProfiles.length>=1&&value.meterProfiles.length<=16&&new Set(value.meterProfiles.map(p=>p?.key)).size===value.meterProfiles.length&&value.meterProfiles.every(profileInfo))) &&
    (value.readingQuality===undefined||(object(value.readingQuality)&&[value.readingQuality.required,value.readingQuality.transportFailed,value.readingQuality.invalid].every(v=>uint(v,255))&&typeof value.readingQuality.complete==="boolean"&&!(value.readingQuality.transportFailed&~value.readingQuality.required)&&!(value.readingQuality.invalid&~value.readingQuality.required))) &&
    typeof value.token === "string" && value.token.length > 0 &&
    Array.isArray(value.slots) && value.slots.length === 9 &&
    value.slots.every((slot) => object(slot) && uint(slot.start, 1439) && typeof slot.quality_code === "string" &&
      (slot.kwh === null || (Number.isFinite(slot.kwh) && slot.kwh >= 0))) &&
    (!value.error_code || typeof value.error_code === "string") &&
    object(value.scan) &&
    ["idle", "running", "found", "cancelled", "exhausted"].includes(value.scan.phase) &&
    (value.scan.phase !== "found" || serial(value.scan.result)) &&
    (!value.led || (object(value.led) && [value.led.red, value.led.green, value.led.blue, value.led.brightness].every((v) => uint(v, 255))))
  );
}

export function validFlow(value) {
  return object(value) && uint(value.boot) && uint(value.nowUs) &&
    Array.isArray(value.events) && value.events.length <= 32 &&
    value.events.every((event) => frame(event) && (event.profile===undefined||profileKey(event.profile)) && uint(event.seq) &&
      uint(event.atUs) && uint(event.kind, 9) && event.kind > 0 &&
      result(event.result) && hex(event.bytes));
}

export function validTrace(value) {
  return object(value) && typeof value.active === "boolean" &&
    Array.isArray(value.frames) && value.frames.length <= 12 &&
    value.frames.every((row) => frame(row) && uint(row.atMs) &&
      result(row.result) && hex(row.tx) && hex(row.rx));
}

export function validHistory(value) {
  return Array.isArray(value) && value.length <= 31 && value.every((row) =>
    object(row) && uint(row.day) && row.day > 0 &&
    typeof row.date === "string" && /^\d{4}-\d{2}-\d{2}$/.test(row.date));
}

export function validSystem(value) {
  return object(value) && Array.isArray(value.cores) && value.cores.length === 2 &&
    value.cores.every((core, index) => object(core) && core.id === index &&
      (core.load === null || (Number.isFinite(core.load) && core.load >= 0 && core.load <= 100))) &&
    Array.isArray(value.tasks) && value.tasks.length <= 64 &&
    value.tasks.every((task) => object(task) && typeof task.name === "string" &&
      uint(task.core, 1) && uint(task.priority, 255) && uint(task.stackFreeMin) &&
      ["running", "ready", "blocked", "suspended", "deleted", "invalid"].includes(task.state));
}

const ipv4 = (value) => typeof value === "string" && (value === "" ||
  (/^\d{1,3}(?:\.\d{1,3}){3}$/.test(value) && value.split(".").every((part) => Number(part) <= 255)));
export function validNetworkView(value) {
  return object(value) && (value.attempt===undefined||(
    object(value.attempt)&&["idle","preparing","connecting","addressing","online","failed"].includes(value.attempt.stage)&&
    [value.attempt.id,value.attempt.elapsedMs,value.attempt.lastFailedId,value.attempt.lastReason].every(v=>uint(v))&&
    Number.isInteger(value.attempt.lastApiCode)&&typeof value.attempt.lastError==="string"&&value.attempt.lastError.length<=64&&
    typeof value.attempt.apiStep==="string"&&value.attempt.apiStep.length<=64)) && [value.hasCustomIdentity,value.associated].every(v=>v===undefined||typeof v==="boolean") && (value.auth===undefined||([value.hasEnterpriseCredentials,value.enterpriseProvisioning,value.flashEncrypted].every(v=>typeof v==="boolean")&&uint(value.disconnectReason,65535)&&Number.isInteger(value.apiCode)&&uint(value.attempts))) && (value.auth===undefined||["personal","open","peap"].includes(value.auth)) && (value.error===undefined||["","enterprise_clock_required","enterprise_ca_missing","enterprise_api_failed","station_config_failed","enterprise_authentication_rejected","authentication_failed","ssid_unavailable","handshake_timeout","beacon_timeout","association_failed","link_lost","connection_timeout","dhcp_timeout","station_disconnect_timeout","network_event_overflow"].includes(value.error)) && (value.caFingerprint===undefined||value.caFingerprint===""||/^[a-f0-9]{64}$/.test(value.caFingerprint)) && (value.serverName===undefined||(typeof value.serverName==="string"&&value.serverName.length<=253)) && ["ap", "client", "dual"].includes(value.mode) &&
    ["ap", "client", "dual"].includes(value.activeMode) &&
    ["applying", "ap", "online", "fallback", "connecting", "addressing", "failed", "preparing", "ap_unavailable"].includes(value.phase) &&
    [value.pending, value.connected, value.apActive, value.hasPassword, value.stored].every((v) => typeof v === "boolean") &&
    validAPIP(value.configuredAPIP) && typeof value.ssid === "string" && value.ssid.length <= 32 &&
    typeof value.apSSID === "string" && value.apSSID.length <= 32 &&
    [value.clientIP, value.apIP, value.address].every(ipv4) && Number.isFinite(value.rssi);
}
export function validDiagnostic(value) {
  return object(value) && typeof value.log === "string" && value.log.length <= 8192 &&
    typeof value.active === "boolean" && typeof value.busy === "boolean" &&
    uint(value.generation) && uint(value.discardedBytes) && uint(value.pendingCommands, 32) &&
    object(value.evidence) && Object.values(value.evidence).every((v) => typeof v === "boolean" || uint(v)) &&
    serial(value.settings) && ["manual", "auto"].includes(value.settings.direction) &&
    ["rx", "tx", "dir", "timeout", "gap", "settle", "probe", "words", "status"].every((key) => uint(value.settings[key], 65535));
}

export function validAPIP(text) {
  if(!ipv4(text)||!text)return false;const [a,b,,d]=text.split(".").map(Number);
  return d>0&&d<255&&(a===10||(a===172&&b>=16&&b<=31)||(a===192&&b===168));
}
export function validWifiScan(value) {
  return object(value)&&["idle","scanning","ready","failed"].includes(value.phase)&&uint(value.generation)&&uint(value.ageMs)&&(!value.error||["radio_start","radio_enable","radio_failed","radio_timeout"].includes(value.error))&&(value.attempts===undefined||uint(value.attempts,3))&&(value.driverCode===undefined||Number.isInteger(value.driverCode))&&Array.isArray(value.networks)&&value.networks.length<=16&&value.networks.every((row)=>object(row)&&typeof row.ssid==="string"&&row.ssid.length>0&&row.ssid.length<=32&&Number.isInteger(row.rssi)&&typeof row.open==="boolean"&&typeof row.supported==="boolean"&&(row.security===undefined||["open","wpa-personal","wpa2-personal","wpa-mixed","wpa3-personal","wpa2-wpa3-personal","wpa2-enterprise","unsupported"].includes(row.security))&&uint(row.channel,14));
}

export const CHECKPOINT_MINUTES=[360,390,420,450,480,1020,1050,1080,1110,1140];
export function validCheckpoints(value){
  if(!object(value)||!uint(value.day)||typeof value.date!=="string"||!uint(value.revision)||value.windowSeconds!==5||
     typeof value.durable!=="boolean"||typeof value.archived!=="boolean"||typeof value.backlog!=="boolean"||
     !Array.isArray(value.rows)||value.rows.length!==CHECKPOINT_MINUTES.length)return false;
  if(value.day===0?value.date!=="":(value.day<Math.floor(1704067200/86400)||value.day>Math.floor(4102444799/86400)||value.date!==new Date(value.day*86400000).toISOString().slice(0,10)))return false;
  return value.rows.every((row,i)=>{
    if(!object(row)||row.minute!==CHECKPOINT_MINUTES[i]||!["waiting","recorded","missed"].includes(row.status))return false;
    if(row.status!=="recorded")return row.kwh===null&&row.startedUTC===null&&row.capturedUTC===null&&row.delaySeconds===null&&row.difference===null;
    const target=value.day*86400+row.minute*60-25200;
    return Number.isFinite(row.kwh)&&row.kwh>=0&&uint(row.startedUTC)&&uint(row.capturedUTC)&&row.startedUTC>=target&&
      row.capturedUTC>=row.startedUTC&&row.capturedUTC-row.startedUTC<=2&&row.capturedUTC-target===row.delaySeconds&&uint(row.delaySeconds,5)&&
      (row.meterId===undefined||uint(row.meterId,65535))&&(row.profile===undefined||profileKey(row.profile))&&uint(row.raw)&&uint(row.slave,247)&&row.slave>0&&[row.ptNum,row.ptDen,row.ct].every(v=>uint(v,9999)&&v>0)&&
      (row.difference===null||(i!==0&&i!==5&&Number.isFinite(row.difference)&&row.difference>=0));
  });
}

export const validLoRaView=v=>object(v)&&uint(v.revision)&&[v.ready,v.enabled,v.stored,v.available,v.paired,v.hasKey].every(x=>typeof x==="boolean")&&uint(v.phase,6)&&Number.isInteger(v.code)&&uint(v.frequencyHz,928000000)&&v.frequencyHz>=863000000&&[125,250,500].includes(v.bandwidthKHz)&&uint(v.sf,12)&&v.sf>=7&&uint(v.cr,8)&&v.cr>=5&&uint(v.powerDbm,22)&&uint(v.preamble,64)&&v.preamble>=8&&uint(v.syncWord,255)&&uint(v.nodeId,65534)&&v.nodeId>0&&uint(v.gatewayId,65534)&&v.gatewayId>0&&v.nodeId!==v.gatewayId&&uint(v.networkId,65535)&&v.networkId>0&&uint(v.intervalMs,3600000)&&v.intervalMs>=30000&&uint(v.ackMs,60000)&&v.ackMs>=1000&&uint(v.retries,4)&&["authErrors","addressErrors","replayErrors","lastTxSequence","lastRxSequence","tx","rx","acks","timeouts","rejected","crcErrors","drops","lastRxAgeMs","waitMs","airtimeMs"].every(k=>uint(v[k]))&&Number.isFinite(v.rssi)&&Number.isFinite(v.snr);
export const validRecoveryView=v=>object(v)&&uint(v.resetCode,32)&&["none","nvs","filesystem","staging","previous-day"].includes(v.source)&&[v.nvsVerified,v.fsVerified,v.durable,v.backlog].every(x=>typeof x==="boolean");
