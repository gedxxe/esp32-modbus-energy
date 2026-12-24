// Exercise the compressed assets embedded in the firmware, using simulated APIs.
const fs = require("node:fs");
const path = require("node:path");
const http = require("node:http");
const zlib = require("node:zlib");
const crypto = require("node:crypto");
const assert = require("node:assert/strict");
const testRequest = require("./test-request.cjs");
const testFlow = require("./test-flow.cjs");
const { chromium } = require(process.argv[2] || "playwright");
const root = path.resolve(__dirname, "..");
const version = fs
  .readFileSync(path.join(root, "firmware/include/version.h"), "utf8")
  .match(/FIRMWARE_VERSION\[\] = "([^"]+)"/)[1];
// Legacy status fixture used only by the RGB compatibility checks.
const rgbPin = 35;
const manifest = JSON.parse(
  fs.readFileSync(path.join(root, "web/bundle.json")),
);
const header = fs.readFileSync(
  path.join(root, "firmware/include/web_ui.h"),
  "utf8",
);
// The console reference names the pins of the board in both languages.
const boardPins = fs.readFileSync(
  path.join(root, "firmware/lib/FortMeter/src/HeltecBoardPins.h"), "utf8");
const boardPin = (name) => boardPins.match(new RegExp(`\\b${name} = (\\d+)`))[1];
const [pinTx, pinRx, pinDe] = ["PIN_TX", "PIN_RX", "PIN_RS485_DE"].map(boardPin);
const references = fs.readFileSync(path.join(root, "web/i18n.js"), "utf8")
  .match(/diag_reference: ".*"/g);
assert.equal(references.length, 2);
for (const text of references)
  assert.match(text, new RegExp(`RX ${pinRx}, TX ${pinTx}, direction manual \\w+ ${pinDe},`));
assert(fs.readFileSync(path.join(root, "web/components/DiagnosticConsole.jsx"), "utf8")
  .includes(`pins ${pinRx} ${pinTx} `));
const embedded = Object.fromEntries(
  [
    ...header.matchAll(
      /const uint8_t (WEB_[A-Z_]+)\[\] PROGMEM = \{([\s\S]*?)\};/g,
    ),
  ].map(([, name, bytes]) => [
    name,
    Buffer.from(
      [...bytes.matchAll(/0x([a-f0-9]{2})/g)].map((match) =>
        parseInt(match[1], 16),
      ),
    ),
  ]),
);
for (const asset of Object.values(manifest.assets)) {
  assert.equal(embedded[asset.symbol].length, asset.gzip);
  assert.equal(
    crypto.createHash("sha256").update(embedded[asset.symbol]).digest("hex"),
    asset.sha256,
  );
  assert.equal(zlib.gunzipSync(embedded[asset.symbol]).length, asset.raw);
}
const upstream = JSON.parse(
  fs.readFileSync(path.join(root, "web/vendor/react-bits/upstream.json")),
);
for (const [file, sha] of Object.entries(upstream.files)) {
  const source = Buffer.from(
    fs
      .readFileSync(path.join(root, "web/vendor/react-bits", file), "utf8")
      .replace(/\r\n/g, "\n"),
  );
  const hash = crypto
    .createHash("sha1")
    .update(Buffer.concat([Buffer.from(`blob ${source.length}\0`), source]))
    .digest("hex");
  assert.equal(hash, sha, "React Bits upstream file changed: " + file);
}
const starts = [360, 390, 420, 450, 480, 510, 990, 1020, 1050];
let online = true,
  fail = false,
  scanMode = "running",
  rejectScan = false,
  hangScan = false,
  malformedStatus = false,
  malformedFlow = false,
  malformedTrace = false,
  malformedHistory = false,
  malformedSystem = false,
  malformedNetwork = false, malformedDiagnostic = false, malformedDisplay=false, malformedCheckpoints=false, malformedCaptureArchive=false,
  diagnosticHold = false,
  delayedControls = 0,
  rejectNextControl = false;
let traceFail = false,
  traceRequests = 0;
const trace = {
  version,
  generation: 0,
  active: false,
  count: 0,
  capacity: 12,
  txPin: 42,
  rxPin: 40,
  frames: [],
};
const calls = [],
  assetRequests = new Set();
let crashDownloadError = [403, "ap_required"];
let crashAnswers = []; // answers to the download before the dump itself
const crashBytes = Buffer.from([0, 1, 2, 255]);
const meterCatalog=[
 {key:"fort",name:"Fort",primaryFloat:138,terminals:"58 / A · 59 / B",maxBaud:38400,energyScale:.001,ratios:44,ratioWords:3,currentA:{address:88,words:2},voltageA:{address:66,words:2},power:{address:106,words:2},frequency:{address:128,words:1},secondaryEnergy:{address:130,words:2}},
 {key:"acrel-adl400",name:"Acrel ADL400",adl400:true,terminals:"21 / A1 · 22 / B1",maxBaud:19200,energyScale:.01,ratios:141,ratioWords:2,probe:{address:0,words:2},currentA:{address:21260,words:2},voltageA:{address:21248,words:2},power:{address:106,words:1},powerFactor:{address:21296,words:2},frequency:{address:21298,words:2},secondaryEnergy:{address:0,words:2}},
 {key:"habuer",name:"Habuer",terminals:"A / B · use meter labels",maxBaud:38400,energyScale:.1,energyBasis:"meter-total",coherentSnapshot:true,ratios:0,ratioWords:0,probe:{address:48,words:2},currentA:null,voltageA:null,power:null,powerFactor:{address:48,words:2},frequency:{address:50,words:2},secondaryEnergy:{address:52,words:2},reactiveEnergy:{address:53,words:2}},
 {key:"acrel-acr",primaryFloat:71,name:"Acrel ACR10R-DxxTE",terminals:"A / B labels",maxBaud:38400,energyScale:1,energyBasis:"meter-total",coherentSnapshot:true,commissioningRequired:true,ratios:0,ratioWords:0,probe:{address:100,words:1},currentA:{address:100,words:1},voltageA:{address:97,words:1},power:{address:103,words:1},frequency:{address:119,words:1},powerFactor:{address:115,words:1},secondaryEnergy:{address:71,words:2},reactiveEnergy:{address:75,words:2}},
 {key:"acrel-apm",primaryFloat:3000,name:"Acrel APM800/801/810",terminals:"21 / A1 · 22 / B1",maxBaud:38400,energyScale:.001,energyBasis:"meter-total",coherentSnapshot:true,commissioningRequired:true,ratios:0,ratioWords:0,probe:{address:252,words:1},currentA:{address:1100,words:2},voltageA:{address:1120,words:2},power:{address:1156,words:2},frequency:{address:252,words:1},powerFactor:{address:1183,words:1},secondaryEnergy:{address:3000,words:2},reactiveEnergy:{address:3004,words:2}},
 {key:"schneider-pm5100-dr",profileDiscovery:true,primaryFloat:2703,name:"Schneider PM5110 (D+R kWh)",terminals:"RS485 + / - (meter labels)",maxBaud:38400,energyScale:1,energyBasis:"meter-total",coherentSnapshot:false,commissioningRequired:false,ratios:0,ratioWords:0,probe:{address:2703,words:2},currentA:{address:2999,words:2},voltageA:{address:3027,words:2},power:{address:3059,words:2},frequency:{address:3109,words:2},powerFactor:{address:3083,words:2},secondaryEnergy:{address:2703,words:2},reactiveEnergy:{address:2707,words:2}}

];
const state = {
  unit:{id:"020000123456",hostname:"energy-020000123456",identityValid:true,uniqueAP:true,meterConfigured:true,meterSettingsDegraded:false,networkSettingsDegraded:false,meterConfigGeneration:2,networkConfigGeneration:3},
  hardwareTarget: "heltec-v3.4",
  version,profile:"fort",meter:meterCatalog[0],meterProfiles:meterCatalog,
  token: "test-session",
  meterSource: { mode: "power", ready: true, degraded: false, gaugeMax: 50, flow: {
    slave: 1, baud: 9600, pollMs: 1000, rollover: 100000000,
    alarmMask: 0, debounce: 3, linkLostMs: 10000,
    pressureLow: 0, pressureLowHysteresis: 0, pressureHigh: 50000, pressureHighHysteresis: 0,
    flowHigh: 50, flowHighHysteresis: 0,
  } },
  display:{available:true,idleSeconds:60,stored:false,storageOK:true,sleeping:false,startupSound:true},
  lora:{revision:0,ready:true,enabled:false,stored:false,available:false,paired:false,phase:0,code:0,frequencyHz:915000000,bandwidthKHz:125,sf:7,cr:5,powerDbm:14,preamble:8,syncWord:18,nodeId:2,gatewayId:1,networkId:1,intervalMs:60000,ackMs:10000,retries:2,hasKey:false,authErrors:0,addressErrors:0,replayErrors:0,lastTxSequence:0,lastRxSequence:0,tx:0,rx:0,acks:0,timeouts:0,rejected:0,crcErrors:0,drops:0,lastRxAgeMs:0,rssi:0,snr:0,waitMs:0,airtimeMs:0},
  adaptiveLora:{upstreamCommit:"c95ee94bd9d8a8faf2d600e053f406cc01cbeabe",payloadCeiling:32,storedStack:"v1",activeStack:"v1",rebootRequired:false,stackCorrupt:false,stackGeneration:0,telemetryPolicy:"https_offline",telemetryMinutes:10,active:false,
    credential:{stored:false,error:"credential_absent"},
    delivery:{stream:"power_checkpoints",cursorKnown:false,pending:false,waiting:false,offered:0,accepted:0,retried:0,telemetrySent:0,telemetryDropped:0,skippedInvalid:0,cursorWrites:0,cursorWriteFailures:0,lastResult:"none",error:""},
    link:{started:false,phase:"off",error:"",radioCode:0,registered:0,frame:0,gatewaySeen:false,dataSf:0,scheduleIssue:0,payloadPending:false,submitted:0,accepted:0,missing:0,unknown:0,notAdmitted:0,authDrops:0,cryptoLate:0,radioErrors:0,logDropped:0,httpsHealthy:true,stackFreeMin:0}},
  recovery:{resetCode:9,source:"staging",nvsVerified:true,fsVerified:true,durable:true,backlog:false},
  storageRecovery:{mounted:true,partitionFound:true,retryAttempts:0,retrySucceeded:false,retryResult:"not_requested"},
  network: {auth:"personal",hasEnterpriseCredentials:false,hasCustomIdentity:false,serverName:"",caFingerprint:"",error:"",disconnectReason:0,apiCode:0,attempts:0,enterpriseProvisioning:true,flashEncrypted:false,configuredAPIP:"192.168.4.1",mode:"ap",activeMode:"ap",ssid:"",hasPassword:false,stored:true,pending:false,connected:false,rssi:0,clientIP:"",apIP:"192.168.4.1",apSSID:"Midea Engineering-020000123456",apActive:true,address:"192.168.4.1",phase:"ap"},
  control: { accepted: 0, completed: 0, rejected: 0, lastError: "", pending: 0, results: [] },
  rtc: true,
  storage: true,
  ratios: true,
  muted: false,
  led: {
    available: true,
    pin: rgbPin,
    mode: "hue",
    brightness: 128,
    period: 8000,
    red: 0,
    green: 184,
    blue: 169,
    stored: false,
    storageOK: true,
  },
  energy: 128432.728,
  power: 48.62,
  age: 1,
  ratio: 80,
  slave: 1,
  baud: 9600,
  parity: "N",
  direction: "manual",
  currentA: 4.9943, voltageA: 230.12, frequency: 50.0, secondaryEnergy: 1605.4091,
  crcErrors: 0,
  timeouts: 2,
  rejected: 0,
  heap: 180000,
  uptime: 11300,
  error: "Reading valid",
  error_code: "acquisition_ok",
  clock: "08:42:16",clockEpoch:Math.floor(Date.parse("2026-10-26T01:42:16Z")/1000),clockSampleAgeMs:0,clockRevision:0,
  date: "2026-10-26",
  dayDate: "2026-10-26",
  slots: starts.map((start, i) => ({
    start,
    kwh: i < 5 ? [21.32, 24.85, 23.11, 25.68, 22.44][i] : i === 5 ? 9.12 : null,
    quality_code: i < 5 ? "complete_estimated" : i === 5 ? "active" : "waiting",
  })),
  scan: { phase: "idle", tested: 0, total: 0 },
};
const captureMinutes=[360,390,420,450,480,1020,1050,1080,1110,1140];
function checkpointFixture(day,complete=false){
  return {day,date:new Date(day*86400000).toISOString().slice(0,10),revision:7,windowSeconds:5,durable:true,archived:true,backlog:false,
    rows:captureMinutes.map((minute,i)=>{
      const recorded=complete||i<5&&i!==2,target=day*86400+minute*60-25200;
      return {minute,status:recorded?"recorded":i===2?"missed":"waiting",kwh:recorded?128400+i*8:null,startedUTC:recorded?target+(i===1?2:0):null,capturedUTC:recorded?target+(i===1?3:1):null,
        delaySeconds:recorded?(i===1?3:1):null,raw:recorded?(128400+i*8)*1000:null,slave:recorded?1:null,ptNum:recorded?1:null,ptDen:recorded?1:null,ct:recorded?1:null,
        difference:recorded&&i!==0&&i!==5&&(complete||i===1||i===4)?8:null};
    })};
}
state.checkpoints=checkpointFixture(Math.floor((state.clockEpoch+25200)/86400));
const historicalCheckpoints=checkpointFixture(state.checkpoints.day-1,true);

