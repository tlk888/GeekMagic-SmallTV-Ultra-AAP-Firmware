#pragma once
#include <Arduino.h>
static const char GIF_BROWSER_JS[] PROGMEM=R"AAPJS(
"use strict";
window.AAPGif=(()=>{
const limit=800*1024;
function reader(buf){
  const a=new Uint8Array(buf);let p=0;
  function take(n){if(n<0||p+n>a.length)throw Error("Truncated GIF");const b=a.subarray(p,p+n);p+=n;return b;}
  function byte(){return take(1)[0];}
  function word(){const b=take(2);return b[0]+256*b[1];}
  function blocks(){const list=[];let total=0;for(;;){const n=byte();if(!n)break;list.push(take(n));total+=n;}const b=new Uint8Array(total);let at=0;for(const x of list){b.set(x,at);at+=x.length;}return b;}
  function palette(flags){return flags&128?take(3*(2<<(flags&7))):null;}
  const sig=String.fromCharCode(...take(6));if(sig!=="GIF87a"&&sig!=="GIF89a")throw Error("Not a GIF");
  const width=word(),height=word(),flags=byte(),bg=byte();byte();
  if(!width||!height||width*height>4000000||width>2500||height>2500)throw Error("Source dimensions too large");
  const global=palette(flags),frames=[];let gce={delay:100,dispose:0,transparent:-1},pixels=0;
  for(;;){
    const type=byte();if(type===0x3b)break;
    if(type===0x21){const ext=byte();if(ext===0xf9){if(byte()!==4)throw Error("Bad GIF control");const f=byte(),delay=word()*10,tr=byte();if(byte()!==0)throw Error("Bad GIF control");gce={delay:delay||100,dispose:(f>>2)&7,transparent:f&1?tr:-1};}
      else {if(ext===1)throw Error("GIF text extension not supported");blocks();}continue;}
    if(type!==0x2c)throw Error("Bad GIF block");
    const x=word(),y=word(),w=word(),h=word(),f=byte();
    if(!w||!h||x+w>width||y+h>height||gce.dispose>3)throw Error("Invalid GIF frame");
    const pal=palette(f)||global;if(!pal)throw Error("Missing GIF palette");
    const min=byte();if(min<2||min>8)throw Error("Invalid GIF codes");
    frames.push({...gce,x,y,w,h,pal,min,interlace:!!(f&64),data:blocks()});
    pixels+=w*h;if(frames.length>400||pixels>100000000)throw Error("Too many frames or pixels (400 frames maximum)");
    gce={delay:100,dispose:0,transparent:-1};
  }
  if(frames.length<2)throw Error("Choose a genuinely animated GIF (2+ frames)");
  return {kind:"gif",width,height,global,bg,frames};
}
// Extract the compressed image chunks from each ANMF frame. Decode each as a
// standalone WebP with the browser's image decoder, even on ordinary LAN HTTP.
// No WebCodecs, worker, remote service, or ESP WebP decoder is required.
function webpReader(buf){
  const a=new Uint8Array(buf),v=new DataView(a.buffer,a.byteOffset,a.byteLength);
  const tag=p=>String.fromCharCode(...a.subarray(p,p+4));
  const u24=p=>a[p]+256*a[p+1]+65536*a[p+2];
  if(a.length<12||tag(0)!=="RIFF"||tag(8)!=="WEBP")throw Error("Not a WebP");
  const end=v.getUint32(4,true)+8;if(end<12||end>a.length)throw Error("Truncated WebP");
  let width=0,height=0,animated=false,animationHeader=false,background=[0,0,0,0],profile=null,pixels=0;
  const frames=[];
  function chunks(start,stop,visit){
    for(let p=start;p<stop;){
      if(p+8>stop)throw Error("Truncated WebP chunk");
      const size=v.getUint32(p+4,true),at=p+8,next=at+size+(size&1);
      if(next>stop)throw Error("Truncated WebP chunk");
      visit(tag(p),at,size,a.subarray(p,next));p=next;
    }
  }
  chunks(12,end,(type,p,n,raw)=>{
    if(type==="VP8X"){
      if(n!==10||width)throw Error("Invalid WebP canvas");
      animated=!!(a[p]&2);width=u24(p+4)+1;height=u24(p+7)+1;
      if(width>2500||height>2500||width*height>4000000)throw Error("Source dimensions too large");
    }else if(type==="ICCP"){profile=raw;}
    else if(type==="ANIM"){
      if(n!==6||animationHeader)throw Error("Invalid WebP animation");
      animationHeader=true;background=[a[p+2],a[p+1],a[p],a[p+3]];
    }else if(type==="ANMF"){
      if(!animated||!animationHeader||n<16)throw Error("Invalid WebP frame");
      const x=u24(p)*2,y=u24(p+3)*2,w=u24(p+6)+1,h=u24(p+9)+1,delay=u24(p+12)||100,flags=a[p+15];
      if(x+w>width||y+h>height)throw Error("WebP frame outside canvas");
      let alpha=null,image=null,format="";
      chunks(p+16,p+n,(name,at,size,part)=>{
        if(name==="ALPH"){if(alpha||image)throw Error("Invalid WebP alpha");alpha=part;}
        if(name==="VP8 "||name==="VP8L"){if(image||!size)throw Error("Invalid WebP image");image=part;format=name;}
      });
      if(!image||(alpha&&format==="VP8L"))throw Error("Missing or invalid WebP image data");
      frames.push({x,y,w,h,delay,dispose:!!(flags&1),replace:!!(flags&2),alpha,image,
        hasAlpha:!!alpha||(format==="VP8L"&&image.length>=13&&!!(image[12]&16))});
      pixels+=w*h;if(frames.length>400||pixels>100000000)throw Error("Too many frames or pixels (400 frames maximum)");
    }
  });
  if(!animated||!animationHeader||frames.length<2)throw Error("Choose a genuinely animated WebP (2+ frames)");
  return {kind:"webp",width,height,background,profile,frames};
}
function webpFrameBlob(src,f){
  const le24=n=>[n&255,(n>>8)&255,(n>>16)&255];
  const le32=n=>[...le24(n),(n>>>24)&255];
  const parts=[];
  if(f.alpha||src.profile){
    const flags=(f.hasAlpha?16:0)|(src.profile?32:0);
    parts.push(new Uint8Array([86,80,56,88,10,0,0,0,flags,0,0,0,...le24(f.w-1),...le24(f.h-1)]));
  }
  if(src.profile)parts.push(src.profile);
  if(f.alpha)parts.push(f.alpha);
  parts.push(f.image);
  const size=4+parts.reduce((n,p)=>n+p.length,0);
  return new Blob([new Uint8Array([82,73,70,70,...le32(size),87,69,66,80]),...parts],{type:"image/webp"});
}
async function browserImage(blob){
  if(typeof createImageBitmap==="function"){try{return await createImageBitmap(blob);}catch(e){/* older implementations may need img */}}
  const url=URL.createObjectURL(blob);
  try{return await new Promise((resolve,reject)=>{
    const im=new Image();im.onload=()=>resolve(im);im.onerror=()=>reject(Error("This browser cannot decode the WebP frame"));im.src=url;
  });}finally{URL.revokeObjectURL(url);}
}
async function readSource(file){
  if(!file||file.size>20*1024*1024)throw Error("Choose an animation up to 20 MiB");
  const buf=await file.arrayBuffer(),a=new Uint8Array(buf);
  return a[0]===82&&a[1]===73&&a[2]===70&&a[3]===70?webpReader(buf):reader(buf);
}
function cropRect(src,crop){
  if(!crop)return null;
  const clamp=(n,lo,hi)=>Math.max(lo,Math.min(hi,Math.round(Number(n)||0)));
  const size=clamp(crop.size,1,Math.min(src.width,src.height));
  return {size,x:clamp(crop.x,0,src.width-size),y:clamp(crop.y,0,src.height-size)};
}
function outputGeometry(src,max,crop){
  const c=cropRect(src,crop);
  if(c)return {x:c.x,y:c.y,sw:c.size,sh:c.size,w:max,h:max};
  const scale=Math.min(1,max/Math.max(src.width,src.height));
  return {x:0,y:0,sw:src.width,sh:src.height,w:Math.max(1,Math.round(src.width*scale)),h:Math.max(1,Math.round(src.height*scale))};
}
function decode(f){
  const clear=1<<f.min,end=clear+1,pre=new Uint16Array(4096),suffix=new Uint8Array(4096),stack=new Uint8Array(4096),out=new Uint8Array(f.w*f.h);
  let p=0,buf=0,bits=0,size=f.min+1,next=end+1,old=-1,first=0,at=0;
  function code(){while(bits<size){if(p>=f.data.length)throw Error("Truncated GIF pixels");buf|=f.data[p++]<<bits;bits+=8;}const v=buf&((1<<size)-1);buf>>>=size;bits-=size;return v;}
  while(true){
    let c=code();if(c===clear){size=f.min+1;next=end+1;old=-1;continue;}
    if(c===end)break;
    const input=c;let sp=0;
    if(c===next&&old>=0){stack[sp++]=first;c=old;}
    else if(c>=next)throw Error("Invalid GIF compression");
    while(c>=clear){if(c<=end||c>=next||sp>=4095)throw Error("Invalid GIF dictionary");stack[sp++]=suffix[c];c=pre[c];}
    stack[sp++]=first=c;
    if(old>=0&&next<4096){pre[next]=old;suffix[next++]=first;if(next===(1<<size)&&size<12)size++;}
    old=input;
    while(sp){if(at>=out.length)throw Error("Too many GIF pixels");out[at++]=stack[--sp];}
  }
  if(at!==out.length)throw Error("Incomplete GIF frame");
  return out;
}
function encode(indices,minBits=8){
  const clear=1<<minBits,end=clear+1;
  let bytes=[],buf=0,bits=0,size=minBits+1,next=end+1,dict=new Map();
  function code(c){buf|=c<<bits;bits+=size;while(bits>=8){bytes.push(buf&255);buf>>>=8;bits-=8;}}
  code(clear);let old=indices[0];
  for(let i=1;i<indices.length;i++){
    const c=indices[i],key=old*256+c,v=dict.get(key);
    if(v!==undefined){old=v;continue;}
    code(old);
    if(next<4096){dict.set(key,next++);if(next>(1<<size)&&size<12)size++;}
    else{code(clear);dict.clear();size=minBits+1;next=end+1;}
    old=c;
  }
  code(old);
  // The decoder adds its final dictionary entry before reading the end code.
  if(next===(1<<size)&&size<12)size++;
  code(end);if(bits)bytes.push(buf&255);return new Uint8Array(bytes);
}
function palette332(){const p=new Uint8Array(768);for(let i=0;i<256;i++){p[3*i]=Math.round((i>>5)*255/7);p[3*i+1]=Math.round(((i>>2)&7)*255/7);p[3*i+2]=(i&3)*85;}return p;}
function quantize(data){
  const indices=new Uint8Array(data.length/4),pal=new Uint8Array(768),map=new Map();let n=0,exact=true;
  for(let i=0,j=0;i<data.length;i+=4,j++){
    const r=data[i],g=data[i+1],b=data[i+2],key=r*65536+g*256+b;
    let k=map.get(key);if(k===undefined){if(n===256){exact=false;break;}k=n++;map.set(key,k);pal[3*k]=r;pal[3*k+1]=g;pal[3*k+2]=b;}indices[j]=k;
  }
  if(exact)return {indices,pal};
  for(let i=0,j=0;i<data.length;i+=4,j++)indices[j]=(data[i]&224)|((data[i+1]&224)>>3)|(data[i+2]>>6);
  return {indices,pal:palette332()};
}
// Merge the least used color into its nearest remaining neighbor.
function reduceColors(q,max){
  if(max===256)return q;
  const {indices,pal}=q,freq=new Uint32Array(256),to=Uint8Array.from({length:256},(_,i)=>i);
  for(const i of indices)freq[i]++;
  const live=Array.from(to).filter(i=>freq[i]);
  while(live.length>max){
    let pos=0;
    for(let i=1;i<live.length;i++)if(freq[live[i]]<freq[live[pos]])pos=i;
    const a=live.splice(pos,1)[0];let best=Infinity,b;
    for(const i of live){
      const d=2*(pal[3*a]-pal[3*i])**2+4*(pal[3*a+1]-pal[3*i+1])**2+(pal[3*a+2]-pal[3*i+2])**2;
      if(d<best){best=d;b=i;}
    }
    freq[b]+=freq[a];
    for(let i=0;i<256;i++)if(to[i]===a)to[i]=b;
  }
  for(let i=0;i<indices.length;i++)indices[i]=to[indices[i]];
  return q;
}
// Ordered dithering stays anchored to display pixels across frames.
// Pick a second palette entry whose blend best approximates the input.
function ordered(q,data,w){
  const pattern=[0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5];
  const {indices,pal}=q,live=Array.from(new Set(indices)),cache=new Map();
  for(let i=0;i<indices.length;i++){
    const a=indices[i],r=pal[a*3],g=pal[a*3+1],b=pal[a*3+2];
    const dr=data[4*i]-r,dg=data[4*i+1]-g,db=data[4*i+2]-b;
    if(!(dr||dg||db))continue;
    // Bin source colors for the search, then compute exact coverage per pixel.
    const key=(a<<12)|(data[4*i]>>4<<8)|(data[4*i+1]>>4<<4)|(data[4*i+2]>>4);
    let next=cache.get(key);
    if(next===undefined){
      let best=0;next=a;
      const cr=(data[4*i]&240)+7.5-r,cg=(data[4*i+1]&240)+7.5-g,cb=(data[4*i+2]&240)+7.5-b;
      for(const k of live){
        const x=pal[3*k]-r,y=pal[3*k+1]-g,z=pal[3*k+2]-b;
        const dot=2*x*cr+4*y*cg+z*cb;
        if(dot<=0)continue;
        const len=2*x*x+4*y*y+z*z,t=Math.min(1,dot/len);
        const gain=t*(2*dot-t*len);
        if(gain>best){best=gain;next=k;}
      }
      cache.set(key,next);
    }
    if(next===a)continue;
    const x=pal[3*next]-r,y=pal[3*next+1]-g,z=pal[3*next+2]-b;
    const fraction=(2*x*dr+4*y*dg+z*db)/(2*x*x+4*y*y+z*z);
    if(fraction*16>pattern[((i/w&3)<<2)|(i%w&3)]+0.5)indices[i]=next;
  }
}
function writer(w,h,maxColors=256,dither=false){
  const parts=[];let length=0,first=true;
  // Compare actual quantized display colors, not palette indexes: local
  // palettes can change between frames. Encode only the rectangle whose
  // pixels changed, leaving the rest of the prior frame (disposal 1).
  const previous=new Uint32Array(w*h);
  function add(a){const b=a instanceof Uint8Array?a:new Uint8Array(a);parts.push(b);length+=b.length;}
  function word(v){return [v&255,v>>8&255];}
  add([71,73,70,56,57,97,...word(w),...word(h),0xf0,0,0,0,0,0,255,255,255]);
  add([0x21,0xff,11,78,69,84,83,67,65,80,69,50,46,48,3,1,0,0,0]);
  return {frame(rgba,delay){
    const q=reduceColors(quantize(rgba),maxColors);
    if(dither)ordered(q,rgba,w);
    const colors=new Uint32Array(256);
    for(let i=0;i<256;i++)colors[i]=(q.pal[3*i]<<16)|(q.pal[3*i+1]<<8)|q.pal[3*i+2];
    let left=w,top=h,right=-1,bottom=-1;
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
      const i=y*w+x,color=colors[q.indices[i]];
      if(first||previous[i]!==color){
        if(x<left)left=x;if(x>right)right=x;if(y<top)top=y;if(y>bottom)bottom=y;
      }
      previous[i]=color;
    }
    first=false;
    if(right<left){left=top=right=bottom=0;} // retain identical frame timing
    const fw=right-left+1,fh=bottom-top+1,pixels=new Uint8Array(fw*fh);
    // Keep only colors used by this rectangle. A compact local palette and
    // smaller starting LZW code reduce flash reads for low-color animations.
    const remap=new Int16Array(256);remap.fill(-1);
    const compact=new Uint8Array(768);let count=0,pos=0;
    for(let y=0;y<fh;y++)for(let x=0;x<fw;x++){
      const old=q.indices[(top+y)*w+left+x];
      let n=remap[old];
      if(n<0){n=count++;remap[old]=n;compact.set(q.pal.subarray(old*3,old*3+3),n*3);}
      pixels[pos++]=n;
    }
    if(length>limit)return length;
    const minBits=Math.max(2,Math.ceil(Math.log2(count))),data=encode(pixels,minBits);
    add([0x21,0xf9,4,4,...word(Math.min(6000,Math.max(2,Math.round(delay/10)))),0,0]);
    add([0x2c,...word(left),...word(top),...word(fw),...word(fh),128|(minBits-1)]);add(compact.subarray(0,3*(1<<minBits)));add([minBits]);
    for(let i=0;i<data.length;i+=255){const b=data.subarray(i,i+255);add([b.length]);add(b);}add([0]);return length;
  },finish(){add([0x3b]);return new Blob(parts,{type:"image/gif"});}};
}
// Decode all predecessors for disposal and compositing. Emit only selected frames.
function timeline(frames,{start=1,end=frames.length,fps=0,speed=1}={}){
  if(!Number.isInteger(start)||!Number.isInteger(end)||start<1||end>frames.length||end<=start)
    throw Error("Select at least two consecutive frames");
  if(!Number.isFinite(fps)||fps<0||fps>50||!(speed>=0.25&&speed<=4))throw Error("Invalid playback settings");
  let time=0,next=0;
  const samples=[];
  for(let i=start-1;i<end;i++){
    if(!fps||time>=next-0.001){
      samples.push({i,time});
      if(fps)next=(Math.floor(time*fps/1000+0.00001)+1)*1000/fps;
    }
    time+=frames[i].delay/speed;
  }
  if(samples.length<2)throw Error("Clip too short for this FPS. Increase FPS or extend the range.");
  const delays=new Int32Array(end);
  let duration=0;
  for(let j=0;j<samples.length;j++){
    const stop=j+1<samples.length?samples[j+1].time:time;
    const ms=Math.max(20,Math.round((stop-duration)/10)*10);
    if(ms>60000)throw Error("Frame delay exceeds 60 seconds");
    delays[samples[j].i]=ms;duration+=ms;
  }
  return {delays,count:samples.length,duration,edited:start!==1||end!==frames.length||!!fps||speed!==1};
}
function compositor(source){
  const canvas=document.createElement("canvas");canvas.width=source.width;canvas.height=source.height;
  const ctx=canvas.getContext("2d",{willReadFrequently:true});
  const tile=document.createElement("canvas"),tc=tile.getContext("2d");
  const first=source.frames[0];let prev=null,saved=null;
  function clear(x,y,w,h,transparent){
    ctx.clearRect(x,y,w,h);
    if(!transparent&&source.global&&source.bg*3+2<source.global.length){const p=source.bg*3;ctx.fillStyle="rgb("+source.global[p]+","+source.global[p+1]+","+source.global[p+2]+")";ctx.fillRect(x,y,w,h);}
  }
  function webpBackground(x,y,w,h){
    const [r,g,b,a]=source.background;ctx.clearRect(x,y,w,h);
    if(a){ctx.fillStyle="rgba("+r+","+g+","+b+","+(a/255)+")";ctx.fillRect(x,y,w,h);}
  }
  return async n=>{
    if(!n){
      prev=saved=null;ctx.clearRect(0,0,canvas.width,canvas.height);
  if(source.kind==="webp")webpBackground(0,0,source.width,source.height);
  else clear(0,0,source.width,source.height,first.transparent>=0);
    }
    const f=source.frames[n];
    if(source.kind==="webp"){
      if(prev&&prev.dispose)webpBackground(prev.x,prev.y,prev.w,prev.h);
      if(f.replace)ctx.clearRect(f.x,f.y,f.w,f.h);
      const frame=await browserImage(webpFrameBlob(source,f));
      try{
        if(frame.width!==f.w||frame.height!==f.h)throw Error("WebP frame size mismatch");
        ctx.drawImage(frame,f.x,f.y);
      }finally{if(typeof frame.close==="function")frame.close();}
    }else{
    if(prev&&prev.dispose===2)clear(prev.x,prev.y,prev.w,prev.h,prev.transparent>=0);
    if(prev&&prev.dispose===3&&saved)ctx.putImageData(saved,prev.x,prev.y);
    saved=f.dispose===3?ctx.getImageData(f.x,f.y,f.w,f.h):null;
    const decoded=decode(f);tile.width=f.w;tile.height=f.h;
    const img=tc.createImageData(f.w,f.h);let pos=0;
    const rows=[];if(f.interlace){for(const [start,step] of [[0,8],[4,8],[2,4],[1,2]])for(let y=start;y<f.h;y+=step)rows.push(y);}else for(let y=0;y<f.h;y++)rows.push(y);
    for(const y of rows)for(let x=0;x<f.w;x++){const c=decoded[pos++],j=(y*f.w+x)*4;if(c===f.transparent)continue;if(c*3+2>=f.pal.length)throw Error("Invalid palette index");img.data[j]=f.pal[c*3];img.data[j+1]=f.pal[c*3+1];img.data[j+2]=f.pal[c*3+2];img.data[j+3]=255;}
    tc.putImageData(img,0,0);ctx.drawImage(tile,f.x,f.y);
    }
    prev=f;return canvas;
  };
}
// One in-flight frame per player. Pausing keeps the actual displayed pixels.
function player(source,target,fail){
  const draw=compositor(source),ctx=target.getContext("2d");
  let next=0,timer,paused=true,pending=false,closed=false;
  async function step(){
    if(paused||pending||closed)return;
    pending=true;
    const began=performance.now();
    try{
      const data=await draw(next),delay=source.frames[next].delay;
      next=(next+1)%source.frames.length;
      if(paused||closed)return;
      if(target.width!==data.width||target.height!==data.height){target.width=data.width;target.height=data.height;}
      ctx.clearRect(0,0,target.width,target.height);ctx.drawImage(data,0,0);target.hidden=false;
      timer=setTimeout(step,Math.max(4,Math.max(20,delay)-(performance.now()-began)));
    }catch(e){if(!closed)fail(e);}
    finally{pending=false;}
  }
  return {pause(){paused=true;clearTimeout(timer)},resume(){if(paused&&!closed){paused=false;step()}},close(){closed=true;clearTimeout(timer)}};
}
function adjust(data,w,h,edit){
  if(edit.smooth){
    // Weak 3x3 binomial filter with clamped borders.
    const src=data.slice();
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
      const p=4*(y*w+x),l=x?-4:0,r=x<w-1?4:0,u=y?-4*w:0,d=y<h-1?4*w:0;
      for(let j=p;j<p+3;j++)data[j]=(20*src[j]+2*(src[j+l]+src[j+r]+src[j+u]+src[j+d])+
        src[j+l+u]+src[j+r+u]+src[j+l+d]+src[j+r+d]+16)>>5;
    }
  }
  const {brightness=0,contrast=0,saturation=0,warmth=0,hue=0}=edit;
  if(!(brightness||contrast||saturation||warmth||hue))return;
  const gain=1+contrast/100,offset=128*(1-gain)+brightness*1.28;
  const angle=hue*Math.PI/180,c=Math.cos(angle)*(1+saturation/100),s=Math.sin(angle)*(1+saturation/100);
  for(let p=0;p<data.length;p+=4){
    const r=data[p],g=data[p+1],b=data[p+2],y=.299*r+.587*g+.114*b;
    const red=(r-y)*c-(b-y)*s,blue=(r-y)*s+(b-y)*c;
    data[p]=(y+red)*gain+offset+warmth*.55;
    data[p+1]=(y-(.299*red+.114*blue)/.587)*gain+offset;
    data[p+2]=(y+blue)*gain+offset-warmth*.55;
  }
}
async function convert(source,max,notify,crop,maxColors,plan,alive){
  const geo=outputGeometry(source,max,crop),{w,h}=geo;
  const resized=document.createElement("canvas");resized.width=w;resized.height=h;const rc=resized.getContext("2d",{willReadFrequently:true});
  const wr=writer(w,h,maxColors,plan.dither),draw=compositor(source);
  rc.imageSmoothingEnabled=true;rc.imageSmoothingQuality=plan.edit.smooth?"high":"low";
  for(let n=0;n<plan.delays.length;n++){
    if(!alive())throw Error("Preview superseded");
    const canvas=await draw(n);
    if(plan.delays[n]){
      rc.fillStyle="#000";rc.fillRect(0,0,w,h);rc.drawImage(canvas,geo.x,geo.y,geo.sw,geo.sh,0,0,w,h);
      const data=rc.getImageData(0,0,w,h).data;
      adjust(data,w,h,plan.edit);
      if(wr.frame(data,plan.delays[n])>limit)return null;
    }
    notify("Converting "+w+" x "+h+": "+(n+1)+"/"+source.frames.length);
    if(n%4===0)await new Promise(r=>setTimeout(r,0));
  }
  return {gif:wr.finish(),w,h};
}
function choose(original,converted,budget){
  const options=[];
  if(original)options.push({blob:original,name:"GIF original"});
  if(converted)options.push({blob:converted.gif,name:"GIF delta"});
  const valid=options.filter(o=>o.blob.size<=Math.min(limit,budget)).sort((a,b)=>a.blob.size-b.blob.size);
  if(!valid.length)return null;
  return {...valid[0],options};
}
async function prepare(file,max,notify,crop=null,source=null,budget=limit,maxColors=256,edit={},alive=()=>true){
  if(![16,32,64,128,256].includes(maxColors))throw Error("Invalid palette size");
  if(![240,216,200,160,120].includes(max))throw Error("Invalid output size");
  budget=Math.min(limit,budget);
  if(!(budget>0))throw Error("No free storage");
  const src=source||await readSource(file);
  const plan=timeline(src.frames,edit);plan.dither=!!edit.dither;plan.edit=edit;
  if(edit.smooth||edit.brightness||edit.contrast||edit.saturation||edit.warmth||edit.hue)plan.edited=true;
  const original=!plan.dither&&!plan.edited&&maxColors===256&&src.kind==="gif"&&!crop&&src.width<=max&&src.height<=max&&src.frames.every(f=>f.dispose<=2)?file:null;
  const converted=await convert(src,max,notify,crop,maxColors,plan,alive);
  const best=choose(original,converted,budget);
  if(!best)throw Error("Not enough space. Trim frames, lower FPS or reduce colors.");
  const geo=best.blob===original?{w:src.width,h:src.height}:outputGeometry(src,max,crop);
  return {...best,...geo,count:plan.count,duration:best.blob===original?src.frames.reduce((a,f)=>a+f.delay,0):plan.duration};
}
async function fit(...args){return (await prepare(...args)).blob;}
async function uploadParts(url,blob,filename,notify){
  const id=Array.from(crypto.getRandomValues(new Uint8Array(8)),v=>v.toString(16).padStart(2,"0")).join("");
  for(let offset=0;offset<blob.size;offset+=16384){
    const end=Math.min(blob.size,offset+16384),last=end===blob.size;
    const data=new FormData();data.append("gif",blob.slice(offset,end),filename);
    const path=url+"&id="+id+"&offset="+offset+"&total="+blob.size;
    for(let attempt=0;attempt<2;attempt++){
      notify(Math.floor(offset*100/blob.size)+"% confirmed. "+(attempt?"Retrying...":last?"Sending final part and checking file...":"Sending..."));
      const abort=new AbortController(),timer=setTimeout(()=>abort.abort(),last?30000:18000);
      let response,answer;
      try{
        response=await fetch(path,{method:"POST",body:data,signal:abort.signal,redirect:"error"});
        answer=await response.text();
      }catch(e){
        if(!attempt)continue;
        throw Error("No reply after "+offset+" confirmed bytes. Check album before retrying.");
      }finally{clearTimeout(timer);}
      if(!response.ok)throw Error(answer||"HTTP "+response.status);
      if(answer!==(last?"saved ":"received ")+end)throw Error("Unexpected confirmation. Check album.");
      break;
    }
  }
}
return {adjust,player,timeline,uploadParts,prepare,choose,fit,reader,decode,encode,writer,webpReader,webpFrameBlob,readSource,cropRect,outputGeometry};
})();
if(typeof document!=="undefined")window.AAPGif.setupEditor=function(form){
  const $=id=>document.getElementById(id);
  const input=form.elements.gif,mode=form.elements.framing,dither=$("gifDither"),preview=$("gifPreview"),stage=$("gifStage"),image=$("gifImage"),
    box=$("gifCropBox"),handle=$("gifCropHandle"),controls=$("gifCropControls"),size=$("gifCropSize"),x=$("gifCropX"),y=$("gifCropY"),
    info=$("gifInfo"),progress=$("uploadProgress"),button=$("gifUploadButton"),slot=$("uploadSlot");
  let source=null,file=null,crop=null,original=null,encoded=null,revision=0,drag=null,busy=false;
  button.disabled=true;
  function revoke(){original?.close();encoded?.close();original=encoded=null;result.hidden=true;image.hidden=true;summary.textContent="";}
  const result=$("gifResult"),summary=$("gifSummary"),start=$("gifStart"),end=$("gifEnd"),fps=$("gifFps"),speed=$("gifSpeed");
  let timer,generation=0,plan=null,held=null,comparing=false;
  const smooth=$("gifSmooth"),grade=$("grade"),still=document.createElement("canvas"),sliders={};
  still.width=still.height=160;still.hidden=true;still.className="still";$("gradeSliders").before(still);
  const fields=[["brightness","Brightness",80],["contrast","Contrast",80],["saturation","Saturation",100],["warmth","Warmth",100],["hue","Hue",180]];
  function corrections(){
    const edit={smooth:smooth.checked};
    for(const [key] of fields)edit[key]=+sliders[key].value;
    return edit;
  }
  function sample(){
    if(!grade.open||!source||image.hidden)return;
    const c=still.getContext("2d",{willReadFrequently:true}),g=AAPGif.outputGeometry(source,160,mode.value==="crop"?crop:null);
    still.hidden=false;c.fillStyle="#000";c.fillRect(0,0,160,160);
    c.drawImage(image,g.x,g.y,g.sw,g.sh,(160-g.w)/2,(160-g.h)/2,g.w,g.h);
    if(!comparing){
      const frame=c.getImageData(0,0,160,160);
      AAPGif.adjust(frame.data,160,160,corrections());c.putImageData(frame,0,0);
    }
  }
  for(const [key,name,max] of fields){
    const label=document.createElement("label"),out=document.createElement("output"),slider=document.createElement("input");
    slider.type="range";slider.min=-max;slider.max=max;slider.value=0;sliders[key]=slider;
    label.append(name,out,slider);$("gradeSliders").append(label);
    slider.oninput=()=>{out.value=slider.value+(key==="hue"?"°":"");schedule()};
    out.value="0";
  }
  grade.addEventListener("toggle",sample);
  $("resetGrade").onclick=()=>{for(const slider of Object.values(sliders)){slider.value=0;slider.previousElementSibling.value="0";}schedule()};
  const compare=$("compare");
  compare.onpointerdown=e=>{compare.setPointerCapture(e.pointerId);comparing=true;original?.pause();sample()};
  compare.onlostpointercapture=()=>{comparing=false;sample();if(held===null&&plan)original?.resume()};
  function hold(e){
    if(!source||busy||held!==null)return;
    held=e.pointerId;original?.pause();encoded?.pause();sample();
  }
  function release(e){
    if(held!==e.pointerId)return;
    held=null;
    if(!plan)schedule();else{original?.resume();encoded?.resume();}
  }
  for(const slider of [size,x,y,$("trimLeft"),$("trimRight"),...Object.values(sliders)]){
    slider.addEventListener("pointerdown",hold);
    slider.addEventListener("lostpointercapture",release);
  }
  for(const evt of ["pointerup","pointercancel"])window.addEventListener(evt,release);
  window.addEventListener("blur",()=>{if(held!==null)release({pointerId:held})});
  const kb=b=>(b/1024).toFixed(1)+" KiB";
  function invalidate(){
    clearTimeout(timer);generation++;plan=null;button.disabled=true;
    encoded?.pause();summary.textContent="";
  }
  function schedule(){
    invalidate();if(!file||!source||busy)return;
    sample();
    if(held!==null){progress.textContent="Paused";return;}
    const token=generation,alive=()=>generation===token;
    progress.textContent="Calculating…";
    timer=setTimeout(async()=>{
      try{
        const budget=Number(form.dataset.budget);
        const edit={...corrections(),start:+start.value,end:+end.value,fps:+fps.value,dither:dither.checked,speed:+speed.value};
        const ready=await AAPGif.prepare(file,240,m=>{if(alive())progress.textContent=m},
          mode.value==="crop"?{...crop}:null,source,budget,+$("gifColors").value,edit,alive);
        if(!alive())return;
        const parsed=AAPGif.reader(await ready.blob.arrayBuffer());
        if(!alive())return;
        plan=ready;encoded?.close();encoded=AAPGif.player(parsed,result,e=>progress.textContent=e.message);
        if(held===null){encoded.resume();if(!comparing)original?.resume();}
        const block=Number(form.dataset.block)||4096;
        const left=Math.max(0,budget-Math.ceil(plan.blob.size/block)*block);
        summary.textContent=plan.w+" × "+plan.h+" · "+plan.count+" frames · "+(plan.duration/1000).toFixed(2)+" s · "+
          (1000*plan.count/plan.duration).toFixed(1)+" fps · "+kb(plan.blob.size)+" · ~"+kb(left)+" available after upload";
        button.disabled=false;progress.textContent="";
      }catch(e){if(alive()){progress.textContent=e.message;if(held===null)original?.resume();}}
    },280);
  }
  const trim=$("gifTrim"),rail=$("trimRail"),left=$("trimLeft"),right=$("trimRight");
  function syncRange(field,commit=false){
    if(!source||busy)return;
    const count=source.frames.length;
    const low=field===start||field===left;
    if(!commit&&!field.value){invalidate();return;}
    const v=field.value?Math.round(+field.value):+(low?left:right).value;
    if(low)start.value=Math.max(1,Math.min(+right.value-1,v));
    else end.value=Math.min(count,Math.max(+left.value+1,v));
    left.value=start.value;right.value=end.value;
    const span=Math.max(1,count-2);
    rail.style.setProperty("--lo","calc((100% - 26px) * "+((+left.value-1)/span)+")");
    rail.style.setProperty("--hi","calc(26px + (100% - 26px) * "+((+right.value-2)/span)+")");
    schedule();
  }
  for(const field of [left,right])field.addEventListener("input",()=>syncRange(field));
  for(const field of [start,end]){
    field.addEventListener("input",()=>{
      if(field.validity.valid&&+start.value<+end.value)syncRange(field);
      else invalidate();
    });
    field.addEventListener("change",()=>syncRange(field,true));
  }
  for(const field of [fps,speed,dither,smooth,$("gifColors")])field.addEventListener("input",schedule);
  function redraw(){
    if(!source)return;
    schedule();crop=AAPGif.cropRect(source,crop);
    const active=mode.value==="crop";
    box.hidden=controls.hidden=!active;
    size.max=Math.min(source.width,source.height);size.value=crop.size;
    x.max=source.width-crop.size;x.value=crop.x;
    y.max=source.height-crop.size;y.value=crop.y;
    Object.assign(box.style,{left:100*crop.x/source.width+"%",top:100*crop.y/source.height+"%",
      width:100*crop.size/source.width+"%",height:100*crop.size/source.height+"%"});
    const g=AAPGif.outputGeometry(source,240,active?crop:null);
    info.textContent=source.width+" x "+source.height+" / "+source.frames.length+" frames / "+(active?"Crop "+crop.size+" x "+crop.size+" at "+crop.x+", "+crop.y+" / ":"Output ")+g.w+" x "+g.h;
  }
  input.addEventListener("change",async()=>{
    held=null;still.hidden=true;invalidate();const token=++revision;source=null;file=null;crop=null;drag=null;trim.hidden=preview.hidden=true;button.disabled=true;revoke();info.textContent="";progress.textContent="";
    const chosen=input.files[0];if(!chosen)return;
    progress.textContent="Checking animation...";
    try{
      const parsed=await AAPGif.readSource(chosen);if(token!==revision)return;
      file=chosen;source=parsed;const side=Math.min(source.width,source.height);
      crop={x:Math.floor((source.width-side)/2),y:Math.floor((source.height-side)/2),size:side};
      stage.style.width=Math.min(540,320*source.width/source.height)+"px";
      original=AAPGif.player(source,image,e=>progress.textContent=e.message);original.resume();preview.hidden=false;trim.hidden=false;
      left.max=start.max=source.frames.length-1;right.max=end.max=source.frames.length;
      left.value=start.value=1;right.value=end.value=end.max;
      rail.hidden=source.frames.length===2;syncRange(left);redraw();
    }catch(e){if(token===revision)progress.textContent=e.message;}
  });
  for(const radio of mode)radio.addEventListener("change",redraw);
  size.addEventListener("input",()=>{
    if(!source||busy)return;
    const side=Number(size.value);crop={size:side,x:crop.x+(crop.size-side)/2,y:crop.y+(crop.size-side)/2};redraw();
  });
  x.addEventListener("input",()=>{if(source&&!busy){crop.x=Number(x.value);redraw();}});
  y.addEventListener("input",()=>{if(source&&!busy){crop.y=Number(y.value);redraw();}});
  $("gifResetCrop").addEventListener("click",()=>{
    if(!source||busy)return;const s=Math.min(source.width,source.height);crop={size:s,x:(source.width-s)/2,y:(source.height-s)/2};redraw();
  });
  box.addEventListener("pointerdown",e=>{
    if(!source||busy||mode.value!=="crop")return;
    const r=stage.getBoundingClientRect();if(!r.width||!r.height)return;
    hold(e);drag={id:e.pointerId,x:e.clientX,y:e.clientY,c:{...crop},resize:e.target===handle,sx:source.width/r.width,sy:source.height/r.height};
    box.setPointerCapture(e.pointerId);e.preventDefault();
  });
  box.addEventListener("pointermove",e=>{
    if(!drag||drag.id!==e.pointerId)return;const dx=(e.clientX-drag.x)*drag.sx,dy=(e.clientY-drag.y)*drag.sy;
    if(drag.resize){
      const side=Math.max(1,Math.min(source.width-drag.c.x,source.height-drag.c.y,drag.c.size+(dx+dy)/2));
      crop={...drag.c,size:side};
    }else crop={...drag.c,x:drag.c.x+dx,y:drag.c.y+dy};
    redraw();
  });
  for(const event of ["pointerup","pointercancel","lostpointercapture"])box.addEventListener(event,e=>{drag=null;release(e)});
  form.addEventListener("submit",async e=>{
    e.preventDefault();if(busy||!plan)return;
    busy=true;const targetSlot=slot.value,blob=plan.blob;
    const fields=Array.from(form.elements);fields.forEach(el=>el.disabled=true);
    try{
      progress.textContent="Uploading "+kb(blob.size)+"…";
      await AAPGif.uploadParts(form.action+"&slot="+encodeURIComponent(targetSlot),blob,"animation.gif",msg=>progress.textContent=msg);
      progress.textContent="100% saved in slot "+targetSlot+" ("+kb(blob.size)+"). ";
      const link=document.createElement("a");link.href="/album";link.textContent="Refresh album";progress.appendChild(link);
    }catch(err){progress.textContent=err.message;busy=false;fields.forEach(el=>el.disabled=false);}
  });
  window.addEventListener("pagehide",e=>{if(!e.persisted){invalidate();revoke();}});
};
)AAPJS";
