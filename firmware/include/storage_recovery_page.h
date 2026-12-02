// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Flash-resident recovery page; no OLED, LittleFS or generated web bundle.
#include <Arduino.h>
static const char STORAGE_RECOVERY_HTML[] PROGMEM = R"RECOVERY(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="robots" content="noindex,nofollow"><title>LittleFS recovery | Midea Engineering</title>
<style>
:root{color-scheme:light;font:16px system-ui,sans-serif;background:#f3f7fa;color:#182c41}
*{box-sizing:border-box}main{max-width:740px;margin:24px auto;padding:0 18px}
h1{font-size:1.7rem;margin:0 0 8px}h2{font-size:1.1rem;margin:0 0 12px}
p,li{line-height:1.55}.muted{color:#526478}section{border:1px solid #cad9e4;border-radius:14px;padding:18px;margin:18px 0;background:#fff}
dl{display:grid;grid-template-columns:minmax(145px,1fr) 1fr;gap:8px}
dt{color:#526478}dd{margin:0;overflow-wrap:anywhere;font-family:ui-monospace,monospace}
button,a.link{font:inherit;padding:11px 15px;border-radius:9px;border:1px solid #0b567c;background:#0b567c;color:#fff;cursor:pointer}
button:disabled{opacity:.45;cursor:not-allowed}a{color:#0b567c}
.warning{border-left:4px solid #a6661a;padding:9px 12px;background:#fff2dc}
#message{min-height:3em;white-space:pre-wrap;overflow-wrap:anywhere}
</style></head><body><main>
<p class="muted">MIDEA ENGINEERING / ESP32-S3</p>
<h1>LittleFS recovery</h1>
<p>The IoT uploader needs a mounted LittleFS volume. Use this page to retry the mount and restart the station.</p>
<section><h2>Storage diagnostics</h2><dl id="details"><dt>Status</dt><dd>Reading device…</dd></dl>
<p id="message" role="status" aria-live="polite"></p>
<button id="retry" disabled>Retry mount</button>
<button id="refresh">Refresh</button> <button id="restart" disabled>Restart device</button>
<button id="copy-storage-report" disabled>Copy storage report</button>
<pre id="storage-report" tabindex="0" style="white-space:pre-wrap;overflow-wrap:anywhere" hidden></pre></section>
<section><h2>Safe retry</h2>
<p>The acquisition task tries to mount LittleFS without formatting or replacing archives. If it succeeds, <strong>reboot normally</strong> to reconcile NVS and the archives and enable history uploads.</p>
<p class="warning">A failed mount can mean unformatted storage, corruption or a partition mismatch. It is not proof that archives can be discarded.</p></section>
<section><h2>Format LittleFS</h2>
<p>After a failed retry, you can format the volume if you accept losing its power and gas archives and upload cursors. NVS retains settings, credentials and the power checkpoints saved there. Type <strong>FORMAT</strong>, then restart the device.</p>
<button id="format" hidden disabled>Format LittleFS…</button>
<p>For physical recovery, reset with USER released. Press USER (<strong>GPIO0</strong>) during the startup animation and hold through the five-second confirmation. USB Serial Monitor at <strong>115200 baud</strong> reports progress.</p>
<p class="warning">A failed mount can mean corruption or a partition mismatch. Back up what you can before formatting.</p>
<p><a class="link" href="/dashboard">Normal dashboard</a> · <a href="/api/status">Raw API status</a></p>
</section></main><script>
let current=null,busy=false;
const details=document.getElementById('details'),message=document.getElementById('message'),retry=document.getElementById('retry'),format=document.getElementById('format'),restart=document.getElementById('restart');
const copyReport=document.getElementById('copy-storage-report'),report=document.getElementById('storage-report');
let language='en';
try{language=localStorage.getItem('fort.language')==='id'?'id':'en'}catch{}
const storageText=language==='id'
 ? {copy:'Salin laporan penyimpanan',copied:'Laporan penyimpanan telah disalin.',failed:'Laporan penyimpanan tidak bisa dibaca.',formatting:'Sedang memformat LittleFS…',noSuperblock:'Superblock LittleFS tidak ditemukan di blok 0 dan 1, jadi tidak ada data yang bisa dipulihkan LittleFS. Format untuk menginisialisasi penyimpanan.'}
 : {copy:'Copy storage report',copied:'Storage report copied.',failed:'Could not read the storage report.',formatting:'Formatting LittleFS…',noSuperblock:'No LittleFS superblock was found in blocks 0 and 1, so LittleFS has nothing to recover. Format to initialise the storage.'};
copyReport.textContent=storageText.copy;
copyReport.lang=report.lang=language;
function fill(rows){details.replaceChildren();for(const [k,v] of rows){const a=document.createElement('dt'),b=document.createElement('dd');a.textContent=k;b.textContent=v===undefined||v===null?'unavailable':String(v);details.append(a,b)}}
function controls(){
 const fs=current?.storageRecovery;
 const formatting=fs?.formatting||fs?.retryResult==='formatting';
 const canRetry=fs?.mounted===false&&fs.partitionFound&&!fs.retrySucceeded;
 retry.disabled=busy||formatting||!canRetry;
 format.hidden=!(canRetry&&(formatting||fs.formatEligible||fs.retryResult==='mount_probe_failed'));
 format.disabled=busy||formatting||format.hidden;
 restart.disabled=busy||formatting||!current?.token;
 copyReport.disabled=busy||formatting||!current?.token||fs?.mounted!==false||!fs.partitionFound;
}
async function status(){
 const r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)throw Error('HTTP '+r.status);
 return r.json();
}
async function refresh(){
 try{
  current=await status();
  const fs=current.storageRecovery||{},iot=current.iot||{},wifi=current.network||{};
  fill([['Filesystem mounted',fs.mounted],['Partition found',fs.partitionFound],['Partition bytes',fs.partitionBytes],
    ['Boot action',fs.bootAction],['Retry attempts',fs.retryAttempts],['Retry result',fs.retryResult],
    ['OLED present',fs.oledAvailable],['Wi-Fi mode',wifi.activeMode],['Wi-Fi connected',wifi.connected],
    ['IoT provisioned',iot.configured],['IoT worker enabled',iot.enabled],['IoT error',iot.error]]);
  if(fs.formatting||fs.retryResult==='formatting')message.textContent=storageText.formatting;
  else if(fs.retrySucceeded)message.textContent=fs.retryResult==='formatted_reboot_required'?'Formatted. Restart the device now.':'Safe mount probe succeeded. Restart the device. Do not format.';
  else if(fs.mounted)message.textContent='LittleFS is mounted; recovery not needed.';
  else if(!fs.partitionFound)message.textContent='Storage partition missing. Check the flashed partition table; do not format.';
  else if(fs.formatEligible&&fs.bootAction==='no_superblock')message.textContent=storageText.noSuperblock;
  else message.textContent='Mount unavailable. Safe retry will not erase files.';
 }catch(e){current=null;message.textContent='Unable to read local status: '+e.message}
 controls();
}
document.getElementById('refresh').addEventListener('click',()=>{if(!busy)refresh()});
copyReport.addEventListener('click',async()=>{
 if(copyReport.disabled)return;
 busy=true;controls();report.hidden=true;report.textContent='';message.textContent='';
 try{
  const query=new URLSearchParams({token:current.token});
  const r=await fetch('/api/storage/inspect?'+query,{cache:'no-store'});
  if(!r.ok)throw Error('HTTP '+r.status);
  const text=JSON.stringify(await r.json(),null,2);
  try{await navigator.clipboard.writeText(text);message.textContent=storageText.copied}
  catch{report.textContent=text;report.hidden=false}
 }catch{message.textContent=storageText.failed}
 finally{busy=false;controls()}
});
async function post(path,fields){
 const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({token:current.token,...fields})});
 const payload=await r.json();if(!r.ok)throw Error(payload.message||payload.code||'Request rejected');return payload;
}
restart.addEventListener('click',async()=>{
 if(busy||!current?.token||!confirm('Restart the device now?'))return;
 busy=true;controls();
 try{await post('/api/device/restart',{confirm:'restart'});message.textContent='Restarting. Open the dashboard again when the station is back.';}
 catch(e){busy=false;controls();message.textContent='Restart refused: '+e.message}
});
async function run(path,fields,waiting){
 busy=true;controls();message.textContent=waiting;
 try{
  const token=current.token;
  const payload=await post(path,fields);
  for(let i=0;i<80;i++){
   await new Promise(resolve=>setTimeout(resolve,500));
   const next=await status();
   if(next.token!==token)throw Error('Station restarted. Refresh the page.');
   const result=next.control?.results?.find(v=>v.id===payload.commandId);
   if(result){
    await refresh();if(result.error)message.textContent='Command result: '+result.error;
    return;
   }
  }
  message.textContent='Completion has not been confirmed. Refresh to check the station.';
 }catch(e){message.textContent='Storage command: '+e.message}
 finally{busy=false;controls();}
}
format.addEventListener('click',()=>{
 if(format.disabled||prompt('This erases LittleFS archives. Type FORMAT to continue.')!=='FORMAT')return;
 run('/api/storage/format',{confirm:'FORMAT'},storageText.formatting);
});
retry.addEventListener('click',()=>{
 if(!retry.disabled)run('/api/storage/retry',{},'Retrying the LittleFS mount…');
});
refresh();
</script></body></html>)RECOVERY";