// Simulated instrumentation only; exported screenshots are representative.
let wifiScanGeneration=0,wifiScanRequests=0,wifiScanFinish=0,wifiDropAck=false,wifiReadFailures=0,wifiRadioFailure="",wifiReadDelay=0;
const nearbyNetworks=[{ssid:"Plant WiFi",rssi:-80,channel:1,open:false,supported:true},{ssid:"Plant WiFi",rssi:-48,channel:6,open:false,supported:true},{ssid:"Open test network",rssi:-62,channel:11,open:true,supported:true},{ssid:"Guest WiFi",rssi:-70,channel:1,open:false,supported:true}];
if(process.argv.includes("--enterprise-only"))nearbyNetworks.push({ssid:"Corporate test",rssi:-40,channel:6,open:false,supported:true,security:"wpa2-enterprise"});
let flowBoot = 1;
let flowSequence = 0,
  flowEvents = [],
  flowAuto = true,
  flowGap = false,
  lastFlowFrame = 0,
  diagnosticRequests = 0,
  systemRequests = 0;
const diagnostic = {
  version,
  generation: 0,
  active: false,
  busy: false,
  discardedBytes: 0,
  pendingCommands:0,
  settings:{slave:1,baud:9600,parity:"N",rx:40,tx:42,dir:41,direction:"manual",timeout:2000,gap:200,settle:100,probe:88,words:2,status:0xE2},
  evidence: { requests: 0 },
  log: "",
};
function appendFlow(outcome="valid") {
  const gas = state.meterSource.mode === "flow";
  const profile = state.meter, reg = gas ? {address:0,words:12} : profile.secondaryEnergy, slave = gas ? 1 : state.slave;
  if (gas && !state.gas?.sample) outcome="timeout";
  const tx=rtuHex([slave,3,reg.address>>8,reg.address&255,0,reg.words]);
  const data=profile.key==="habuer"?[0,1,226,64]:profile.key==="acrel-adl400"?[0,0,0x26,0x46]:[0,0,3,232];
  const rx=gas?"01 03 18 4D F0 42 09 69 1D 43 91 FA 75 40 D4 B3 88 41 91 00 00 43 20 93 AB 42 BC 56 01":rtuHex([slave,3,data.length,...data]);
  const now = Math.floor((Date.now() % 1000000) * 1000);
  for (const [kind, offset, result] of [
    [1, 80000, "invalid"],
    [2, 70000, "invalid"],
    ...(outcome==="timeout"?[]:[[3, 60000, "invalid"]]),
    [outcome==="timeout"?6:4, 50000, outcome],
  ])
    flowEvents.push({
      seq: ++flowSequence,
      atUs: (now - offset) >>> 0,
      kind,
      rxPin:40,txPin:42,dirPin:41,
      baud: 9600,
      parity: "N",
      slave,
      profile: gas ? "gas-turbine" : profile.key,
      address: reg.address,
      words: reg.words,
      diagnostic: diagnostic.active,
      overflow: false,
      result,
      bytes:
        kind===6?"":kind < 3 ? tx : rx,
    });
  flowEvents = flowEvents.slice(-32);
}
function rtuHex(bytes){let crc=65535;for(const byte of bytes){crc^=byte;for(let bit=0;bit<8;bit++)crc=(crc>>1)^((crc&1)?0xa001:0);}return [...bytes,crc&255,crc>>8].map(b=>b.toString(16).padStart(2,"0").toUpperCase()).join(" ");}
function labEvidence(index=0){
 const profile=meterCatalog[index],slave=index+1,queries=profile.adl400?[profile.probe,{address:profile.ratios,words:1},{address:profile.ratios+1,words:1}]:[profile.probe||profile.currentA,profile.secondaryEnergy,...(profile.ratioWords?[{address:profile.ratios,words:profile.ratioWords}]:[])];
 const probes=queries.map(({address,words})=>{const tx=rtuHex([slave,3,address>>8,address&255,0,words]);
  let data=Array(words*2).fill(0);if(words===3)data=[0,1,0,1,0,80];else if(words===1)data=[0,123];else data=[0,0,3,232];
  if(profile.key==="habuer")data=address===48?[63,96,0,0]:[0,1,226,64];
  if(index>=3){const bytes=Buffer.alloc(4);bytes.writeFloatBE(index===3?1234.5:589000);data=address===profile.secondaryEnergy.address?[...bytes]:words===1?[0x13,0x88]:[0,0,0,123];}
  const rx=rtuHex([slave,3,data.length,...data]);return {address,words,attempts:2,confirmed:true,data:true,tx,replies:[0,1].map(()=>({status:0,accepted:true,truncated:false,attemptMs:221,tx,txBytes:8,rx}))};});
 return {slave,baud:9600,parity:"N",stopBits:1,direction:"manual",boot:99,run:1,utc:1793185200,elapsedMs:2000,requests:2*probes.length,timeouts:0,crcErrors:0,rejected:0,exceptions:0,mapEvidence:1<<index,mappingHints:[profile.key],confirmed:true,probes};
}

