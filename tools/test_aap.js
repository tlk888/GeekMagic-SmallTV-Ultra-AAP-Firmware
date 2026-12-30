const fs=require("fs"),assert=require("assert"),path=require("path");
global.window={};
eval(fs.readFileSync(path.join(__dirname,"../src/gif_browser.h"),"utf8").split('R"AAPJS(')[1].split(')AAPJS"')[0]);
const api=window.AAPGif;
function verify(buf,frames){
 let p=4;
 const byte=()=>buf.readUInt8(p++),word=()=>byte()+256*byte();
 assert.equal(buf.toString("ascii",0,4),"AAP2");
 const W=byte(),H=byte(),img=new Uint16Array(W*H);
 let palette=[];
 for(const [delay,expected] of frames){
  assert.equal(word(),delay);
  const x=byte(),y=byte(),w=byte(),h=byte(),n=word();
  assert(w&&h&&x+w<=W&&y+h<=H);
  if(n)palette=Array.from({length:n},()=>256*byte()+byte());
  const indices=[];
  while(indices.length<w*h){
   const t=byte(),op=t>>6,count=(t&63)===63?word():(t&63)+1;
   assert(count&&indices.length+count<=w*h);
   const v=op===1?byte():0;
   const bits=Math.max(1,Math.ceil(Math.log2(palette.length)));
   const start=p;
   if(op===3)p+=Math.ceil(bits*count/8);
   for(let i=0;i<count;i++){
    const off=start+Math.floor(i*bits/8);
    const idx=op===3?((buf[off]|buf[off+1]<<8)>>(i*bits%8))&((1<<bits)-1):op===0?byte():op===1?v:indices[indices.length-w];
    assert(idx<palette.length);
    const j=indices.length;
    img[(y+Math.floor(j/w))*W+x+j%w]=palette[idx];
    indices.push(idx);
   }
  }
  assert.deepStrictEqual(img,expected);
 }
 assert.equal(word(),0);assert.equal(p,buf.length);
}
(async()=>{
 for(const w of [240,37]){
  const pack=api.packedWriter(w,w),gif=api.writer(w,w,pack),frames=[];
  for(let f=0;f<24;f++){
   const rgba=new Uint8Array(w*w*4),expected=new Uint16Array(w*w);
   for(let i=0;i<w*w;i++){
    const x=i%w,y=Math.floor(i/w);
    const r=w===240?(x>=f*8&&x<f*8+16&&y>=90&&y<106?255:0):f<2?0:(x*23+f)%256;
    const g=w===240?0:f<2?0:x;
    rgba.set([r,g,0,255],4*i);expected[i]=((r&248)<<8)|((g&252)<<3);
   }
   frames.push([40+f,expected]);gif.frame(rgba,40+f);
  }
  const b=Buffer.from(await pack.finish().arrayBuffer());
  verify(b,frames);assert.throws(()=>verify(b.subarray(0,-1),frames));
  console.log(w,"GIF",gif.finish().size,"AAP",b.length);
 }
 for(const n of [2,3,7,16,31,64,127,256]){
  const w=113,h=59,pack=api.packedWriter(w,h),frames=[];
  for(let f=0;f<3;f++){
   const pal=new Uint8Array(768),expected=new Uint16Array(w*h);
   for(let i=0;i<n;i++){const c=(i+f)%n;pal[i*3]=c&248;pal[i*3+1]=(c&7)*4;}
   const data=Uint8Array.from(expected,(_,i)=>(i+i*i%37)%n);
   data.forEach((v,i)=>{const c=(v+f)%n;expected[i]=((c&248)<<8)|((c&7)<<5);});
   pack.frame(0,0,w,h,40,pal,n,data);frames.push([40,expected]);
  }
  verify(Buffer.from(await pack.finish().arrayBuffer()),frames);
 }
 for(const cap of [256,128,64,32,16]){
  const w=240,pack=api.packedWriter(w,w),wr=api.writer(w,w,pack,cap);
  let seed=42;
  for(let f=0;f<4;f++){
   const rgba=new Uint8Array(4*w*w);
   for(let i=0;i<rgba.length;i+=4){
    seed=(Math.imul(seed,1664525)+1013904223)>>>0;
    rgba.set([seed>>>24,seed>>>16&255,seed>>>8&255,255],i);
   }
   wr.frame(rgba,40);
  }
  const bytes=Buffer.from(await pack.finish().arrayBuffer());
  assert(bytes.readUInt16LE(12)<=cap);
  console.log("240x240 noise",cap,bytes.length);
 }
 const big={gif:{size:100},packed:{size:300}};
 assert.equal(api.choose(null,big,300,"force").name,"AAP");
 assert.equal(api.choose(null,big,299,"force"),null);
 for(const mode of ["auto","prefer"])assert.equal(api.choose(null,big,300,mode).name,"GIF delta");
 const c={gif:{size:100},packed:{size:110}};
 assert.equal(api.choose(null,c,110).name,"GIF delta");
 assert.equal(api.choose(null,c,110,true).name,"AAP");
 assert.equal(api.choose(null,c,109,true).name,"GIF delta");
 assert.equal(api.choose(null,c,99),null);
 assert.equal(api.choose({size:99},c,110,true).name,"GIF original");
})().catch(e=>{console.error(e);process.exitCode=1});
