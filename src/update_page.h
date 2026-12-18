// The firmware update page (/update). It is sent in two parts with `const B={...}` (board, version,
// feed URL) between them; see net.cpp.
//
// The page can install a file the user picks, or fetch the newest release from the project site
// (B.feed + "latest.json", written by tools/make-release.sh and served by GitHub Pages, which allows
// cross-origin reads; GitHub's release downloads don't). A download is checked against the published
// size and SHA-256 before it is sent to the controller.
#pragma once
#include <Arduino.h>

static const char PAGE_UPDATE_A[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>GoStream controller update</title>
<style>*{box-sizing:border-box}body{margin:0;background:#0b0c0e;color:#e6e9ee;font:16px/1.45 system-ui,-apple-system,sans-serif}
main{max-width:520px;margin:0 auto;padding:24px 18px 40px;display:grid;grid-template-columns:minmax(0,1fr);gap:14px}
h1{font-size:22px;margin:0}input,button{font:inherit}
button{font-weight:700;border:0;border-radius:12px;padding:14px;background:#f2a516;color:#1a1205}button:disabled{opacity:.5}
input[type=file]{width:100%;padding:10px;border-radius:10px;border:2px solid #2c3139;background:#1a1d22;color:#e6e9ee}
form{display:grid;gap:10px}
p{color:#8b95a3;margin:0}b{color:#e6e9ee}a{color:#f2a516}code{color:#e6e9ee;font-size:14px;word-break:break-all}
.box{background:#1a1d22;border:2px solid #2c3139;border-radius:12px;padding:14px 16px;display:grid;gap:8px}
ul{margin:0;padding:0;list-style:none;display:grid;gap:8px;color:#8b95a3}li{display:grid;grid-template-columns:22px 1fr}
li i{font-style:normal;font-weight:700}li.yes i,li.yes code{color:#4ee08a}li.no i{color:#ff6b5e}
#msg.bad{color:#ff6b5e}#msg.good{color:#4ee08a}</style></head><body><main>
<h1>Update firmware</h1><script>const B=)HTML";

static const char PAGE_UPDATE_B[] PROGMEM = R"HTML(</script>
<p id="dev"></p>
<div class="box">
<p><b>The file for this controller:</b> <code>gostream-controller-&lt;version&gt;-update.bin</code></p>
<p>A release on GitHub has several files. Pick the one with the check mark:</p>
<ul>
<li class="yes"><i>✓</i><span><code>gostream-controller-&lt;version&gt;-update.bin</code><br>Use this one: updates this controller over Wi-Fi, on this page.</span></li>
<li class="no"><i>✗</i><span><code>gostream-controller-&lt;version&gt;.bin</code><br>The complete image for a new board, flashed once over USB at address 0x0. It won't install here.</span></li>
<li class="no"><i>✗</i><span><code>SHA256SUMS.txt</code><br>Checksums, not firmware.</span></li>
</ul>
<p id="latest">Checking for the latest version…</p>
<button id="auto" type="button" hidden></button>
<p><a id="rel" target="_blank" rel="noopener">Releases on GitHub</a></p>
</div>
<form id="f"><input id="file" type="file" accept=".bin" required><button>Upload and install</button></form>
<p id="msg" role="status"></p>
<p>The switcher keeps running during the update; the controller restarts at the end (about 10 seconds). Keep it powered until then. Settings are kept.</p>
<p><a href="/">Back to settings</a></p>
</main><script>
const $=id=>document.getElementById(id)
$("dev").innerHTML="This controller: <b></b> running firmware <b></b>"
$("dev").children[0].textContent=B.board;$("dev").children[1].textContent="v"+B.version
$("rel").href=B.repo+"/releases/latest"
// Versions such as 0.3.0-beta2 compare as [0,3,0,2]; a final 0.3.0 comes after all of its betas.
function ver(v){const m=/^(\d+)\.(\d+)\.(\d+)(?:-\D*(\d+))?/.exec(v)||[];return [+m[1]||0,+m[2]||0,+m[3]||0,m[4]===undefined?1e9:+m[4]]}
function cmp(a,b){a=ver(a);b=ver(b);for(let i=0;i<4;i++)if(a[i]!=b[i])return a[i]-b[i];return 0}
let NEW=null
fetch(B.feed+"latest.json?t="+Date.now(),{cache:"no-store"}).then(r=>r.json()).then(j=>{
  const tag=String(j.version||""),f=j.update,l=$("latest")
  if(!tag||!f||!f.file)throw 0
  const d=cmp(tag,B.version)
  if(d==0){l.textContent="This controller has the latest version, v"+tag+"."}
  else if(d<0){l.textContent="This controller runs v"+B.version+", newer than the latest release (v"+tag+"). No update needed."}
  else{
    NEW={tag,...f}
    l.textContent="A newer version is out: v"+tag+". Install it with the button, or download it yourself: "
    const k=document.createElement("a");k.href=B.repo+"/releases/download/v"+tag+"/"+f.file;k.textContent=f.file;l.append(k)
    $("auto").textContent="Download and install v"+tag;$("auto").hidden=false}
}).catch(()=>{$("latest").textContent="Couldn't check for a newer version (no internet on this phone or computer, or no release published yet). You can still upload a file you downloaded."})
// What a file is. An ESP32-S3 image starts with 0xE9 and has chip id 9 at byte 12. An app (what
// this page installs) has the app descriptor magic at byte 32; the complete USB image starts with
// the bootloader, which doesn't. A GoStream controller app also contains the text "gsctl-fw:<version>".
const TAG=[..."gsctl"+"-fw:"].map(c=>c.charCodeAt(0))
function find(d,t){outer:for(let i=0;i+t.length<=d.length;i++){for(let j=0;j<t.length;j++)if(d[i+j]!=t[j])continue outer;return i}return -1}
function problem(d){
  if(d.length<64||d[0]!=0xe9)return"This isn't a firmware file for this controller. Use gostream-controller-<version>-update.bin."
  if(d[12]!=9||d[13]!=0)return"This firmware is for a different chip, not this ESP32-S3 controller."
  if(!(d[32]==0x32&&d[33]==0x54&&d[34]==0xcd&&d[35]==0xab))return"This is the complete image for the first install over USB. For an update here, use gostream-controller-<version>-update.bin."
  if(find(d,TAG)<0)return"This is firmware for a different project, not the GoStream controller."
  return""}
function fileVersion(d){const i=find(d,TAG);if(i<0)return"";let s="";for(let k=i+TAG.length;k<d.length&&d[k]&&s.length<32;k++)s+=String.fromCharCode(d[k]);return s}
// SHA-256, checked against the published one: the page is served over plain http, where the
// browser's own crypto isn't available.
function sha256(d){
  const K=[],H=[1779033703,3144134277,1013904242,2773480762,1359893119,2600822924,528734635,1541459225]
  for(let n=2,c=0;c<64;n++){let p=1;for(let i=2;i*i<=n;i++)if(n%i==0){p=0;break}if(p)K[c++]=(Math.cbrt(n)%1)*4294967296|0}
  const l=d.length,nb=((l+9+63)>>6)<<6,m=new Uint8Array(nb);m.set(d);m[l]=128
  const v=new DataView(m.buffer);v.setUint32(nb-8,Math.floor(l/536870912));v.setUint32(nb-4,l*8>>>0)
  const w=new Int32Array(64),R=(x,n)=>x>>>n|x<<32-n
  for(let o=0;o<nb;o+=64){
    for(let i=0;i<16;i++)w[i]=v.getInt32(o+i*4)
    for(let i=16;i<64;i++){const a=w[i-15],b=w[i-2];w[i]=(R(a,7)^R(a,18)^a>>>3)+w[i-16]+(R(b,17)^R(b,19)^b>>>10)+w[i-7]|0}
    let [a,b,c,e,f,g,h,k]=H,t
    for(let i=0;i<64;i++){t=k+(R(f,6)^R(f,11)^R(f,25))+(f&g^~f&h)+K[i]+w[i]|0
      const u=(R(a,2)^R(a,13)^R(a,22))+(a&b^a&c^b&c)|0;k=h;h=g;g=f;f=e+t|0;e=c;c=b;b=a;a=t+u|0}
    ;[a,b,c,e,f,g,h,k].forEach((x,i)=>H[i]=H[i]+x|0)}
  return H.map(x=>(x>>>0).toString(16).padStart(8,"0")).join("")}
function say(t,c){const m=$("msg");m.className=c||"";m.textContent=t}
function busy(on){$("auto").disabled=on;$("f").querySelector("button").disabled=on}
async function upload(blob,name){
  const d=new Uint8Array(await blob.arrayBuffer()),p=problem(d)
  if(p){say(p,"bad");busy(false);return}
  const fv=fileVersion(d)
  const fd=new FormData();fd.append("firmware",blob,name||"firmware.bin")
  const x=new XMLHttpRequest();x.open("POST","/update")
  x.upload.onprogress=e=>say("Installing"+(fv?" v"+fv:"")+": sending to the controller "+Math.round(e.loaded*100/e.total)+"%")
  x.onload=()=>{if(x.status==200){say("Done. The controller is restarting; this page reloads in 20 seconds.","good");setTimeout(()=>location.reload(),20000)}else{say("Update failed: "+x.responseText+". Nothing was changed.","bad");busy(false)}}
  x.onerror=()=>{say("Upload interrupted. Nothing was changed; try again.","bad");busy(false)};x.send(fd)}
$("f").addEventListener("submit",e=>{e.preventDefault();const f=$("file").files[0];if(!f)return;busy(true);say("");upload(f,f.name)})
$("auto").addEventListener("click",async()=>{
  if(!NEW)return;busy(true)
  try{
    const r=await fetch(B.feed+NEW.file,{cache:"no-store"});if(!r.ok)throw"the download failed ("+r.status+")"
    const rd=r.body.getReader(),parts=[];let got=0
    for(;;){const {done,value}=await rd.read();if(done)break;parts.push(value);got+=value.length
      say("Downloading v"+NEW.tag+": "+Math.round(got*100/NEW.size)+"%")}
    const d=new Uint8Array(got);let o=0;for(const p of parts){d.set(p,o);o+=p.length}
    if(got!=NEW.size)throw"the download was incomplete"
    say("Checking the download…");await new Promise(r=>setTimeout(r,20))
    if(sha256(d)!=NEW.sha256)throw"the download didn't match its checksum"
    upload(new Blob([d]),NEW.file)
  }catch(e){say("Couldn't download the update: "+(typeof e=="string"?e:"no internet connection?")+". Nothing was changed; try again, or download the file yourself.","bad");busy(false)}})
</script></body></html>)HTML";