const defaultLabPlan=meterCatalog.map(p=>p.key==="acrel-adl400"?{...p,secondaryEnergy:{address:10,words:2}}:p).flatMap(p=>[p.probe||p.currentA,p.secondaryEnergy,...(p.ratioWords?[{address:p.ratios,words:p.ratioWords}]:[])]).slice(0,8);
const lab={schema:1,version,ready:true,storageOK:true,activeId:0,error:"",discovery:{plan:defaultLabPlan,phase:"idle",run:0,tested:0,total:0,elapsedMs:0,requests:0,timeouts:0,crcErrors:0,rejected:0,exceptions:0},current:{...labEvidence(),run:0,confirmed:false,probes:[]},findings:[],saved:[]};
let labRequests=0,labHold=false,labMalformed=false,labNextId=1;
const server = http.createServer((req, res) => {
  const font = {"/fonts/inter.woff2":"InterVariable-Latin.woff2","/fonts/display.woff2":"OverusedGrotesk-Variable-Latin.woff2"}[req.url];
  if (font) {
    res.writeHead(200, { "Content-Type": "font/woff2", "Cache-Control": "no-store" });
    res.end(fs.readFileSync(path.join(root, "firmware/assets/fonts", font)));
    return;
  }
  const asset = manifest.assets[req.url];
  if(req.url==="/storage-recovery"){
    const source=fs.readFileSync(path.join(root,"firmware/include/storage_recovery_page.h"),"utf8");
    res.setHeader("Content-Type","text/html; charset=utf-8");
    res.end(source.match(/R"RECOVERY\(([\s\S]+)\)RECOVERY"/)[1]);
    return;
  }
  if (asset) {
    assetRequests.add(req.url);
    res.writeHead(200, {
      "Content-Type": asset.mime,
      "Content-Encoding": "gzip",
      "Cache-Control": "no-store",
    });
    res.end(embedded[asset.symbol]);
    return;
  }
  res.setHeader("Content-Type", "application/json");
  if(req.method==="GET" && req.url==="/api/crash"){
    calls.push({url:req.url});
    res.end(JSON.stringify({coreDump:Boolean(state.recovery.crash),...state.recovery}));
    return;
  }
  if(req.method==="POST" && req.url==="/api/crash/download"){
    let body="";req.on("data",(part)=>{body+=part;}).on("end",()=>{
      const data=new URLSearchParams(body);
      calls.push({url:"/api/crash/download",data});
      const answer=data.get("token")!==state.token?[403,"invalid_token"]:crashDownloadError||[202,"crash_press"];
      res.statusCode=answer[0];
      res.end(JSON.stringify({code:answer[1],address:answer[0]===202?"192.168.4.3":undefined}));
    });
    return;
  }
  if(req.method==="GET" && req.url.startsWith("/api/crash/download?")){
    const data=new URL(req.url,"http://localhost").searchParams;
    calls.push({url:"/api/crash/download",data});
    const failure=data.get("token")===state.token?crashAnswers.shift():[403,"invalid_token"];
    if(failure){
      res.statusCode=failure[0];
      res.end(JSON.stringify({code:failure[1]}));
    }else{
      res.setHeader("Content-Type","application/octet-stream");
      res.setHeader("Content-Disposition",'attachment; filename="coredump-6445df2bc0123456.bin"');
      res.end(crashBytes);
    }
    return;
  }
  if(req.url.startsWith("/api/storage/inspect?")){
    const data=new URL(req.url,"http://localhost").searchParams;
    assert.equal(req.method,"GET");
    assert.equal(data.get("token"),state.token);
    calls.push({url:"/api/storage/inspect",data});
    res.end(JSON.stringify({partition:{address:0x610000,size:0x1e0000},erasedSectors:479,programmedSectors:1,
      firstProgrammedOffset:8,block0:"ffffffffffffffff6c6974746c656673"+"ff".repeat(16),block1:"ff".repeat(32),looksLike:"littlefs"}));
    return;
  }
  if(req.url==="/api/network/scan"){
    if(req.method==="POST"){let body="";req.on("data",chunk=>body+=chunk);req.on("end",()=>{const data=new URLSearchParams(body);assert.equal(data.get("token"),state.token);calls.push({url:req.url,data});++wifiScanRequests;if(Date.now()>=wifiScanFinish){++wifiScanGeneration;wifiScanFinish=Date.now()+800;}if(wifiDropAck){wifiDropAck=false;res.destroy();return;}res.statusCode=202;res.end(JSON.stringify({code:"wifi_scanning"}));});}
    else {
      if(wifiReadFailures>0){--wifiReadFailures;res.statusCode=503;res.end("{}");return;}
      const respond=()=>res.end(JSON.stringify({phase:!wifiScanGeneration?"idle":Date.now()<wifiScanFinish?"scanning":wifiRadioFailure?"failed":"ready",generation:wifiScanGeneration,ageMs:0,attempts:wifiRadioFailure?3:1,error:wifiRadioFailure,driverCode:wifiRadioFailure?0x3006:0,networks:nearbyNetworks}));
      if(wifiReadDelay)setTimeout(respond,wifiReadDelay);else respond();
    }
    return;
  }
  if (req.url.startsWith("/api/uart?")) {
    if (flowAuto && Date.now() - lastFlowFrame > 1200) {
      lastFlowFrame = Date.now();
      appendFlow();
    }
    const after = Number(
      new URL(req.url, "http://localhost").searchParams.get("after"),
    );
    res.end(
      JSON.stringify({
        autoDirection: state.direction === "auto",
        boot: flowBoot,
        sequence: flowSequence,
        nowUs: Math.floor((Date.now() % 1000000) * 1000),
        capacity: 32,
        gap: flowGap,
        diagnosticActive: diagnostic.active,
        more:flowEvents.filter((e)=>!after||e.seq>after).length>8,
        events: malformedFlow ? [null] : flowEvents.filter((e) => !after || e.seq > after).slice(0,8),
      }),
    );
    return;
  }
  if (req.url === "/api/diagnostic" && req.method === "GET") {
    ++diagnosticRequests;
    if (diagnosticHold) return;
    res.end(JSON.stringify(malformedDiagnostic ? {...diagnostic,settings:null} : diagnostic));
    return;
  }
  if (req.url === "/api/system") {
    ++systemRequests;
    if (malformedSystem) { res.end(JSON.stringify({ cores: [null], tasks: [null] })); return; }
    res.end(
      JSON.stringify({
        cpuMHz: 240,
        taskCount: 18,
        heapFree: 143360,
        heapMin: 122880,
        heapLargest: 102400,
        heapTotal: 250000,
        psramFree: 0,
        psramTotal: 0,
        uiCycleMs: 5,
        acquisitionCycleMs: 101,
        commandQueue: 0,
        diagnosticQueue: 0,
        cores: [
          { id: 0, load: 17.4 },
          { id: 1, load: 6.2 },
        ],
        tasks: [
          {
            name: "loopTask / HTTP + UI",
            core: 0,
            state: "running",
            priority: 1,
            stackFreeMin: 9216,
          },
          {
            name: "meter-acquisition / UART",
            core: 1,
            state: "blocked",
            priority: 2,
            stackFreeMin: 8192,
          },
          {
            name: "IDLE0",
            core: 0,
            state: "ready",
            priority: 0,
            stackFreeMin: 1024,
          },
          {
            name: "IDLE1",
            core: 1,
            state: "ready",
            priority: 0,
            stackFreeMin: 1024,
          },
        ],
      }),
    );
    return;
  }
  if(req.url.startsWith("/api/meter-lab")&&req.method==="GET"){
    ++labRequests;if(req.url.includes("download=1"))res.setHeader("Content-Disposition","attachment; filename=meter-lab-report.json");
    res.setHeader("Content-Type","application/json");res.end(JSON.stringify(labMalformed?{...lab,saved:[null]}:lab));return;
  }
  if (req.url === "/api/status") {
    if (fail) {
      res.statusCode = fail === true ? 503 : fail;
      res.end("{}");
      return;
    }
    res.end(
      JSON.stringify({
        ...state,
        ...(state.meterSource.mode === "flow" ? { energy: null, power: null, age: null } : {}),
        display:malformedDisplay?{idleSeconds:"bad"}:state.display,
        network: malformedNetwork ? {...state.network,address:{bad:true}} : state.network,
        slots: malformedStatus ? Array(9).fill(null) : state.slots,
        online: state.meterSource.mode === "flow" ? Boolean(state.gas?.sample) : online && state.scan.phase !== "running" && !diagnostic.active,
        checkpoints:malformedCheckpoints?{...state.checkpoints,rows:[]} : state.checkpoints,
        diagnosticActive: diagnostic.active,
      }),
    );
    return;
  }
  if (req.url === "/api/trace") {
    ++traceRequests;
    if (traceFail) {
      res.statusCode = 503;
      res.end("{}");
      return;
    }
    res.end(JSON.stringify(malformedTrace ? { ...trace, frames: [null] } : trace));
    return;
  }
  if(req.url.startsWith("/api/history?kind=checkpoints")){
    res.end(JSON.stringify([{day:state.checkpoints.day,date:state.checkpoints.date},{day:historicalCheckpoints.day,date:historicalCheckpoints.date}]));return;
  }
  if(req.url.startsWith("/api/checkpoints")){
    const url=new URL(req.url,"http://localhost");
    const day=Number(url.searchParams.get("day")||state.checkpoints.day),record=day===state.checkpoints.day?state.checkpoints:historicalCheckpoints;
    if(url.searchParams.get("format")==="csv"){
      res.setHeader("Content-Type","text/csv");res.setHeader("Content-Disposition",`attachment; filename=meter-checkpoints-${record.date}.csv`);
      res.end("date,scheduled_wib,cumulative_kwh,status\n"+record.rows.map(row=>`${record.date},${String(Math.floor(row.minute/60)).padStart(2,"0")}:${String(row.minute%60).padStart(2,"0")},${row.kwh??""},${row.status}`).join("\n"));return;
    }
    res.end(JSON.stringify(malformedCaptureArchive?{...record,rows:record.rows.slice(0,2)}:record));return;
  }
  if (req.url === "/api/history") {
    if (malformedHistory) { res.end("[null]"); return; }
    res.end(
      JSON.stringify([
        { day: 20752, date: "2026-10-26" },
        { day: 20751, date: "2026-10-25" },
      ]),
    );
    return;
  }
  if (req.url.startsWith("/api/export")) {
    res.setHeader("Content-Type", "text/csv");
    res.setHeader(
      "Content-Disposition",
      "attachment; filename=meter-2026-10-26.csv",
    );
    res.end("date,shift,quality\n2026-10-26,morning,complete_estimated\n");
    return;
  }
  if (req.method === "POST") {
    let body = "";
    req.on("data", (chunk) => (body += chunk));
    req.on("end", () => {
      const data = new URLSearchParams(body);
      calls.push({ url: req.url, data });
      assert.equal(data.get("token"), state.token);
      if(req.url==="/api/device/restart"){
        assert.equal(data.get("confirm"),"restart");
        res.statusCode=202;res.end(JSON.stringify({code:"restart_queued",message:"Restarting"}));return;
      }
      if (req.url.startsWith("/api/scan/") && hangScan) return;
      if (req.url.startsWith("/api/scan/") && rejectScan) {
        res.statusCode = 503;
        res.end(
          JSON.stringify({
            code: "queue_busy",
            message: "Command queue is busy. Try again.",
          }),
        );
        return;
      }
      // Adaptive-LoRa routes answer refusals before the queued-command path, like the device does.
      if (req.url === "/api/lora/adaptive/airtime/waive") {
        const ok = data.get("attestation") === "SILENT_ONE_WINDOW";
        if (ok) Object.assign(state.adaptiveLora.link, { airtimeWaived: true, airtimeWaitS: 0 });  // the worker clears the wait
        res.statusCode = ok ? 202 : 400;
        res.end(JSON.stringify({ code: ok ? "alora_waiver_queued" : "attestation_required", message: "" }));
        return;
      }
      if (req.url === "/api/lora/adaptive/credential" || req.url === "/api/lora/stack" || req.url === "/api/lora/adaptive/credential/erase") {
        const refuse = (status, code) => { res.statusCode = status; res.end(JSON.stringify({ code, message: code })); };
        const a = state.adaptiveLora;
        if (req.url === "/api/lora/adaptive/credential") {
          const csv = data.get("csv") || "";
          // Synthetic mock: a gateway device row (role byte 01) is refused like the firmware does.
          if (/device,data,hex2bin,4d4644430300010/i.test(csv)) { refuse(422, "gateway_credential_refused"); return; }
          if (!/^key,type,encoding,value\r?\nalora_v7cfg,namespace,,/.test(csv)) { refuse(400, "credential_format"); return; }
          a.credential = { stored: true, error: "", networkId: 1, gatewayId: 1, nodeId: 3, registered: 4, tag: "1a2b3c4d" };
        } else if (req.url === "/api/lora/stack") {
          const stack = data.get("stack");
          if (stack === "adaptive" && !a.credential.stored) { refuse(409, "adaptive_credential_required"); return; }
          Object.assign(a, { storedStack: stack, telemetryPolicy: data.get("telemetryPolicy"), telemetryMinutes: Number(data.get("telemetryMinutes")), stackGeneration: a.stackGeneration + 1 });
          a.rebootRequired = a.storedStack !== a.activeStack;
        } else {
          if (a.storedStack !== "v1") { refuse(409, "select_wire_v1_first"); return; }
          a.credential = { stored: false, error: "credential_absent" };
        }
      }
      const normalControl = req.url !== "/api/diagnostic" && req.url !== "/api/lora/control";
      const commandId = normalControl ? ++state.control.accepted : null;
      const reject = normalControl && rejectNextControl;
      if (normalControl) {
        ++state.control.pending;
        rejectNextControl = false;
      }
      const apply = () => {
        let commandError=reject?"scan_busy":"";
        if (reject) {
          state.control.rejected = commandId;
          state.control.lastError = "scan_busy";
        } else {
      if (req.url === "/api/meter-source") {
        state.meterSource.mode = data.get("mode");
        state.meterSource.gaugeMax = Number(data.get("gaugeMax"));
        state.meterSource.ready = true;
        for (const key of Object.keys(state.meterSource.flow))
          if (data.has(key)) state.meterSource.flow[key] = Number(data.get(key));
        if (state.meterSource.mode === "flow") state.gas = { sample: null };
        else delete state.gas;
      }
      if(req.url==="/api/meter-lab/stop"){lab.discovery.phase="cancelled";state.discoveryRunning=false;}
      if(req.url==="/api/meter-lab"){
        const action=data.get("action");
        if(action==="start"){
          const run=lab.discovery.run+1;lab.discovery={...lab.discovery,run,phase:"running",tested:0,total:7,elapsedMs:0,plan:data.get("plan").split(",").map(s=>({address:parseInt(s.split(":")[0],16),words:Number(s.split(":")[1])}))};lab.findings=[];state.discoveryRunning=true;
          if(!labHold)setTimeout(()=>{lab.discovery.phase="complete";lab.discovery.tested=7;lab.findings=(process.argv.includes("--acrel-only")?[state.profile==="acrel-acr"?3:4]:process.argv.includes("--habuer-only")?[2]:[0,1]).map((index,slot)=>({...labEvidence(index),run,index:slot}));lab.current=lab.findings[lab.findings.length-1];state.discoveryRunning=false;},200);
        }
        if(action==="save"){const evidence=lab.findings[Number(data.get("index"))];lab.saved.push({id:labNextId++,name:data.get("name"),model:data.get("model"),notes:data.get("notes"),profile:data.get("profile"),verified:data.get("verified")==="1",activatable:data.get("profile")!=="unknown"&&data.get("verified")==="1",evidence});}
        if(action==="remove")lab.saved=lab.saved.filter(row=>row.id!==Number(data.get("id")));
        if(action==="select"){const saved=lab.saved.find(row=>row.id===Number(data.get("id")));lab.activeId=saved.id;state.profileReady=true;state.savedMeterId=saved.id;state.meterName=saved.name;state.profile=saved.profile;state.meter=meterCatalog.find(p=>p.key===saved.profile);state.slave=saved.evidence.slave;state.baud=saved.evidence.baud;state.parity=saved.evidence.parity;state.direction=saved.evidence.direction;}
      }
      if (req.url === "/api/diagnostic") {
        const command = data.get("command");
        if (command === "resume") {
          diagnostic.active = false;
          diagnostic.log += "[RESUMED] Production settings restored.\n";
        } else if (command === "x") {
          diagnostic.busy = false;
          diagnostic.log += "Stopped. Queued commands cancelled.\n";
        } else {
          const passive=["status","help","report","compare","plan show"].includes(command);
          if (!passive && !diagnostic.active) ++diagnostic.generation;
          if (!passive) diagnostic.active = true;
          const [key,arg] = command.split(" ");
          if (["timeout","gap","settle","baud","id"].includes(key)) diagnostic.settings[key==="id"?"slave":key]=Number(arg);
          if (key==="direction") diagnostic.settings.direction=arg;
          if (key==="parity") diagnostic.settings.parity=arg;
          diagnostic.log += `[COMMAND_INPUT] ${command}\n`;
          if(command==="adl400")diagnostic.log+="[ADL400_BEGIN] ID=220 baud=9600 parity=N\n[ADL400_COUNTER] address=0x0000 raw=9798 base=97.98 kWh\n[ADL400_SCALED] address=0x0000 energy=7838.400000 kWh step=0.800000\n[ADL400_END] complete=1\n";
          if (command === "diagnose") {
            diagnostic.evidence={requests:8,rxBytes:0,data:0,exceptions:0,timeouts:8};
            diagnostic.log +=
              "[REPORT_BEGIN]\n[EVIDENCE] requests=8 valid_data=0\n[NO_RX_UNRESOLVED] No accepted reply.\n[REPORT_END]\n";
          } else
            diagnostic.log +=
              "[SETTINGS] ID=1 baud=9600 8N1 RX=40 TX=42. RAM only\n";
        }
      }
      if (req.url === "/api/trace/start") {
        ++trace.generation;
        trace.active = true;
        trace.count = 4;
        const tx = "01 03 00 82 00 02 64 23";
        trace.frames = ["echo", "crc", "timeout", "valid"].map(
          (result, index) => ({
            atMs: 10000 + index * 100,
            baud: 9600,
            parity: "N",
            slave: 1,
            address: 130,
            words: 2,
            attempt: 1,
            scan: true,
            overflow: false,
            result,
            tx,
            rx:
              result === "echo"
                ? tx
                : result === "timeout"
                  ? ""
                  : result === "valid"
                    ? "01 03 04 00 00 C3 17 EA CD"
                    : "01 03 04 00 00 C3 17 00 00",
            rxBytes: result === "echo" ? 8 : result === "timeout" ? 0 : 9,
          }),
        );
      }
      if (req.url === "/api/trace/stop") trace.active = false;
      if(req.url==="/api/display"){
        state.display.idleSeconds=Number(data.get("idleSeconds"));
        if(data.has("startupSound"))state.display.startupSound=data.get("startupSound")==="1";
        state.display.stored=true;
      }
      if(req.url==="/api/lora/config"){
        ++state.lora.revision;
        for(const k of ["frequencyHz","bandwidthKHz","sf","cr","powerDbm","preamble","syncWord","nodeId","gatewayId","networkId","intervalMs","ackMs","retries"])state.lora[k]=Number(data.get(k));
        Object.assign(state.lora,{enabled:data.get("enabled")==="1",stored:true,available:data.get("enabled")==="1",paired:false,phase:data.get("enabled")==="1"?2:0,hasKey:data.get("key")?true:data.get("keepKey")==="1"&&state.lora.hasKey});
      }
      if(req.url==="/api/lora/control"){state.lora.phase=4;state.lora.paired=false;++state.lora.tx;}
      if (req.url === "/api/network") {
        const mode=data.get("mode"),previous=state.network;
        state.network={...previous,configuredAPIP:data.get("apIP")||previous.configuredAPIP,mode,activeMode:mode,stored:true,pending:false,connected:mode!=="ap",phase:mode==="ap"?"ap":"online",rssi:mode==="ap"?0:-53,clientIP:mode==="ap"?"":"192.168.1.84",apActive:mode!=="client",apIP:mode==="client"?"":"192.168.4.1",address:mode==="ap"?"192.168.4.1":"192.168.1.84"};
        if(mode!=="ap"){state.network.ssid=data.get("ssid");state.network.auth=data.get("auth")||(data.get("open")==="1"?"open":"personal");state.network.hasPassword=state.network.auth==="personal";
          state.network.hasEnterpriseCredentials=state.network.auth==="peap";if(state.network.auth!=="peap")state.network.hasCustomIdentity=false;else if(data.get("keepEnterprise")!=="1")state.network.hasCustomIdentity=data.get("autoIdentity")!=="1"&&Boolean(data.get("identity"));state.network.serverName=state.network.auth==="peap"?data.get("serverName"):"";state.network.caFingerprint=state.network.auth!=="peap"?"":data.get("ca")?"ab".repeat(32):data.get("keepCA")==="1"?previous.caFingerprint:"";}
        if(mode!=="ap")state.network.pinServer=state.network.auth==="peap"&&data.get("pinServer")==="1";
      }
      if(req.url==="/api/network/approve-peer"){
        const {peerCandidate,enterpriseProvisioning}=state.network;
        if(!enterpriseProvisioning||!peerCandidate||data.get("fingerprint")!==peerCandidate.fingerprint){
          res.writeHead(409,{"Content-Type":"application/json"});
          res.end(JSON.stringify({code:"enterprise_peer_retry"}));return;
        }
        state.network.peerError="enterprise_peer_press";
      }
      if (req.url === "/api/config"){
        Object.assign(state, {
          profile:data.get("profile")||state.profile,
          slave: Number(data.get("slave")),
          baud: Number(data.get("baud")),
          parity: data.get("parity"),
          direction: data.get("direction"),
        });
        state.meter=meterCatalog.find(p=>p.key===state.profile);state.profileReady=!state.meter.commissioningRequired;if(!state.profileReady){state.energy=null;state.haveEnergy=false;}state.scan.address=(state.meter.probe||state.meter.currentA).address;state.scan.words=(state.meter.probe||state.meter.currentA).words;
      }
      if (req.url === "/api/scan/start")
        state.scan = {
          phase: scanMode,
          tested:
            scanMode === "running"
              ? Math.min(
                  2,
                  (Number(data.get("last")) - Number(data.get("first")) + 1) *
                    (data.get("mode") === "current" ? 1 : 18),
                )
              : (Number(data.get("last")) - Number(data.get("first")) + 1) *
                (data.get("mode") === "current" ? 1 : 18),
          total:
            (Number(data.get("last")) - Number(data.get("first")) + 1) *
            (data.get("mode") === "current" ? 1 : 18),
          mode: data.get("mode") || "matrix",
          address: Number(data.get("address") || 88),
          words: Number(data.get("words") || 2),
          first: Number(data.get("first")),
          last: Number(data.get("last")),
          elapsed: 3,
          slave: 7,
          baud: 19200,
          parity: "E",
          timeouts: 2,
          crcErrors: 1,
          rejected: 0,
          ...(scanMode === "found"
            ? { result: { slave: 7, baud: 19200, parity: "E", direction: state.direction } }
            : {}),
        };
      if (req.url === "/api/scan/cancel") state.scan.phase = "cancelled";
      if (req.url === "/api/scan/apply")
        Object.assign(state, state.scan.result);
      if (req.url === "/api/led")
        Object.assign(state.led, {
          mode: data.get("mode"),
          brightness: Number(data.get("brightness")),
          period: Number(data.get("period")),
          red: Number(data.get("red")),
          green: Number(data.get("green")),
          blue: Number(data.get("blue")),
          stored: true,
          storageOK: true,
        });
      if (req.url === "/api/mute") state.muted = !state.muted;
      if (req.url === "/api/storage/retry") {
        Object.assign(state.storageRecovery,{retryAttempts:1,retryResult:"mount_probe_failed"});
        commandError="storage_retry_failed";
      }
      if (req.url === "/api/crash/erase") {
        assert.equal(data.get("confirm"),"erase");
        delete state.recovery.crash;
      }
      if (req.url === "/api/storage/format") {
        assert.equal(data.get("confirm"),"FORMAT");
        assert.equal(state.storageRecovery.retryResult,"mount_probe_failed");
        Object.assign(state.storageRecovery,{retryAttempts:2,retrySucceeded:true,retryResult:"formatted_reboot_required"});
      }
        }
        if (normalControl) {
          state.control.completed = commandId;
          state.control.results.push({ id: commandId, error: commandError });
          state.control.results = state.control.results.slice(-8);
          --state.control.pending;
        }
      };
      if (normalControl && delayedControls) setTimeout(apply, delayedControls);
      else apply();
      res.statusCode = 202;
      res.end(JSON.stringify({ code: req.url==="/api/network/approve-peer" ? "enterprise_peer_press" : "accepted", message: "Command queued.", ...(normalControl ? { accepted: true, commandId } : {}) }));
    });
    return;
  }
  res.statusCode = 404;
  res.end("{}");
});

