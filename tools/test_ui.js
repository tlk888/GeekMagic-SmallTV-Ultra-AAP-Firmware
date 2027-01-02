const fs=require("node:fs"),path=require("node:path"),assert=require("node:assert/strict"),vm=require("node:vm");
const read=name=>fs.readFileSync(path.join(__dirname,"../src",name),"utf8");
const ctx={window:{},Blob};vm.createContext(ctx);
vm.runInContext(read("gif_browser.h").split('R"AAPJS(')[1].split(')AAPJS"')[0],ctx);
const api=ctx.window.AAPGif,frames=Array.from({length:50},()=>({delay:40}));
for(const [ed,count,duration] of [[{},50,2000],[{start:11,end:30},20,800],[{fps:10},20,2000],[{speed:2},50,1000],[{start:6,end:30,fps:10,speed:0.5},20,2000]]){
  const t=api.timeline(frames,ed);assert.equal(t.count,count);assert.equal(t.duration,duration);
  assert.equal(t.delays.reduce((a,b)=>a+b),duration);
  assert.equal(t.delays.findIndex(x=>x>0),(ed.start||1)-1);
}
for(const ed of [{start:1,end:1},{start:0},{end:51},{fps:-5},{speed:0}])assert.throws(()=>api.timeline(frames,ed));
let xhr,send,attempts=0;
const file={size:400000,name:"firmware.bin.gz"};
const fields={fw:{files:[file]},ota:{addEventListener:(k,fn)=>send=()=>fn({preventDefault(){}})},otaBar:{},otaStatus:{}};
vm.runInNewContext(read("ota.js"),{window:{addEventListener(){}},document:{getElementById:k=>fields[k],querySelectorAll:()=>[fields.fw]},
 FormData:class{constructor(f){assert.equal(f,fields.ota)}},
 XMLHttpRequest:class{constructor(){xhr=this;this.upload={}}open(method,url){assert.equal(method,"POST");assert.equal(url,"/update?size=400000")}send(){attempts++}}});
send();send();assert.equal(attempts,1);
for(const loaded of [20,50,100]){
 xhr.upload.onprogress({lengthComputable:true,loaded,total:100});
 assert.equal(fields.otaBar.value,Math.min(loaded,99));
}
xhr.onerror();assert.match(fields.otaStatus.textContent,/unknown/);assert(!fields.fw.disabled);
send();xhr.status=500;xhr.responseText="Write failed";xhr.onload();assert.match(fields.otaStatus.textContent,/500/);
send();xhr.status=200;xhr.responseText="Update Success: Rebooting...";xhr.onload();assert.equal(fields.otaBar.value,100);
assert.match(fields.otaStatus.textContent,/accepted/);
const query=read("weather_service.h").match(/QUERY\[\]="([^"]+)"/)[1];
assert(read("weather_browser.js").includes(query));
assert(!/WiFiClientSecure|BearSSL|tcp_connect\([^;]*,443,/.test(read("main.cpp")+read("weather_service.h")));
assert(read("weather_service.h").includes("tcp_connect(connection,ip,80,onConnected)"));
const main=read("main.cpp");
assert(main.includes('MODE_CLOCK,MODE_FORECAST,MODE_DAILY,MODE_GIF,MODE_SKY'));
assert(main.includes("MODE_DAILY=7")&&main.includes("CAROUSEL_MASK=0x1f"));
assert.equal(JSON.parse(main.split('R"AAP(')[1].split(')AAP"')[0]).display,"fullscreen");
console.log("Timeline, OTA progress/errors, weather query parity, HTTP-only ESP transport, display modes and manifest OK");

const display=main.split("void root() {")[1].split("void settingsPage()")[0];
assert(display.includes("name='mode'"));
for(const x of ["appendForm(","name='brightness'","name='zone'","name='language'","/status.json"])assert(!display.includes(x));
const settings=main.split('void settingsPage(){')[1].split('void servicePage(){')[0];
for(const x of ["if(!auth())return;","appendForm(page,csrfToken)","name='brightness'","name='language'","name='zone'","/status.json","name='volume'"])assert(settings.includes(x),x);
assert(main.includes('server.on("/settings",HTTP_GET,settingsPage)'));
assert(main.includes('sendHeader("Location","/settings#weather")'));
assert(!read("mobile.js").includes('["/weather","Weather"]'));
const routes=read("album_routes.inc"),album=routes.split("void carouselPage()")[0],carousel=routes.split("void carouselPage()")[1].split("bool albumReceiving")[0];
assert(album.includes("name='g")&&album.includes("name='slot'"));
assert(carousel.includes("name='t")&&!carousel.includes("name='slot'")&&carousel.includes("CAROUSEL_MODES[i]==MODE_GIF"));
const format=routes.split("void initAlbum(){")[1].split("void albumSettings()")[0];
for(const check of ["!albumAuth()","!validLayout()",'server.arg("confirm")!="erase"',"albumReceiving()","Update.isRunning()","resetSlides()","!selectVolume(volume)"])
  assert(format.includes(check)&&format.indexOf(check)<format.indexOf("LittleFS.format()"),check);
assert.equal((routes+main).split("LittleFS.format()").length,2);
console.log("Screen / settings split, per-slot and per-screen forms, explicit format guards OK");
const mobile=read("mobile.js");
const links=mobile.split("const links=[")[1].split("];")[0];
assert.deepEqual([...links.matchAll(/\["([^"]+)","[^"]+",'/g)].map(x=>x[1]),["/","/album","/carousel","/settings","/update"]);
assert(mobile.includes('stroke="currentColor"')&&mobile.includes('aria-hidden="true"'));
console.log("Five labeled inline SVG tabs OK");
