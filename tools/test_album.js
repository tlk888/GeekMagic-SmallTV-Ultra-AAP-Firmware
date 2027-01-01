const fs=require("node:fs"),vm=require("node:vm"),assert=require("node:assert/strict");
const read=name=>fs.readFileSync(require("node:path").join(__dirname,"../src",name),"utf8");
const markup=read("album_routes.inc");
assert.match(markup,/name='framing' value='crop' checked/);
assert(!/gifBudget|gifMax/.test(markup));
function control(){
  return {before(){},append(){},style:{setProperty(k,v){this[k]=v}},validity:{valid:true},removeAttribute(){},addEventListener(k,f){this[k]=f}};
}
const elements=Object.fromEntries(Array.from(markup.matchAll(/id='(\w+)'/g),m=>[m[1],control()]));
const input=control(),form=control(),framing=[control(),control()];
framing.value="crop";form.elements={gif:input,framing};form.dataset={budget:"737280"};
input.files=[{}];
let callback,args;
const ctx={document:{createElement:control,getElementById:id=>elements[id]},URL:{createObjectURL:()=>"blob:test",revokeObjectURL(){}},
  setTimeout:f=>callback=f,clearTimeout:()=>callback=null,addEventListener(){}};
ctx.window=ctx;
vm.runInNewContext(read("gif_browser.h").split('R"AAPJS(')[1].split(')AAPJS"')[0],ctx);
let paused=0,resumed=0;
ctx.AAPGif.player=()=>({pause(){paused++},resume(){resumed++},close(){}});
ctx.AAPGif.reader=()=>({});
ctx.AAPGif.readSource=async()=>({width:360,height:300,frames:Array(50)});
ctx.AAPGif.prepare=async(...values)=>{args=values;return {w:240,h:240,blob:{size:1000,arrayBuffer:async()=>new ArrayBuffer(0)},count:5,duration:200}};
ctx.AAPGif.setupEditor(form);
(async()=>{
 const {gifStart:a,gifEnd:b,trimLeft:l,trimRight:r,gifDither:d,gifSummary:summary}=elements;
 await input.change();
 assert.deepEqual([a.value,b.value],[1,50]);
 l.value=10;l.input();r.value=40;r.input();
 assert.deepEqual([a.value,b.value],[10,40]);
 a.value=15;a.input();b.value=29;b.input();
 assert.deepEqual([l.value,r.value],[15,29]);
 l.value=49;l.input();assert.equal(a.value,28);
 r.value=2;r.input();assert.equal(b.value,29);
 b.value="";b.input();assert.equal(callback,null);b.change();assert.equal(b.value,29);
 d.checked=true;d.input();await callback();
 assert.equal(args[1],240);assert.equal(args[3].size,300);assert.equal(args[7].dither,true);
 assert.match(summary.textContent,/available after upload/);
 framing.value="fit";framing[1].change();await callback();assert.equal(args[3],null);
 const prior=resumed;
 l.pointerdown({pointerId:5});l.value=12;l.input();assert.equal(callback,null);assert(paused>0);
 l.lostpointercapture({pointerId:5});await callback();assert(resumed>prior);
 const gray=new Uint8ClampedArray([10,30,50,255]);ctx.AAPGif.adjust(gray,1,1,{saturation:-100,smooth:true});
 assert.equal(gray[0],gray[2]);assert.equal(gray[3],255);
 const frame=new Uint8ClampedArray([0,0,0,255,255,255,255,255]);ctx.AAPGif.adjust(frame,2,1,{smooth:true});
 assert(frame[0]>0&&frame[4]<255&&frame[4]>frame[0]);
 console.log("Album crop, framing, trim synchronization, boundary clamps and preview OK");
})().catch(err=>{console.error(err);process.exitCode=1});