async function checkVectors(browser, out) {
  const assets = path.join(root, "docs/assets");
  const files = [];
  const collect = (dir) => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const file = path.join(dir, entry.name);
      if (entry.isDirectory()) collect(file);
      else if (file.endsWith(".svg")) files.push(file);
    }
  };
  collect(assets);
  const page = await browser.newPage();
  for (const file of files) {
    const svg = fs.readFileSync(file, "utf8"),
      box = svg.match(/viewBox="0 0 (\d+) (\d+)"/);
    assert(box, "SVG viewBox missing: " + file);
    await page.setViewportSize({
      width: Number(box[1]),
      height: Number(box[2]),
    });
    await page.setContent('<body style="margin:0">' + svg + "</body>");
    await page.evaluate(() => document.fonts.ready);
    const overflow = await page.evaluate(() => {
      // Position on the page: getBBox() ignores rotation and nested drawings.
      const page = document.querySelector("svg").getBoundingClientRect();
      return [...document.querySelectorAll("svg text")]
        .filter((text) => {
          const b = text.getBoundingClientRect();
          return (
            b.left < page.left - 0.5 ||
            b.top < page.top - 0.5 ||
            b.right > page.right + 0.5 ||
            b.bottom > page.bottom + 0.5
          );
        })
        .map((text) => text.textContent);
    });
    assert.deepEqual(overflow, [], "SVG text overflow: " + path.basename(file));
    if (!file.includes(path.sep + "badges" + path.sep))
      await page.screenshot({
        path: path.join(out, path.basename(file, ".svg") + ".png"),
        fullPage: true,
      });
  }
  await page.close();
  return files.length;
}

