const assert=require("node:assert/strict"),fs=require("fs"),path=require("path");
global.window={};
eval(fs.readFileSync(path.join(__dirname,"../src/gif_browser.h"),"utf8").split('R"AAPJS(')[1].split(')AAPJS"')[0]);
const api=window.AAPGif;
(async()=>{
 for(const dither of [false,true])for(const cap of [16,32,64,128,256]){
  const w=239,h=17,wr=api.writer(w,h,cap,dither);
  const rgba=new Uint8Array(w*h*4);
  for(let i=0;i<rgba.length;i+=4)rgba.set([i%255,(i>>1)%255,i%127,255],i);
  wr.frame(rgba,40);wr.frame(rgba,70);
  const gif=wr.finish(),parsed=api.reader(await gif.arrayBuffer());
  assert.equal(gif.type,"image/gif");
  assert.equal(parsed.frames.length,2);
  assert.equal(parsed.frames[0].delay,40);assert.equal(parsed.frames[1].delay,70);
  assert(new Set(api.decode(parsed.frames[0])).size<=cap);
  assert.equal(api.decode(parsed.frames[1]).length,1);
 }
 const gradient=new Uint8Array(64*64*4);
 for(let i=0;i<4096;i++)gradient.set([i%64*4,(i>>6)*4,i%256,255],4*i);
 const encode=d=>{const wr=api.writer(64,64,32,d);wr.frame(gradient,50);wr.frame(gradient,50);return wr.finish().arrayBuffer()};
 const normal=await encode(false),pattern=await encode(true);
 assert.notDeepEqual(pattern,normal);
 assert.deepEqual(pattern,await encode(true));
 console.log("Bayer dithering, palette bounds and static delta frames OK");
 console.log("GIF-only palette limits, unchanged frame and timing OK");
})().catch(err=>{console.error(err);process.exitCode=1;});