(async () => {
  await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
  const origin = `http://127.0.0.1:${server.address().port}`;
  const out = path.join(root, "output/previews"),
    assets = path.join(root, "docs/assets");
  fs.mkdirSync(out, { recursive: true });
  let browser;
  try {
    await testRequest();await testFlow();
    browser = await chromium.launch({
      headless: true,
      ...(process.argv[3] ? { channel: process.argv[3] } : {}),
    });
    if(process.argv.includes("--storage-only")){
      const page=await browser.newPage({viewport:{width:390,height:844}});
      await page.addInitScript(()=>{
        Object.defineProperty(navigator,"clipboard",{value:{writeText:async text=>{
          if(!window.allowStorageClipboard)throw new Error("Clipboard unavailable");
          window.copiedStorageReport=text;
        }}});
      });
      state.adaptiveLora.active=true;
      state.adaptiveLora.activeStack="adaptive";
      for(const [name, url] of Object.entries({headless:"/storage-recovery",dashboard:"/#device"})){
        const id=(headless,dashboard)=>page.locator(name==="headless"?headless:dashboard);
        const retry=id("#retry","#storage-remount"),format=id("#format","#storage-format");
        const restart=id("#restart","#device-restart");
        const count=path=>calls.filter(call=>call.url===path).length;
        const assertHidden=async(mounted,partitionFound,retryResult,retryAttempts,retrySucceeded,retryAvailable)=>{
          Object.assign(state.storageRecovery,{mounted,partitionFound,retryResult,retryAttempts,retrySucceeded});
          const status=page.waitForResponse(response=>response.url()===origin+"/api/status");
          await page.goto(origin+url);
          await status;
          await id("#details","#storage-state").getByText(retryResult==="not_requested"?
            (name==="headless"?"not_requested":mounted?"LittleFS mounted":"LittleFS not mounted"):
            (name==="headless"?retryResult:retryResult==="format_failed"?"Format failed":"Restart"),{exact:false}).first().waitFor();
          assert.equal(await format.isVisible(),false,`${name}: ${retryResult} must not show Format`);
          assert.equal(await retry.count()>0&&await retry.isEnabled(),retryAvailable);
        };
        await assertHidden(false,true,"format_failed",2,false,true);
        await assertHidden(false,true,"probe_ok_reboot_required",1,true,false);
        await assertHidden(true,true,"not_requested",0,false,false);
        await assertHidden(false,false,"not_requested",0,false,false);
        Object.assign(state.storageRecovery,{partitionFound:true,formatting:true,retryResult:"formatting",retryAttempts:1});
        await page.goto(origin+url);
        await id("#details","#storage-state").filter({hasText:name==="headless"?"formatting":"Formatting LittleFS…"}).waitFor();
        for(const button of [retry,format]){
          await button.waitFor();
          assert.equal(await button.isDisabled(),true,`${name}: disable storage actions during format`);
        }
        state.storageRecovery.formatting=false;
        await assertHidden(false,true,"not_requested",0,false,true);
        const beforeInspect=count("/api/storage/inspect");
        await id("#copy-storage-report","#storage-copy-report").click();
        await page.locator("#storage-report").filter({hasText:'"looksLike": "littlefs"'}).waitFor();
        assert.equal(count("/api/storage/inspect"),beforeInspect+1);
        await page.evaluate(()=>window.allowStorageClipboard=true);
        await id("#copy-storage-report","#storage-copy-report").click();
        await page.getByText("Storage report copied.",{exact:true}).waitFor();
        assert.equal(await page.evaluate(()=>JSON.parse(window.copiedStorageReport).looksLike),"littlefs");
        assert.equal(await page.locator("#storage-report").isVisible(),false);
        assert.equal(count("/api/storage/inspect"),beforeInspect+2);
        // Field case: no superblock in blocks 0 and 1. Format is offered without a retry, typed FORMAT still required.
        Object.assign(state.storageRecovery,{mounted:false,partitionFound:true,bootAction:"no_superblock",formatEligible:true,
          retryAttempts:0,retrySucceeded:false,retryResult:"not_requested",formatting:false});
        await page.goto(origin+url);
        await format.waitFor();
        await page.getByText("No LittleFS superblock was found",{exact:false}).first().waitFor();
        const beforeNoSuperblock=count("/api/storage/format");
        page.once("dialog",dialog=>dialog.accept("format"));
        await format.click();
        assert.equal(count("/api/storage/format"),beforeNoSuperblock,`${name}: lower-case confirmation must not format`);
        Object.assign(state.storageRecovery,{bootAction:"mount_failed",formatEligible:false});
        await assertHidden(false,true,"not_requested",0,false,true);
        if(name==="dashboard")
          await page.locator("#adaptive-lora-panel").getByText("LittleFS not mounted").waitFor();
        await retry.click();
        await format.waitFor();
        const before=count("/api/storage/format");
        page.once("dialog",dialog=>dialog.dismiss());
        await format.click();
        page.once("dialog",dialog=>dialog.accept("format"));
        await format.click();
        assert.equal(count("/api/storage/format"),before);
        page.once("dialog",dialog=>dialog.accept("FORMAT"));
        await format.click();
        await page.getByText("Formatted. Restart the device", {exact:false}).waitFor();
        assert.equal(count("/api/storage/format"),before+1);
        assert.equal(await format.isVisible(),false);
        const beforeRestart=count("/api/device/restart");
        page.once("dialog",dialog=>dialog.dismiss());
        await restart.click();
        assert.equal(count("/api/device/restart"),beforeRestart);
        page.once("dialog",dialog=>dialog.accept());
        await restart.click();
        await page.getByText("Restarting.",{exact:false}).waitFor();
        assert.equal(count("/api/device/restart"),beforeRestart+1);
      }
      console.log("PASS: dashboard and flash recovery page show formatting, disable recovery actions, fetch the tokenized report, require a failed probe and typed confirmation, and await completion before restart");
      return;
    }
    if(process.argv.includes("--crash-only")){
      const page=await browser.newPage({viewport:{width:390,height:844}});
      const count=path=>calls.filter(call=>call.url===path).length;
      // No crash stored: the panel stays hidden and only the history link shows.
      await page.goto(origin+"/#device");
      await page.locator("#boot-history").waitFor();
      assert.equal(await page.locator("#boot-history").getAttribute("href"),"/api/crash");
      assert.equal(await page.locator("#crash-report").count(),0);
      state.recovery.crash={size:24576,task:"loopTask",reason:"abort() was called at PC 0x42034e2b",elf:"6445df2bc0123456",elfMatch:"different",
        pc:"0x4037a1b2",cause:29,vaddr:"0x00000000",backtrace:"0x4037a1b2 0x42034e2b 0x4200f00d",backtraceCorrupted:false};
      state.recovery.previousRun={uptime:123,heapFree:12000,heapLargest:4096,heapMin:3800,apClients:1,lastApiId:28};
      await page.reload();
      await page.locator("#crash-report").getByText("loopTask",{exact:false}).waitFor();
      await page.locator("#crash-report").getByText("0x4037a1b2 0x42034e2b 0x4200f00d").waitFor();
      const panel=page.locator("#crash-report"), button=panel.getByRole("button",{name:"Download core dump"});
      await panel.getByText("This dump is from a different firmware build. The latest reset has separate diagnostics.").waitFor();
      await panel.getByText("Before the last restart: uptime 123 s, free heap 12,000 bytes, largest block 4,096 bytes, minimum 3,800 bytes.").waitFor();
      await button.click();
      await panel.getByRole("alert").getByText("Join Midea Engineering-020000123456 and open its access point address (192.168.4.1) to download the core dump.").waitFor();
      const requests=calls.filter(call=>call.url==="/api/crash"||call.url==="/api/crash/download");
      assert.deepEqual(requests.map(call=>call.url),["/api/crash","/api/crash/download"]);
      assert.equal(requests[1].data.get("token"),state.token);
      for(const [status,code,message] of [
        [403,"invalid_token","Session expired. Reload this page."],
        [404,"crash_absent","No crash record is stored."],
        [409,"crash_unreadable","The crash record could not be located in flash."],
        [409,"crash_display","The station has no display. Read the core dump over USB."],
        [409,"approval_busy","The OLED shows another question. Try again in a minute."],
        [503,"low_memory","The station is low on memory. Wait a few seconds and try the download again."],
      ]){
        crashDownloadError=[status,code];
        await button.click();
        await panel.getByRole("alert").getByText(message).waitFor();
      }
      crashDownloadError=null;
      // The station waits for USER, then refuses.
      crashAnswers=[[202,"crash_press"],[403,"crash_refused"]];
      await button.click();
      await panel.getByRole("alert").getByText("Your address is 192.168.4.3. If the OLED shows the same, tap USER").waitFor();
      assert(await button.isDisabled(),"One question at a time");
      await panel.getByRole("alert").getByText("The download was not allowed with USER.").waitFor();
      assert.deepEqual(crashAnswers,[]);
      crashAnswers=[[202,"crash_press"]];
      const downloadEvent=page.waitForEvent("download");
      await button.click();
      const download=await downloadEvent;
      assert.equal(download.suggestedFilename(),"coredump-6445df2bc0123456.bin");
      assert.deepEqual(fs.readFileSync(await download.path()),crashBytes);
      const before=count("/api/crash/erase");
      page.once("dialog",dialog=>dialog.dismiss());
      await page.locator("#crash-erase").click();
      assert.equal(count("/api/crash/erase"),before,"cancelled erase must not send a request");
      page.once("dialog",dialog=>dialog.accept());
      await page.locator("#crash-erase").click();
      await button.waitFor({state:"detached"});
      assert(await panel.getByText(/Before the last restart/).isVisible());
      assert.equal(count("/api/crash/erase"),before+1);
      console.log("PASS: crash panel shows retained heap evidence, checks the session and displays download errors, waits for USER, shows a refusal, saves the binary and erases only after confirmation");
      return;
    }
    if(process.argv.includes("--flow-meter-only")){
      const page=await browser.newPage({viewport:{width:1440,height:1000}});
      await require("./test-flow-meter.cjs")({page,origin,state,calls,out});return;
    }
    if(process.argv.includes("--adaptive-lora-only")){const page=await browser.newPage({viewport:{width:1440,height:1100}});await require("./test-adaptive-lora.cjs")({page,origin,state,calls});return;}
    if(process.argv.includes("--lora-only")){const page=await browser.newPage({viewport:{width:1440,height:1100}});await require("./test-lora.cjs")({page,origin,state,calls,root});return;}
    if(process.argv.includes("--adl400-only")){const page=await browser.newPage({viewport:{width:1440,height:1100}});await require("./test-adl400.cjs")({page,origin,state,calls,root});return;}
    if(process.argv.includes("--acrel-only")){const page=await browser.newPage({viewport:{width:1440,height:1100}});await require("./test-acrel.cjs")({page,origin,state,calls,root});return;}
    if(process.argv.includes("--habuer-only")){
      const page=await browser.newPage({viewport:{width:1440,height:1100}});
      await require("./test-habuer.cjs")({page,origin,state,calls,root});return;
    }
    if(process.argv.includes("--enterprise-only")){
      const page=await browser.newPage({viewport:{width:1440,height:1100}});
      await require("./test-enterprise.cjs")({page,origin,state,calls,root});return;
    }
    if(process.argv.includes("--meter-lab-only")){
      const page=await browser.newPage({viewport:{width:1440,height:1100}});
      await require("./test-meter-lab.cjs")({page,origin,lab,calls,setMalformed:value=>labMalformed=value,setHold:value=>labHold=value,requests:()=>labRequests,root});
      return;
    }
    if(process.argv.includes("--design-only")){
      const context=await browser.newContext({viewport:{width:1440,height:1100}});
      const page=await context.newPage();await page.goto(origin);await page.waitForFunction(()=>document.querySelectorAll("#checkpoint-rows tr").length===5);await page.waitForSelector(".flow-train.tx");await page.waitForTimeout(350);
      await page.locator("#uart-flow").screenshot({path:path.join(assets,"ui-flow-desktop.png"),style:".main-nav{visibility:hidden}"});
      await page.locator(".main-nav").screenshot({path:path.join(assets,"ui-navigation.png")});
      await page.locator("#clock").screenshot({path:path.join(assets,"ui-clock.png")});
      await page.locator(".energy-surface").screenshot({path:path.join(assets,"ui-energy.png")});
      await page.locator("#checkpoints").screenshot({path:path.join(assets,"ui-checkpoints-desktop.png")});
      await page.setViewportSize({width:390,height:844});await page.waitForTimeout(500);
      await page.locator("#uart-flow").screenshot({path:path.join(assets,"ui-flow-mobile.png"),style:".main-nav{visibility:hidden}"});
      await page.locator("#checkpoints").screenshot({path:path.join(assets,"ui-checkpoints-mobile.png")});
      if(process.argv.includes("--record-flow")||process.argv.includes("--record-energy")){
        const energyRecording=process.argv.includes("--record-energy");
        const selector=energyRecording?".energy-surface":".flow-playback";
        const mediaName=energyRecording?"ui-energy-demo":"ui-flow-demo";
        await page.setViewportSize({width:1160,height:760});
        const hide=await page.addStyleTag({content:".main-nav{visibility:hidden}"});
        await page.locator(selector).scrollIntoViewIfNeeded();
        const box=await page.locator(selector).boundingBox();
        flowAuto=false;
        await page.waitForFunction(()=>document.querySelector(".flow-playback")?.dataset.phase==="idle");
        await page.waitForTimeout(600);
        const cdp=await context.newCDPSession(page),frames=[];
        const folder=path.join(out,energyRecording?"energy-recording":"flow-recording");fs.mkdirSync(folder,{recursive:true});
        const receive=({data,sessionId,metadata})=>{
          const name=`frame-${String(frames.length).padStart(5,"0")}.jpg`;
          fs.writeFileSync(path.join(folder,name),Buffer.from(data,"base64"));
          frames.push({name,time:metadata.timestamp});
          cdp.send("Page.screencastFrameAck",{sessionId}).catch(()=>{});
        };
        cdp.on("Page.screencastFrame",receive);
        await cdp.send("Page.startScreencast",{format:"jpeg",quality:92,everyNthFrame:2});
        await page.waitForTimeout(400);
        if(energyRecording){
          for(const value of [128432.735,128432.756]){
            state.energy=value;await page.locator("#refresh").evaluate(button=>button.click());
            await page.waitForFunction(value=>document.getElementById("energy")?.dataset.value===value.toLocaleString("en-GB",{minimumFractionDigits:3,maximumFractionDigits:3}),value);
            await page.waitForTimeout(1400);
          }
        }else{
          appendFlow();
          await page.waitForSelector(".flow-train.tx");
          await page.waitForFunction(()=>document.querySelector(".flow-playback")?.dataset.phase==="idle");
          await page.waitForTimeout(450);
        }
        await cdp.send("Page.stopScreencast");cdp.off("Page.screencastFrame",receive);await cdp.detach();
        assert(frames.length>25,"The demo must contain actual changing browser frames");
        const list=frames.map((frame,index)=>`file '${frame.name}'\nduration ${Math.max(.01,(frames[index+1]?.time??frame.time+.45)-frame.time).toFixed(6)}`).join("\n");
        fs.writeFileSync(path.join(folder,"frames.txt"),list+`\nfile '${frames.at(-1).name}'\n`);
        const crop=[box.width,box.height,box.x,box.y].map(value=>Math.max(0,Math.floor(value/2)*2)).join(":");
        const result=require("node:child_process").spawnSync("ffmpeg",["-v","error","-y","-f","concat","-safe","1","-i",path.join(folder,"frames.txt"),"-vf",`crop=${crop}`,"-r","30","-c:v","libx264","-pix_fmt","yuv420p","-an","-movflags","+faststart",path.join(assets,mediaName+".mp4")],{encoding:"utf8"});
        assert.equal(result.status,0,result.stderr);await hide.evaluate(node=>node.remove());
        fs.copyFileSync(path.join(assets,mediaName+".mp4"),path.join(root,`output/${energyRecording?"energy-counter":"flow-replay"}-v${version}.mp4`));
        console.log(`PASS: ${frames.length} real browser frames recorded as docs/assets/${mediaName}.mp4`);
      }
      if(!process.argv.includes("--record-flow")&&!process.argv.includes("--record-energy")){
        await page.setViewportSize({width:1440,height:1100});await page.goto(`${origin}/#setup`);
        await page.waitForSelector("#meter-profile");await page.locator("#meter-profile").selectOption("acrel-adl400");
        await page.locator("#config button").click();await page.waitForFunction(()=>document.querySelector("#scan-probe")?.value==="0000");
        await page.locator("#config").screenshot({path:path.join(assets,"ui-meter-profile.png"),style:".main-nav{visibility:hidden}"});
      }
      console.log("PASS: shipped UI design previews captured");return;
    }
    if (process.argv.includes("--vectors-only")) {
      console.log(
        "PASS: " + (await checkVectors(browser, out)) + " SVGs rendered",
      );
      return;
    }
    const errors = [],
      external = [];
    const page = await browser.newPage({
      viewport: { width: 1440, height: 1050 },
    });
    page.on("pageerror", (error) => errors.push(error.message));
    await page.route("**/*", (route) => {
      if (!route.request().url().startsWith(origin)) {
        external.push(route.request().url());
        route.abort();
      } else route.continue();
    });
    const refresh = async () => {
      await page.locator("#refresh").click();
    };
    flowAuto = false;
    await page.goto(origin);
    await page.waitForFunction(
      () => document.querySelectorAll("#intervals tr").length === 6,
    );
    await page.locator("#flow-phase").getByText("Waiting for UART events").waitFor();
    assert.deepEqual(await page.locator(".flow-equipment-grid code").allTextContents(),
      ["TX42 / RX40", "GPIO41 · DE + /RE", "58 / A · 59 / B"]);
    flowAuto = true;
    assert.equal(await page.locator("html").getAttribute("lang"), "en");
    await page.waitForFunction(()=>document.querySelectorAll("#checkpoint-rows tr").length===5);
    assert((await page.locator("#checkpoint-rows").innerText()).includes("06:00"));
    assert((await page.locator("#checkpoint-rows").innerText()).includes("128,400.000"));
    assert((await page.locator('[data-minute="420"]').innerText()).includes("Missed"));
    await page.locator("#checkpoint-differences").check();
    assert((await page.locator("#checkpoint-rows").innerText()).includes("8.000"));
    await page.locator('[data-capture-shift="1"]').click();
    assert((await page.locator("#checkpoint-rows").innerText()).includes("19:00"));
    assert((await page.locator("#checkpoint-rows").innerText()).includes("Waiting"));
    await page.locator('[data-capture-shift="0"]').click();
    malformedCheckpoints=true;await refresh();
    await page.waitForFunction(()=>document.getElementById("checkpoints")?.textContent.includes("Connection or checkpoint data is unavailable"));
    assert((await page.locator("#checkpoint-rows").innerText()).includes("128,400.000"),"Malformed checkpoint data retains the last accepted record");
    malformedCheckpoints=false;await refresh();
    await page.locator("#checkpoint-history > summary").click();
    await page.waitForFunction(()=>document.querySelectorAll("#checkpoint-day option").length===2);
    await page.locator("#checkpoint-day").selectOption(String(historicalCheckpoints.day));
    await page.waitForFunction(date=>document.getElementById("checkpoint-date")?.textContent.includes(date),historicalCheckpoints.date);
    await page.locator('[data-capture-shift="1"]').click();
    assert((await page.locator("#checkpoint-rows").innerText()).includes("18:30"));
    const cpDownload=page.waitForEvent("download");await page.locator("#checkpoint-export").click();
    assert((await cpDownload).suggestedFilename().includes("checkpoints"));
    await page.locator("#checkpoint-day").selectOption("");
    await page.waitForFunction(date=>document.getElementById("checkpoint-date")?.textContent.includes(date),state.checkpoints.date);
    malformedCaptureArchive=true;await page.locator("#checkpoint-day").selectOption(String(historicalCheckpoints.day));
    await page.waitForFunction(()=>document.getElementById("checkpoints")?.textContent.includes("could not be loaded"));
    assert.equal(await page.locator("#checkpoint-rows").count(),0,"Do not show today's values under a failed historical date");
    malformedCaptureArchive=false;await page.locator("#checkpoint-day").selectOption("");
    await page.locator('[data-capture-shift="0"]').click();await page.locator("#checkpoint-differences").uncheck();
    await page.locator("#checkpoint-history > summary").click();

    assert.equal(await page.locator("#energy").getAttribute("data-value"), "128,432.728");
    assert.equal(await page.locator("#energy .counter").count(),1,"The primary energy value uses the supplied Counter");
    for(const [value,label] of [[999.999,"999.999"],[1000.001,"1,000.001"],[42.125,"42.125"],[0,"0.000"]]){
      state.energy=value;await refresh();
      await page.waitForFunction(label=>document.getElementById("energy")?.dataset.value===label,label);
      assert.equal(await page.locator("#energy .counter__sr").textContent(),label,"The accessible value must expose the accepted reading, including carry and decreases");
    }
    state.energy=null;await refresh();
    await page.waitForFunction(()=>document.getElementById("energy")?.dataset.value==="—");
    assert.equal(await page.locator("#energy .counter").count(),0,"Missing energy must not animate as zero");
    state.energy=128432.728;await refresh();
    await page.waitForFunction(()=>document.getElementById("energy")?.dataset.value==="128,432.728");

    assert.equal(await page.locator("#value-currentA").textContent(), "4.994 A");
    assert((await page.locator("#register-title").innerText()).includes("register"));
    malformedStatus = true;
    await refresh();
    await page.waitForFunction(() => document.getElementById("health")?.textContent.includes("Connection lost"));
    assert.equal(await page.locator("#energy").getAttribute("data-value"), "128,432.728", "Malformed status retains the accepted snapshot");
    malformedStatus = false;
    await refresh();
    await page.waitForFunction(() => !document.getElementById("health")?.textContent.includes("Connection lost"));
    assert.equal(
      await page.locator("#version").textContent(),
      "Firmware " + version,
    );
    const clockStart=await page.locator("#clock .device-clock").getAttribute("data-time");
    const beforeClockWrites=calls.filter(row=>row.url==="/api/time").length;
    await page.waitForTimeout(2200);
    assert.notEqual(await page.locator("#clock .device-clock").getAttribute("data-time"),clockStart,"The clock must advance between status samples");
    await page.waitForTimeout(13200);
    assert.notEqual(await page.locator("#clock .device-clock").getAttribute("data-time"),"—","Fresh identical status samples must keep the running clock alive");
    const health = page.locator("#health");
    state.rtc = false;
    state.rtcDiagnostic = {state: "rtc_not_responding", outcome: "nack", consecutiveFailures: 1, nextProbeInMs: 4500};
    await refresh();
    await health.getByText(/Recording is paused.*DS3231 did not acknowledge.*GPIO6.*GPIO7.*pull-ups/).waitFor();
    state.rtc = true;
    state.clockSource = "ntp";
    await refresh();
    await health.getByText(/DS3231 did not acknowledge/).waitFor();
    await page.waitForFunction(() => !document.getElementById("health")?.textContent.includes("Recording is paused"));
    await page.waitForFunction(() => /^\d\d:\d\d:\d\d$/.test(document.querySelector("#clock .device-clock")?.dataset.time));
    state.rtcDiagnostic = {state: "i2c_bus_unavailable", outcome: "bus_unavailable", consecutiveFailures: 2, nextProbeInMs: 9500};
    await refresh();
    await health.getByText(/could not initialize the RTC bus.*GPIO6.*GPIO7/).waitFor();
    await page.locator("#language").selectOption("id");
    await health.getByText(/tidak dapat menginisialisasi bus RTC.*GPIO6.*GPIO7/).waitFor();
    await page.locator("#language").selectOption("en");
    delete state.rtcDiagnostic;
    delete state.clockSource;
    await refresh();
    assert.equal(calls.filter(row=>row.url==="/api/time").length,beforeClockWrites,"Clock animation must never synchronize the RTC automatically");
    await page.locator("#legacy-intervals").evaluate(node=>node.open=true);
    await page.locator('[data-shift="1"]').click();
    assert.equal(await page.locator("#intervals tr").count(), 3);
    assert((await page.locator("#intervals").innerText()).includes("16:30"));
    assert((await page.locator(".shift-total").innerText()).includes("—")); // No complete samples, not zero energy.
    await page.locator('[data-shift="0"]').click();
    malformedHistory = true;
    await page.locator("#nav-device").click();
    await page.getByText("Archive list could not be loaded.", { exact: true }).waitFor();
    assert(await page.locator("#mute").isVisible(), "Malformed history must not crash the device page");
    malformedHistory = false;
    await page.locator("#nav-overview").click();
    await page.locator("#nav-device").click();
    await page.waitForFunction(() => document.querySelectorAll("#history option").length === 2);
    await page.locator("#network-mode").selectOption("dual");
    await page.waitForFunction(()=>document.querySelectorAll("#network-ssid option").length>=4);
    await page.locator("#network-ssid").selectOption("Plant WiFi/false");
    await page.locator("#network-password").fill("plant-secret-123");
    await page.locator("#network-save").click();
    await page.waitForFunction(() => document.getElementById("network-status")?.textContent.includes("Client connected"));
    assert(calls.some(c=>c.url==="/api/network" && c.data.get("mode")==="dual" && c.data.get("password")==="plant-secret-123"));
    assert(!JSON.stringify(state.network).includes("plant-secret-123"));
    await page.reload();await page.locator("#nav-device").click();
    await page.waitForFunction(() => document.getElementById("network-mode")?.value==="dual");
    assert.equal(await page.locator("#network-password").inputValue(),"");
    await page.locator("#network-mode").selectOption("client");await page.locator("#network-save").click();
    await page.waitForFunction(() => !document.getElementById("network-save")?.disabled);
    assert(calls.some(c=>c.url==="/api/network" && c.data.get("mode")==="client" && c.data.get("keep")==="1"));
    state.network.connected=false;state.network.phase="fallback";state.network.clientIP="";state.network.apActive=true;state.network.apIP="192.168.4.1";state.network.address="192.168.4.1";
    await refresh();await page.waitForFunction(() => document.getElementById("network-status")?.textContent.includes("recovery AP"));
    await page.locator("#network-ap-ip").fill("8.8.8.8");
    const beforeInvalidNetwork=calls.length;await page.locator("#network-save").click();assert.equal(calls.length,beforeInvalidNetwork);
    await page.locator("#network-ap-ip").fill("192.168.8.1");
    await page.waitForFunction(()=>document.querySelectorAll("#network-ssid option").length>=4);
    await page.locator("#network-ssid").selectOption("Open test network/true");
    await page.locator("#network-mode").selectOption("dual");await page.locator("#network-save").click();
    await page.waitForFunction(() => !document.getElementById("network-save")?.disabled);
    assert(calls.some(c=>c.url==="/api/network" && c.data.get("open")==="1"));
    await page.locator("#network-ap-ip").fill("192.168.9.1");
    malformedNetwork=true;await refresh();await page.waitForFunction(() => document.getElementById("network-save")?.disabled);
    assert(await page.locator("#mute").isVisible());
    assert((await page.locator("#unit-info").innerText()).includes("020000123456"));
    state.unit.meterSettingsDegraded=true;await refresh();await page.waitForSelector("#unit-settings-warning");state.unit.meterSettingsDegraded=false;
    state.unit.meterConfigured=false;await refresh();await page.waitForFunction(()=>document.querySelector("#unit-info")?.innerText.includes("before recording")||document.querySelector("#unit-info")?.innerText.includes("sebelum pencatatan"));
    state.unit.meterConfigured=true;state.unit.meterConfigGeneration=7;await refresh();await page.waitForFunction(()=>document.querySelector("#unit-info")?.innerText.includes("7"));
    malformedNetwork=false;await refresh();await page.waitForFunction(() => !document.getElementById("network-save")?.disabled);
    assert.equal(await page.locator("#network-ap-ip").inputValue(),"192.168.9.1", "A malformed refresh must not erase the operator draft");
    const rescanWiFi=async()=>{
      // A click can trigger its POST before React presents the short-lived
      // disabled state. Test the actual mock-server generation and the matching
      // terminal view instead of sampling that fleeting UI transition.
      const before=wifiScanRequests;
      const posted=page.waitForRequest(request=>request.method()==="POST"&&request.url()===origin+"/api/network/scan");
      await page.locator("#wifi-rescan").click();
      await posted;
      // The mock increments its generation only after parsing the POST body.
      for(let attempt=0;attempt<100&&wifiScanRequests===before;++attempt)
        await new Promise(resolve=>setTimeout(resolve,20));
      assert(wifiScanRequests>before,"Wi-Fi rescan POST body must be accepted");
      const expected=wifiScanGeneration;
      await page.waitForFunction(generation=>{
        const button=document.getElementById("wifi-rescan");
        const message=document.getElementById("wifi-scan-status")?.textContent||"";
        const detail=document.getElementById("wifi-scan-detail")?.textContent||"";
        return button&&!button.disabled&&detail.includes("Scan #"+generation+" ")&&
          (message.includes("networks found")||message.includes("radio scan failed"));
      },expected,{timeout:20000});
    };
    const scanRequestsBeforeRefresh=wifiScanRequests;
    await rescanWiFi();
    assert(wifiScanRequests>scanRequestsBeforeRefresh,"Network scanning must be available without typing an SSID");
    wifiDropAck=true;const beforeLostAck=wifiScanGeneration;
    await rescanWiFi();
    await page.waitForFunction(()=>document.getElementById("wifi-scan-status")?.textContent.includes("networks found"));
    assert.equal(wifiScanGeneration,beforeLostAck+1,"A lost POST acknowledgement must recover the same scan instead of starting another");
    wifiRadioFailure="radio_start";
    await rescanWiFi();
    await page.waitForFunction(()=>document.getElementById("wifi-scan-status")?.textContent.includes("radio scan failed"));
    assert((await page.locator("#wifi-scan-detail").innerText()).includes("radio_start"));
    assert(await page.locator('#network-ssid option[value="Plant WiFi/false"]').count(),"A failed scan retains the previous SSIDs");
    wifiRadioFailure="";wifiReadFailures=1;
    await rescanWiFi();
    await page.waitForFunction(()=>document.getElementById("wifi-scan-status")?.textContent.includes("networks found"));
    wifiReadDelay=3100;
    await rescanWiFi();
    await page.waitForFunction(()=>document.getElementById("wifi-scan-status")?.textContent.includes("networks found"));
    wifiReadDelay=0;
    await page.locator("#network-ssid").blur();
    await page.setViewportSize({width:1440,height:1200});
    await page.locator("#network-panel").screenshot({path:path.join(assets,"ui-network-desktop.png")});
    await page.setViewportSize({width:390,height:1800});
    await page.locator("#network-panel").screenshot({path:path.join(assets,"ui-network-mobile.png")});
    await page.setViewportSize({width:1440,height:1000});
    await page.locator("#network-mode").selectOption("ap");await page.locator("#network-save").click();
    await page.waitForFunction(() => !document.getElementById("network-save")?.disabled);
    assert.equal(await page.locator("#display-idle").inputValue(),"60");
    assert(await page.locator("#display-startup-sound").isChecked());
    await page.locator("#display-startup-sound").uncheck();
    await page.locator("#display-idle").fill("120");await page.locator("#display-save").click();
    await page.waitForFunction(()=>!document.getElementById("display-save")?.disabled);
    assert(calls.some(row=>row.url==="/api/display"&&row.data.get("idleSeconds")==="120"&&row.data.get("startupSound")==="0"));
    assert.equal(state.display.startupSound,false);
    await page.reload();await page.locator("#nav-device").click();
    await page.waitForFunction(()=>document.getElementById("display-idle")?.value==="120");
    await page.locator("#display-enabled").uncheck();await page.locator("#display-save").click();
    await page.waitForFunction(()=>!document.getElementById("display-save")?.disabled);
    assert(calls.some(row=>row.url==="/api/display"&&row.data.get("idleSeconds")==="0"));
    malformedDisplay=true;await refresh();await page.waitForFunction(()=>document.getElementById("display-save")?.disabled);
    assert(await page.locator("#mute").isEnabled());malformedDisplay=false;await refresh();await page.waitForFunction(()=>!document.getElementById("display-save")?.disabled);
    await page.locator("#display-enabled").check();await page.locator("#display-startup-sound").check();
    await page.locator("#display-idle").fill("60");await page.locator("#display-save").click();
    await page.waitForFunction(()=>!document.getElementById("display-save")?.disabled);
    await page.setViewportSize({width:1440,height:1000});await page.locator("#display-panel").screenshot({path:path.join(assets,"ui-display-desktop.png")});
    await page.setViewportSize({width:390,height:1400});await page.locator("#display-panel").screenshot({path:path.join(assets,"ui-display-mobile.png")});await page.setViewportSize({width:1440,height:1000});
    delayedControls = 1200;
    await page.locator("#mute").click();
    await page.waitForTimeout(300);
    assert(await page.locator("#mute").isDisabled(), "202 admission must not unlock controls before UART-owner completion");
    await page.waitForFunction(() => document.getElementById("mute")?.textContent.includes("Enable alarm"));
    await page.waitForFunction(() => !document.getElementById("mute")?.disabled);
    delayedControls = 0;
    rejectNextControl = true;
    await page.locator("#mute").click();
    await page.waitForFunction(() => document.getElementById("message")?.textContent.includes("Cancel the scan"));
    assert((await page.locator("#mute").innerText()).includes("Enable alarm"), "Rejected commands must not appear applied");
    assert.equal(await page.locator("#led-mode").inputValue(), "hue");
    assert.equal(await page.locator("#led-brightness").inputValue(), "128");
    assert(await page.locator("#led-color").isDisabled());
    await page.locator("#led-mode").selectOption("blink");
    await page.locator("#led-color").fill("#1234ab");
    await page.locator("#led-period").fill("1.5");
    await page.locator("#led-brightness").fill("200");
    await refresh();
    await page.waitForTimeout(100);
    assert.equal(
      await page.locator("#led-mode").inputValue(),
      "blink",
      "Polling must preserve the unsaved LED draft",
    );
    await page.locator("#led-save").click();
    await page.waitForFunction(() =>
      document.getElementById("led-applied")?.textContent.includes("Blink"),
    );
    const ledCall = calls.find((call) => call.url === "/api/led");
    assert(ledCall);
    assert.equal(ledCall.data.get("red"), "18");
    assert.equal(ledCall.data.get("green"), "52");
    assert.equal(ledCall.data.get("blue"), "171");
    assert.equal(ledCall.data.get("brightness"), "200");
    assert.equal(ledCall.data.get("period"), "1500");
    await page.reload();
    await page.locator("#nav-device").click();
    await page.waitForFunction(
      () => document.getElementById("led-mode")?.value === "blink",
    );
    for (const mode of ["solid", "breathe", "off", "hue"]) {
      await page.locator("#led-mode").selectOption(mode);
      assert.equal(
        await page.locator("#led-period").isDisabled(),
        ["solid", "off"].includes(mode),
      );
      await page.locator("#led-save").click();
      await page.waitForFunction(
        (expected) =>
          document
            .getElementById("led-applied")
            ?.textContent.includes(expected),
        {
          solid: "Solid color",
          breathe: "Breathing",
          off: "Off",
          hue: "Hue rotation",
        }[mode],
      );
      await page.waitForFunction(
        () => !document.getElementById("led-save").disabled,
      );
    }
    state.led.available = false;
    await refresh();
    assert.match(await page.locator("footer").innerText(), /Heltec V3\.4/);
    await page.waitForFunction(
      () => !document.getElementById("led-save"),
    );
    state.led.available = true;
    state.led.storageOK = false;
    await refresh();
    await page.waitForFunction(() =>
      document
        .querySelector(".led-panel .hint")
        ?.textContent.includes("Storage failed"),
    );
    state.led.storageOK = true;
    await refresh();
    await page.setViewportSize({ width: 390, height: 844 });
    await page.screenshot({
      path: path.join(root, "docs/assets/ui-led-mobile.png"),
      fullPage: true,
    });
    await page.setViewportSize({ width: 1440, height: 1000 });
    await page.screenshot({
      path: path.join(root, "docs/assets/ui-led-desktop.png"),
      fullPage: true,
    });
    const timeResponse=page.waitForResponse(response=>response.url().endsWith("/api/time")&&response.request().method()==="POST");
    await page.locator("#sync").click();
    await timeResponse;
    await page.waitForFunction(() =>
      document.getElementById("message")?.textContent.includes("queued"),
    );
    assert(
      calls.some(
        (call) =>
          call.url === "/api/time" &&
          Number(call.data.get("epoch")) > 1704067200,
      ),
    );
    await page.locator("#history").selectOption("20751");
    const download = page.waitForEvent("download");
    await page.locator("#download").click();
    assert((await download).suggestedFilename().endsWith(".csv"));
    await page.locator("#nav-setup").click();
    assert.equal(
      traceRequests,
      0,
      "Closed raw panel must not poll its endpoint",
    );
    await page.locator("#raw-trace summary").click();
    await page.waitForFunction(
      () =>
        document.getElementById("trace-start") &&
        !document.getElementById("trace-start").disabled,
    );
    await page.locator("#trace-start").click();
    await page.waitForFunction(
      () => document.querySelectorAll("#trace-frames article").length === 4,
    );
    assert(
      (await page.locator("#trace-frames").innerText()).includes(
        "Exact TX echo",
      ),
    );
    assert(
      (await page.locator("#trace-frames").innerText()).includes(
        "CRC mismatch",
      ),
    );
    assert(
      (await page.locator("#trace-frames").innerText()).includes(
        "Valid response",
      ),
    );
    assert(await page.locator("#trace-start").isDisabled());
    await page.locator("#trace-stop").click();
    await page.waitForFunction(
      () => document.getElementById("trace-stop").disabled,
    );
    assert(calls.some((call) => call.url === "/api/trace/start"));
    const rawDownloadPromise = page.waitForEvent("download");
    await page.locator("#trace-download").click();
    const rawDownload = await rawDownloadPromise;
    assert.equal(rawDownload.suggestedFilename(), "meter-raw-1.txt");
    const rawText = fs.readFileSync(await rawDownload.path(), "utf8");
    assert(
      rawText.includes("result=echo") &&
        rawText.includes("GPIO42 / RX GPIO40") &&
        rawText.includes("RX (8 captured bytes)"),
    );
    malformedTrace = true;
    await page.waitForFunction(() => document.getElementById("trace-status")?.textContent.includes("Cannot"));
    assert(await page.locator("#trace-start").isDisabled(), "Malformed raw frames must disable capture controls without a render error");
    malformedTrace = false;
    await page.waitForFunction(() => !document.getElementById("trace-status")?.textContent.includes("Cannot"));
    traceFail = true;
    await page.waitForFunction(() =>
      document
        .getElementById("trace-status")
        ?.textContent.includes("Cannot refresh"),
    );
    assert(await page.locator("#trace-start").isDisabled());
    traceFail = false;
    await page.waitForFunction(
      () =>
        document.getElementById("trace-start") &&
        !document.getElementById("trace-start").disabled,
    );
    for (const width of [320, 390, 768, 1440]) {
      await page.setViewportSize({ width, height: 1000 });
      assert(
        await page.evaluate(
          () => document.documentElement.scrollWidth <= innerWidth,
        ),
        "raw capture overflow at " + width,
      );
    }
    await page.screenshot({
      path: path.join(root, "docs/assets/ui-trace-desktop.png"),
      fullPage: true,
    });
    await page.setViewportSize({ width: 390, height: 844 });
    await page.screenshot({
      path: path.join(root, "docs/assets/ui-trace-mobile.png"),
      fullPage: true,
    });
    await page.setViewportSize({ width: 1440, height: 1000 });
    await page.locator("#raw-trace summary").click();
    // Exercise the profile control against the shipped gzip, including reload.
    await page.locator("#meter-profile").selectOption("acrel-adl400");
    assert.equal(await page.locator("#baud option[value='38400']").count(),0);
    await page.locator("#config button").click();
    await page.waitForFunction(()=>document.querySelector("#scan-probe")?.value==="0000");
    assert.equal(await page.locator("#scan-words").inputValue(),"2");
    await page.reload();await page.waitForFunction(()=>document.querySelector("#meter-profile")?.value==="acrel-adl400");
    assert((await page.locator(".wiring-help").textContent()).includes("21 / A1"));
    assert(calls.some(call=>call.url==="/api/config"&&call.data.get("profile")==="acrel-adl400"));
    await page.locator("#config").screenshot({path:path.join(root,"docs/assets/ui-meter-profile.png"),style:".main-nav{visibility:hidden}"});
    await page.locator("#meter-profile").selectOption("fort");await page.locator("#config button").click();
    await page.waitForFunction(()=>document.querySelector("#scan-probe")?.value==="0058");
    await page.locator("#slave").fill("3");
    await page.locator("#baud").selectOption("4800");
    await page.locator("#parity").selectOption("O");
    await page.locator("#config button").click();
    await page.waitForFunction(
      () => !document.getElementById("scanstart").disabled,
    );
    assert(
      calls.some(
        (call) =>
          call.url === "/api/config" &&
          call.data.get("slave") === "3" &&
          call.data.get("baud") === "4800" &&
          call.data.get("parity") === "O",
      ),
    );
    await page.locator("#direction").selectOption("auto");
    await page.locator("#config button").click();
    await page.waitForFunction(() => !document.querySelector("#config button").disabled);
    await page.reload();await page.waitForFunction(() => document.getElementById("direction")?.value === "auto");
    assert.equal(await page.locator("#direction").inputValue(), "auto");
    await page.locator("#direction").selectOption("manual");await page.locator("#config button").click();
    await page.waitForFunction(() => !document.querySelector("#config button").disabled);
    const scanCalls = () =>
      calls.filter((call) => call.url.startsWith("/api/scan/"));
    await page.locator("#scanfirst").fill("20");
    await page.locator("#scanlast").fill("10");
    await page.locator("#scanstart").click();
    assert(
      (await page.locator("#message").innerText()).includes("Use slave IDs"),
    );
    assert.equal(scanCalls().length, 0);
    await page.locator("#scanfirst").fill("7");
    await page.locator("#scanlast").fill("7");
    await page.locator("#scanstart").click();
    await page.waitForFunction(
      () => !document.getElementById("scancancel").disabled,
    );
    assert.equal(scanCalls()[0].data.get("first"), "7");
    assert.equal(scanCalls()[0].data.get("last"), "7");
    assert.equal(scanCalls()[0].data.get("mode"), "current");
    assert(await page.locator("#slave").isDisabled());
    assert(await page.locator("#scanstart").isDisabled());
    assert(await page.locator("#scanapply").isDisabled());
    assert.equal(
      await page.locator("#scanprogress").getAttribute("value"),
      "1",
    );
    await page.locator("#language").selectOption("id");
    assert(
      (await page.locator("#raw-trace summary").innerText()).includes("mentah"),
    );
    assert(
      (await page.locator("#scanstatus").innerText()).includes(
        "Pencatatan dijeda",
      ),
    );
    await page.reload();
    await page.waitForFunction(
      () =>
        document.getElementById("scancancel") &&
        !document.getElementById("scancancel").disabled,
    );
    assert.equal(await page.locator("html").getAttribute("lang"), "id");
    assert.equal(await page.locator("#scanfirst").inputValue(), "7");
    assert.equal(await page.locator("#scanlast").inputValue(), "7");
    await page.locator("#language").selectOption("en");
    await page.locator("#scancancel").click();
    await page.waitForFunction(() =>
      document.getElementById("scanstatus")?.textContent.includes("cancelled"),
    );
    assert.equal(await page.locator("#slave").inputValue(), "3");
    await page.locator("#scan-mode").selectOption("matrix");
    scanMode = "found";
    await page.locator("#scanstart").click();
    await page.waitForFunction(
      () => !document.getElementById("scanapply").disabled,
    );
    assert.equal(await page.locator("#slave").inputValue(), "3");
    assert((await page.locator("#scanstatus").innerText()).includes("ID 7"));
    await page.locator("#scanapply").click();
    await page.waitForFunction(
      () => document.getElementById("slave")?.value === "7",
    );
    assert.equal(await page.locator("#baud").inputValue(), "19200");
    assert.equal(await page.locator("#parity").inputValue(), "E");
    assert.equal(await page.locator("#direction").inputValue(), "manual");
    assert(await page.locator("#scanapply").isDisabled());
    scanMode = "exhausted";
    await page.locator("#scanstart").click();
    await page.waitForFunction(() =>
      document
        .getElementById("scanstatus")
        ?.textContent.includes("No validated reply"),
    );
    rejectScan = true;
    await page.locator("#scanstart").click();
    await page.waitForFunction(() =>
      document.getElementById("message")?.textContent.includes("queue is busy"),
    );
    rejectScan = false;
    await page.locator("#language").selectOption("id");
    assert((await page.locator("#message").innerText()).includes("Antrean"));
    await page.locator("#language").selectOption("en");
    hangScan = true;
    await page.locator("#scanstart").click();
    await page.waitForFunction(
      () =>
        document
          .getElementById("message")
          ?.textContent.includes("Execution is not confirmed yet"),
      null,
      { timeout: 12000 },
    );
    hangScan = false;
    assert(!(await page.locator("#scanstart").isDisabled()));
    state.scan = {
      ...state.scan,
      phase: "running",
      first: 1,
      last: 247,
      tested: 54,
      total: 4446,
      elapsed: 46,
      slave: 55,
      baud: 9600,
      parity: "N",
    };
    await refresh();
    await page.waitForFunction(
      () =>
        document.getElementById("scanprogress")?.getAttribute("value") === "54",
    );
    if (await page.locator("#dismiss").count())
      await page.locator("#dismiss").click();
    await page.waitForTimeout(400);
    await page.screenshot({
      path: path.join(assets, "ui-scan-desktop.png"),
      fullPage: true,
    });
    await page.setViewportSize({ width: 390, height: 844 });
    await page.screenshot({
      path: path.join(assets, "ui-scan-mobile.png"),
      fullPage: true,
    });
    for (const width of [320, 390, 768]) {
      await page.setViewportSize({ width, height: 844 });
      assert(
        await page.evaluate(
          () => document.documentElement.scrollWidth <= innerWidth,
        ),
        "setup overflow at " + width,
      );
    }
    state.scan.phase = "cancelled";
    await refresh();
    await page.waitForFunction(() =>
      document.getElementById("scanstatus")?.textContent.includes("cancelled"),
    );
    await page.locator("#nav-overview").click();
    await page.waitForTimeout(400);
    await page.setViewportSize({ width: 1440, height: 1050 });
    await page.screenshot({
      path: path.join(assets, "ui-desktop.png"),
      fullPage: true,
    });
    await page.setViewportSize({ width: 390, height: 844 });
    await page.screenshot({
      path: path.join(assets, "ui-mobile.png"),
      fullPage: true,
    });
    await page.locator("#language").selectOption("id");
    assert.equal(await page.locator("#energy").getAttribute("data-value"), "128.432,728");
    await page.locator("#legacy-intervals").evaluate(node=>node.open=true);
    assert((await page.locator("#intervals").innerText()).includes("Lengkap"));
    await page.screenshot({
      path: path.join(assets, "ui-mobile-id.png"),
      fullPage: true,
    });
    await page.setViewportSize({ width: 1440, height: 1050 });
    await page.screenshot({
      path: path.join(assets, "ui-desktop-id.png"),
      fullPage: true,
    });
    for (const width of [320, 390, 768, 1440, 2560]) {
      await page.setViewportSize({ width, height: 1000 });
      assert(
        await page.evaluate(
          () => document.documentElement.scrollWidth <= innerWidth,
        ),
        "overview overflow at " + width,
      );
    }
    await page.locator("#language").selectOption("en");
    await page.evaluate(() => {
      window.flowAdded = 0;window.flowRX = 0;
      const svg = document.querySelector(".flow-playback");
      window.flowObserver = new MutationObserver((records) => {
        for (const record of records)
          for (const node of record.addedNodes)
            if (node.nodeType === 1 && node.hasAttribute("data-event"))
              {++window.flowAdded;if(node.classList.contains("rx"))++window.flowRX;}
      });
      window.flowObserver.observe(svg, { childList: true,subtree:true });
    });
    flowAuto = true;
    lastFlowFrame = 0;
    await page.waitForFunction(() => window.flowAdded > 0);
    flowAuto = false;
    await page.waitForFunction(()=>document.querySelector(".flow-playback")?.dataset.phase==="idle");
    const observed = await page.evaluate(() => window.flowAdded);
    await page.waitForTimeout(600);
    assert.equal(
      await page.evaluate(() => window.flowAdded),
      observed,
      "No idle/decorative packet animation without a new device event",
    );
    await page.evaluate(() => {
      window.flowFadeSamples={tx:[],rx:[]};window.flowTravelSamples=[];window.flowWavePeak={tx:0,rx:0};
      let frame=0;
      const sample=()=>{
        const phase=document.querySelector(".flow-playback")?.dataset.phase;
        if(phase==="tx"){
          const train=document.querySelector(".flow-train.tx"),track=document.querySelector(".flow-rail.tx .flow-track");
          if(train&&track){
            const a=train.getBoundingClientRect(),b=track.getBoundingClientRect();
            window.flowTravelSamples.push({at:performance.now(),position:(a.x-b.x)/(b.width-a.width)});
          }
        }
        for(const direction of ["tx","rx"]){
          if(phase===direction){
            const train=document.querySelector(`.flow-train.${direction}`),track=document.querySelector(`.flow-rail.${direction} .flow-track`);
            if(train&&track){
              const a=train.getBoundingClientRect(),b=track.getBoundingClientRect();
              const position=(a.x-b.x)/(b.width-a.width);
              // Motion paints its spring on a separate frame. Measure the
              // observed crest across the centre window, not only its first frame.
              if(position>.4&&position<.6)window.flowWavePeak[direction]=Math.max(window.flowWavePeak[direction],...[...track.querySelectorAll(".wake-slider__bar")].map(node=>node.getBoundingClientRect().height));
            }
          }
          if(phase!==`${direction}-settle`)continue;
          const train=document.querySelector(`.flow-train.${direction}`);
          const wake=document.querySelector(`.flow-rail.${direction} .flow-wake`);
          if(train&&wake)window.flowFadeSamples[direction].push({
            opacity:Number(getComputedStyle(train).opacity),
            wake:Number(getComputedStyle(wake).opacity),
            x:train.getBoundingClientRect().x
          });
        }
        frame=requestAnimationFrame(sample);
      };
      frame=requestAnimationFrame(sample);
      window.stopFlowFadeProbe=()=>cancelAnimationFrame(frame);
    });
    appendFlow();
    await page.waitForSelector(".flow-train.tx");
    const pointCount=await page.locator(".flow-rail.tx .wake-slider__bar").count();
    assert(pointCount>=64&&pointCount<=256,"The actual WakeSlider uses more, smaller points");
    const dotBounds=await page.locator(".flow-rail.tx .wake-slider__bar").evaluateAll(nodes=>nodes.map(node=>{const box=node.getBoundingClientRect();return{width:box.width,height:box.height};}));
    assert(dotBounds.every(point=>Math.abs(point.width-2)<.1&&point.height<=36.1),"Points retain their narrow width while the moving wake can grow vertically");
    assert.equal(await page.locator(".flow-train.rx").count(),0,"TX and RX replay must alternate");
    await page.waitForSelector(".flow-train.rx");
    await page.waitForFunction(()=>document.querySelector(".flow-playback")?.dataset.phase==="idle");
    const {fadeSamples,travelSamples,wavePeak}=await page.evaluate(()=>{window.stopFlowFadeProbe();return{fadeSamples:window.flowFadeSamples,travelSamples:window.flowTravelSamples,wavePeak:window.flowWavePeak};});
    assert(travelSamples.length>=8&&travelSamples[0].position<.1&&travelSamples.at(-1).position>.9,"The request must visibly travel across the track");
    assert(travelSamples.at(-1).at-travelSamples[0].at>=900,"Rendered travel must remain readable rather than flashing at the endpoint");
    assert(travelSamples.some(row=>row.position>.3&&row.position<.7),"The replay must paint intermediate positions");
    for(const direction of ["tx","rx"]){
      assert(wavePeak[direction]>=24&&wavePeak[direction]<=36.1,`${direction}: the moving sound wave must visibly rise within its 36 px envelope`);
      const samples=fadeSamples[direction];
      assert(samples.length>=4,`${direction}: arrival must remain mounted over multiple rendering frames`);
      assert(samples[0].opacity>.9&&samples.at(-1).opacity<.1,`${direction}: fade must span from opaque to nearly transparent`);
      assert(samples.some(row=>row.opacity>.2&&row.opacity<.8),`${direction}: opacity must pass through intermediate values`);
      for(let i=1;i<samples.length;++i)assert(samples[i].opacity<=samples[i-1].opacity,`${direction}: fade cannot brighten again`);
      assert(Math.max(...samples.map(row=>row.x))-Math.min(...samples.map(row=>row.x))<1,"Fade must stay at the arrived endpoint rather than resetting to the start");
      assert(samples.every(row=>Math.abs(row.wake-row.opacity)<.001),"The wake must decay with the packet rather than flatten immediately");
    }
    assert(await page.locator(".flow-equipment-grid svg").count()===3);
    assert.equal(await page.locator(".flow-tap,.flow-lane").count(),0,"No intersecting SVG transport lines remain");
    assert(await page.locator("#clock .counter").count()===3,"Clock units use the supplied Counter component");
    assert.equal(await page.locator(".main-nav button").count(),3);
    assert(await page.locator(".main-nav .star-border__light").count()===3,"Navigation uses supplied StarBorder components");
    assert(await page.locator('.nav-tab[aria-current="page"]').evaluate(node=>getComputedStyle(node,"::after").content==="none"),"The old blue underline must be absent");
    assert(await page.locator(".flow-symbol path").count()>=4,"Device symbols must be drawn as vectors");
    assert((await page.locator("#flow-direction").innerText()).includes("/RE = 0"));
    const rxBeforeTimeout=await page.evaluate(()=>window.flowRX);
    appendFlow("timeout");
    await page.waitForFunction(()=>document.getElementById("flow-result")?.textContent.includes("Timeout"));
    assert((await page.locator(".flow-frames").innerText()).includes("No bytes received"));
    await page.waitForSelector(".flow-train.tx");
    await page.waitForFunction(()=>document.querySelector(".flow-playback")?.dataset.phase==="idle");
    assert.equal(await page.evaluate(()=>window.flowRX),rxBeforeTimeout,"Timeout cannot fabricate an RX frame");
    appendFlow("crc");
    await page.waitForFunction(()=>document.getElementById("flow-result")?.textContent.includes("CRC mismatch"));
    malformedFlow = true;
    await page.waitForFunction(() => document.getElementById("flow-phase")?.textContent.includes("unavailable"));
    assert(await page.locator("#nav-setup").isVisible(), "Malformed flow rows must not crash the dashboard");
    malformedFlow = false;
    await page.waitForFunction(() => !document.getElementById("flow-phase")?.textContent.includes("unavailable"));
    const beforeReboot=await page.evaluate(()=>window.flowAdded);
    flowBoot++;
    flowSequence = 0;
    flowEvents = [];
    appendFlow();
    await page.waitForTimeout(900);
    assert.equal(
      await page.evaluate(() => window.flowAdded),
      beforeReboot,
      "Reboot history must not animate as newly observed packets",
    );
    flowAuto = true;
    await page.locator("#nav-setup").click();
    const beforeDiagnostic = diagnosticRequests;
    await page.waitForTimeout(1100);
    assert.equal(
      diagnosticRequests,
      beforeDiagnostic,
      "Closed diagnostic panel must not fetch logs",
    );
    diagnosticHold = true;
    await page.locator("#diagnostic-console > summary").click();
    await page.waitForSelector("#diagnostic-command");
    assert(await page.locator("#diagnostic-send").isDisabled(), "Do not run diagnostics before loading current UART-owner state");
    diagnosticHold = false;
    await page.waitForFunction(() => !document.getElementById("diagnostic-send").disabled, null, { timeout: 12000 });
    await page.locator("#diagnostic-command").evaluate((node) => {
      const clipboardData = new DataTransfer();
      clipboardData.setData("text", "x\nstatus");
      node.dispatchEvent(
        new ClipboardEvent("paste", {
          clipboardData,
          bubbles: true,
          cancelable: true,
        }),
      );
    });
    assert.equal(
      await page.locator("#diagnostic-command").inputValue(),
      "diagnose",
    );
    await page.locator("#diagnostic-command").fill("status");await page.locator("#diagnostic-send").click();
    await page.waitForFunction(() => document.getElementById("diagnostic-output")?.textContent.includes("[COMMAND_INPUT] status"));
    assert.equal(diagnostic.active,false,"Read-only session inspection must not pause recording");
    await page.locator("#diagnostic-tools > summary").click();
    await page.locator("#diagnostic-setting").selectOption("gap");await page.locator("#diagnostic-setting-value").fill("350");await page.locator("#diagnostic-setting-apply").click();
    await page.waitForFunction(() => document.getElementById("diagnostic-settings")?.textContent.includes("gap 350 ms"));
    await page.locator("#diagnostic-address").fill("008A");await page.locator("#diagnostic-read").click();
    await page.waitForFunction(() => document.getElementById("diagnostic-output")?.textContent.includes("reg 008A 2"));
    assert(calls.some(c=>c.url==="/api/diagnostic" && c.data.get("command")==="reg 008A 2"));
    await page.locator("#diagnostic-command").fill("primary");await page.locator("#diagnostic-send").click();
    await page.waitForFunction(() => document.getElementById("diagnostic-output")?.textContent.includes("[COMMAND_INPUT] primary"));
    malformedDiagnostic=true;await page.waitForFunction(() => document.getElementById("diagnostic-send")?.disabled);
    assert(await page.locator("#diagnostic-stop").isEnabled());malformedDiagnostic=false;
    await page.waitForFunction(() => !document.getElementById("diagnostic-send")?.disabled);
    await page.locator("#diagnostic-tools > summary").click();
    await page.locator("#diagnostic-command").fill("diagnose");
    await page.locator("#diagnostic-send").click();
    await page.waitForFunction(() =>
      document
        .getElementById("diagnostic-output")
        ?.textContent.includes("REPORT_END"),
    );
    await refresh();
    assert(await page.locator("#scanstart").isDisabled());
    assert(await page.locator("#slave").isDisabled());
    assert((await page.locator("#health").innerText()).includes("Maintenance"));
    await page.locator("#nav-device").click();
    assert(await page.locator("#sync").isDisabled(), "RTC sync must stay blocked during maintenance");
    assert(await page.locator("#network-save").isDisabled(), "Network changes must stay blocked during maintenance");
    delayedControls = 2000;
    await page.locator("#mute").click();
    await page.waitForTimeout(100);
    assert(await page.locator("#mute").isDisabled());
    await page.locator("#nav-setup").click();
    await page.locator("#diagnostic-console > summary").click();
    await page.waitForFunction(() => !document.getElementById("diagnostic-stop")?.disabled);
    const beforePriority = calls.length;
    await page.locator("#diagnostic-stop").click();
    await page.waitForFunction(() => !document.getElementById("diagnostic-stop")?.disabled);
    assert(calls.slice(beforePriority).some((c) => c.url === "/api/diagnostic" && c.data.get("command") === "x"), "Priority stop must be sent while ordinary control is awaiting completion");
    await page.waitForTimeout(2200);
    delayedControls = 0;
    await page.locator("#nav-device").click();

    await page.locator("#nav-setup").click();
    await page.locator("#diagnostic-console > summary").click();
    await page.waitForFunction(() => !document.getElementById("diagnostic-resume")?.disabled);
    const commandCall = calls.find(
      (c) =>
        c.url === "/api/diagnostic" && c.data.get("command") === "diagnose",
    );
    assert(commandCall);
    const downloadPromise = page.waitForEvent("download");
    await page.locator("#diagnostic-download").click();
    const logDownload = await downloadPromise;
    assert(logDownload.suggestedFilename().startsWith("meter-diagnostic-"));
    await page.locator("#language").selectOption("id");
    assert(
      (await page.locator("#diagnostic-resume").innerText()).includes(
        "Lanjutkan",
      ),
    );
    await page.setViewportSize({ width: 390, height: 2400 });
    await page
      .locator("#diagnostic-console")
      .screenshot({ path: path.join(assets, "ui-diagnostic-mobile.png") });
    await page.locator("#diagnostic-resume").click();
    await page.waitForFunction(() =>
      document
        .getElementById("diagnostic-status")
        ?.textContent.includes("produksi"),
    );
    await refresh();
    assert(!(await page.locator("#scanstart").isDisabled()));
    await page.locator("#diagnostic-console > summary").click();
    await page.waitForTimeout(100);
    const closedDiagnostic = diagnosticRequests;
    await page.waitForTimeout(1100);
    assert.equal(diagnosticRequests, closedDiagnostic);
    await page.locator("#nav-device").click();
    const beforeSystem = systemRequests;
    await page.waitForTimeout(1600);
    assert.equal(
      systemRequests,
      beforeSystem,
      "Closed process monitor must not poll",
    );
    await page.locator("#process-monitor summary").click();
    await page.waitForSelector("#process-monitor tbody tr");
    assert.equal(await page.locator("#process-monitor tbody tr").count(), 4);
    malformedSystem = true;
    await page.locator("#process-monitor [role=status].warning").waitFor();
    assert.equal(await page.locator("#process-monitor tbody tr").count(), 4, "Malformed process metrics must retain the previous table");
    malformedSystem = false;
    await page.locator("#process-monitor [role=status].warning").waitFor({ state: "hidden" });

    assert(
      (await page.locator("#process-monitor").innerText()).includes("17.4%"),
    );
    await page.setViewportSize({ width: 1440, height: 1050 });
    await page
      .locator("#process-monitor")
      .screenshot({ path: path.join(assets, "ui-process-desktop.png") });
    await page
      .locator("#uart-flow")
      .screenshot({ path: path.join(assets, "ui-flow-desktop.png"),style:".main-nav{visibility:hidden}" });
    for (const width of [320, 390, 768, 1440, 2560]) {
      await page.setViewportSize({ width, height: 1000 });
      assert(
        await page.evaluate(
          () => document.documentElement.scrollWidth <= innerWidth,
        ),
        "instrumentation overflow at " + width,
      );
    }
    await page.locator("#nav-overview").click();
    await page.locator("#language").selectOption("id");
    online = false;
    await refresh();
    await page.waitForFunction(() =>
      document.getElementById("connection")?.textContent.includes("offline"),
    );
    assert.equal(await page.locator("#power").textContent(), "—");
    fail = true;
    await refresh();
    await page.waitForFunction(() =>
      document.getElementById("connection")?.textContent.includes("terputus"),
    );
    assert(
      (await page.locator("#health").innerText()).includes(
        "bukan pembacaan langsung",
      ),
    );
    await page.locator("#nav-setup").click();
    assert(await page.locator("#scanstart").isDisabled());
    assert(await page.locator("#scanapply").isDisabled());
    await page.locator("#raw-trace summary").click();
    assert(await page.locator("#trace-start").isDisabled());
    await page.locator("#nav-device").click();
    assert(await page.locator("#led-save").isDisabled());
    assert((await page.locator("#led-title").innerText()).includes("bawaan"));
    assert.equal(await page.getByText("Buka stasiun lewat alamat IP.").count(), 0);
    // The station answers 403 when the page was opened by a name.
    fail = 403;
    const named = await browser.newPage({ viewport: { width: 390, height: 844 } });
    await named.goto(origin);
    await named.locator("#message").getByText("Open the station by its IP address.").waitFor();
    await named.locator("#language").selectOption("id");
    await named.locator("#message").getByText("Buka stasiun lewat alamat IP.").waitFor();
    await named.close();
    fail = false;
    online = true;
    const reduced = await browser.newPage({
      viewport: { width: 390, height: 844 },
      reducedMotion: "reduce",
    });
    reduced.on("pageerror", (error) => errors.push(error.message));
    await reduced.addInitScript(() => {
      Object.defineProperty(window, "localStorage", {
        get() {
          throw new Error("Storage blocked");
        },
      });
    });
    await reduced.goto(origin);
    await reduced.waitForSelector("#energy");
    assert.equal(await reduced.locator("html").getAttribute("lang"), "en");
    assert.equal(
      await reduced
        .locator(".energy-surface")
        .evaluate((node) => getComputedStyle(node).visibility),
      "visible",
    );
    await reduced.close();
    assert.deepEqual(external, []);
    assert.deepEqual(errors, []);
    assert(
      assetRequests.has("/assets/app.js") &&
        assetRequests.has("/assets/app.css"),
    );
    await page.close();
    const vectors = await checkVectors(browser, out);
    console.log(
      `PASS: real gzip assets + upstream React Bits hashes; EN/ID persistence and errors; event-driven UART motion/no idle animation; diagnostic commands/export/pause/resume; process metrics/closed polling; raw TX/RX capture/echo/export/closed polling/errors; LED modes/POST/draft/reload/storage/disabled; scan/config/time/CSV; screensaver save/reload/disable/schema handling; automatic SSID scan/picker, custom AP IPv4 and smooth clock without RTC writes; AP/client/dual settings, credentials privacy, fallback and malformed network state; structured diagnostics and session settings; stale/offline; 320–2560px; reduced motion; no external requests/JS errors; ${vectors} SVGs`,
    );
  } catch (error) {
    const failed = browser?.contexts()[0]?.pages()[0];
    if (failed) {
      await failed.screenshot({
        path: path.join(out, "ui-failure.png"),
        fullPage: true,
      });
      fs.writeFileSync(
        path.join(out, "ui-failure.txt"),
        await failed.locator("body").innerText(),
      );
    }
    throw error;
  } finally {
    if (browser) await browser.close();
    await new Promise((resolve) => server.close(resolve));
  }
})().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
