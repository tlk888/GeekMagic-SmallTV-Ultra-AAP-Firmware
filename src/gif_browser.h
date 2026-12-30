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
// AAP2: display-order palette, changed rectangles and runs. The decoder
// only needs the preceding line, not a framebuffer or LZW dictionary.
function packRuns(pixels,width,bits=8){
  const out=[];
  function token(op,n){
    if(n<64)out.push(op+n-1);
    else out.push(op+63,n&255,n>>8);
  }
  let i=0,start=0;
  function flush(){
    if(i===start)return;
    if(Math.ceil((i-start)*bits/8)<i-start){
      token(192,i-start);
      let buf=0,n=0;
      for(let j=start;j<i;j++){
        buf|=pixels[j]<<n;n+=bits;
        if(n>=8){out.push(buf&255);buf>>>=8;n-=8;}
      }
      if(n)out.push(buf);
      return;
    }
    token(0,i-start);
    for(let j=start;j<i;j++)out.push(pixels[j]);
  }
  while(i<pixels.length){
    let repeat=1,above=0;
    while(i+repeat<pixels.length&&pixels[i+repeat]===pixels[i])repeat++;
    if(repeat<4&&i>=width)
      while(i+above<pixels.length&&pixels[i+above]===pixels[i+above-width])above++;
    if(repeat>=4||above>=3){
      flush();
      if(above>repeat){token(128,above);i+=above;}
      else {token(64,repeat);out.push(pixels[i]);i+=repeat;}
      start=i;
    }else i++;
  }
  flush();return new Uint8Array(out);
}
function packedWriter(w,h){
  const chunks=[new Uint8Array([65,65,80,50,w,h])];
  let length=6,previous=null;
  function add(data){chunks.push(data);length+=data.length;}
  return {
    frame(x,y,width,height,delay,pal,count,pixels){
      if(length>limit)return length;
      const index=new Map(),table=[],ids=new Uint8Array(count);
      for(let i=0;i<count;i++){
        const rgb=((pal[3*i]&248)<<8)|((pal[3*i+1]&252)<<3)|(pal[3*i+2]>>3);
        if(!index.has(rgb)){index.set(rgb,index.size);table.push(rgb>>8,rgb&255);}
        ids[i]=index.get(rgb);
      }
      count=index.size;
      const bits=Math.max(1,Math.ceil(Math.log2(count)));
      const reuse=previous&&previous.size<=(1<<bits)&&Array.from(index.keys()).every(c=>previous.has(c));
      const remap=reuse?Uint8Array.from(index.keys(),c=>previous.get(c)):null;
      const mapped=pixels.map(i=>reuse?remap[ids[i]]:ids[i]);
      const n=reuse?0:count,ms=Math.max(20,Math.min(60000,Math.round(delay)));
      add(new Uint8Array([ms&255,ms>>8,x,y,width,height,n&255,n>>8]));
      if(!reuse){add(new Uint8Array(table));previous=index;}
      add(packRuns(mapped,width,bits));return length;
    },
    finish(){return new Blob([...chunks,new Uint8Array(2)],{type:"application/x-aap"});}
  };
}
function writer(w,h,packed=null,maxColors=256){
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
    const packedSize=packed?packed.frame(left,top,fw,fh,delay,compact,count,pixels):Infinity;
    if(length>limit)return packedSize;
    const minBits=Math.max(2,Math.ceil(Math.log2(count))),data=encode(pixels,minBits);
    add([0x21,0xf9,4,4,...word(Math.min(6000,Math.max(2,Math.round(delay/10)))),0,0]);
    add([0x2c,...word(left),...word(top),...word(fw),...word(fh),128|(minBits-1)]);add(compact.subarray(0,3*(1<<minBits)));add([minBits]);
    for(let i=0;i<data.length;i+=255){const b=data.subarray(i,i+255);add([b.length]);add(b);}add([0]);return Math.min(length,packedSize);
  },finish(){add([0x3b]);return new Blob(parts,{type:"image/gif"});}};
}
async function convert(source,max,notify,crop,maxColors){
  const geo=outputGeometry(source,max,crop),{w,h}=geo;
  const canvas=document.createElement("canvas");canvas.width=source.width;canvas.height=source.height;
  const ctx=canvas.getContext("2d",{willReadFrequently:true});
  const tile=document.createElement("canvas"),tc=tile.getContext("2d");
  const resized=document.createElement("canvas");resized.width=w;resized.height=h;const rc=resized.getContext("2d",{willReadFrequently:true});
  const packed=packedWriter(w,h),wr=writer(w,h,packed,maxColors),first=source.frames[0];let prev=null,saved=null;
  function clear(x,y,w,h,transparent){
    ctx.clearRect(x,y,w,h);
    if(!transparent&&source.global&&source.bg*3+2<source.global.length){const p=source.bg*3;ctx.fillStyle="rgb("+source.global[p]+","+source.global[p+1]+","+source.global[p+2]+")";ctx.fillRect(x,y,w,h);}
  }
  function webpBackground(x,y,w,h){
    const [r,g,b,a]=source.background;ctx.clearRect(x,y,w,h);
    if(a){ctx.fillStyle="rgba("+r+","+g+","+b+","+(a/255)+")";ctx.fillRect(x,y,w,h);}
  }
  if(source.kind==="webp")webpBackground(0,0,source.width,source.height);
  else clear(0,0,source.width,source.height,first.transparent>=0);
  for(let n=0;n<source.frames.length;n++){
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
    rc.fillStyle="#000";rc.fillRect(0,0,w,h);rc.drawImage(canvas,geo.x,geo.y,geo.sw,geo.sh,0,0,w,h);
    if(wr.frame(rc.getImageData(0,0,w,h).data,f.delay)>limit)return null;
    prev=f;notify("Converting "+w+" x "+h+": "+(n+1)+"/"+source.frames.length);
    if(n%4===0)await new Promise(r=>setTimeout(r,0));
  }
  return {gif:wr.finish(),packed:packed.finish(),w,h};
}
function choose(original,converted,budget,fast=false){
  const options=[];
  if(original)options.push({blob:original,name:"GIF original"});
  if(converted)options.push({blob:converted.gif,name:"GIF delta"},{blob:converted.packed,name:"AAP"});
  const valid=options.filter(o=>o.blob.size<=Math.min(limit,budget)).sort((a,b)=>a.blob.size-b.blob.size);
  if(!valid.length)return null;
  if(fast==="gif"){const g=valid.find(o=>o.name!=="AAP");return g?{...g,options}:null;}
  if(fast==="force"){const aap=valid.find(o=>o.name==="AAP");return aap?{...aap,options}:null;}
  const best=valid[0];
  const quick=valid.find(o=>o.name==="AAP"&&o.blob.size<=best.blob.size*((fast===true||fast==="prefer")?1.10:1));
  return {...(quick||best),options};
}
async function prepare(file,max,notify,crop=null,source=null,fast=false,budget=limit,maxColors=256){
  if(![16,32,64,128,256].includes(maxColors))throw Error("Invalid palette size");
  if(![240,216,200,160,120].includes(max))throw Error("Invalid output size");
  budget=Math.min(limit,budget);
  if(!(budget>0))throw Error("No free storage");
  const src=source||await readSource(file);
  const original=maxColors===256&&src.kind==="gif"&&!crop&&src.width<=max&&src.height<=max&&src.frames.every(f=>f.dispose<=2)?file:null;
  for(const size of [...new Set([max,Math.min(max,216),Math.min(max,200),Math.min(max,160),Math.min(max,120),Math.min(max,96)])]){
    const converted=await convert(src,size,notify,crop,maxColors);
    const best=choose(size===max?original:null,converted,budget,fast);
    if(best)return {...best,...outputGeometry(src,size,crop)};
  }
  throw Error("Animation exceeds the limit. Increase the file budget or choose a shorter animation.");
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
return {uploadParts,prepare,choose,packedWriter,packRuns,fit,reader,decode,encode,writer,webpReader,webpFrameBlob,readSource,cropRect,outputGeometry};
})();
if(typeof document!=="undefined")window.AAPGif.setupEditor=function(form){
  const $=id=>document.getElementById(id);
  const input=form.elements.gif,mode=$("gifMode"),max=$("gifMax"),preview=$("gifPreview"),stage=$("gifStage"),image=$("gifImage"),
    box=$("gifCropBox"),handle=$("gifCropHandle"),controls=$("gifCropControls"),size=$("gifCropSize"),x=$("gifCropX"),y=$("gifCropY"),
    info=$("gifInfo"),progress=$("uploadProgress"),button=$("gifUploadButton"),slot=$("uploadSlot");
  let source=null,file=null,crop=null,url=null,revision=0,drag=null,busy=false;
  button.disabled=true;
  function revoke(){if(url){URL.revokeObjectURL(url);url=null;}image.removeAttribute("src");}
  function redraw(){
    if(!source)return;
    crop=AAPGif.cropRect(source,crop);
    const active=mode.value==="crop";
    box.hidden=controls.hidden=!active;
    size.max=Math.min(source.width,source.height);size.value=crop.size;
    x.max=source.width-crop.size;x.value=crop.x;
    y.max=source.height-crop.size;y.value=crop.y;
    Object.assign(box.style,{left:100*crop.x/source.width+"%",top:100*crop.y/source.height+"%",
      width:100*crop.size/source.width+"%",height:100*crop.size/source.height+"%"});
    const g=AAPGif.outputGeometry(source,Number(max.value),active?crop:null);
    info.textContent=source.width+" x "+source.height+" / "+source.frames.length+" frames / "+(active?"Crop "+crop.size+" x "+crop.size+" at "+crop.x+", "+crop.y+" / ":"Output ")+g.w+" x "+g.h;
  }
  input.addEventListener("change",async()=>{
    const token=++revision;source=null;file=null;crop=null;drag=null;preview.hidden=true;button.disabled=true;revoke();info.textContent="";progress.textContent="";
    const chosen=input.files[0];if(!chosen)return;
    progress.textContent="Checking animation...";
    try{
      const parsed=await AAPGif.readSource(chosen);if(token!==revision)return;
      file=chosen;source=parsed;const side=Math.min(source.width,source.height);
      crop={x:Math.floor((source.width-side)/2),y:Math.floor((source.height-side)/2),size:side};
      stage.style.width=Math.min(540,320*source.width/source.height)+"px";
      url=URL.createObjectURL(file);image.src=url;preview.hidden=false;redraw();button.disabled=false;progress.textContent="";
    }catch(e){if(token===revision)progress.textContent=e.message;}
  });
  mode.addEventListener("change",redraw);max.addEventListener("change",redraw);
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
    drag={id:e.pointerId,x:e.clientX,y:e.clientY,c:{...crop},resize:e.target===handle,sx:source.width/r.width,sy:source.height/r.height};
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
  for(const event of ["pointerup","pointercancel","lostpointercapture"])box.addEventListener(event,()=>drag=null);
  form.addEventListener("submit",async e=>{
    e.preventDefault();if(busy||!source||!file)return;busy=true;
    const selected=mode.value==="crop"?{...crop}:null,target=Number(max.value),targetSlot=slot.value;
    const optimize=$("gifOptimize").value;
    const fields=[input,mode,max,slot,size,x,y,button,$("gifResetCrop"),$("gifOptimize"),$("gifBudget"),$("gifColors")];fields.forEach(el=>el.disabled=true);
    try{
      progress.textContent="Preparing animation...";
      const budget=Number(form.dataset.budget);
      const plan=await AAPGif.prepare(file,target,msg=>progress.textContent=msg,selected,source,optimize,Math.min(budget,Number($("gifBudget").value)*1024),Number($("gifColors").value));
      const {blob,name,w,h}=plan;
      const kb=b=>(b/1024).toFixed(1)+" KiB";
      const summary=plan.options.map(o=>o.name+" "+(o.blob.size>800*1024?">800 KiB":kb(o.blob.size))).join(" / ");
      progress.textContent=summary;
      if(!confirm(summary+"\n\nUpload "+name+" "+w+"x"+h+" ("+kb(blob.size)+") to slot "+targetSlot+"?\nEstimated free budget afterwards: "+kb(budget-blob.size)))throw Error("Cancelled. "+summary);
      progress.textContent="Uploading "+name+" "+kb(blob.size)+"...";
      await AAPGif.uploadParts(form.action+"&slot="+encodeURIComponent(targetSlot),blob,name==="AAP"?"animation.aap":"animation.gif",msg=>progress.textContent=msg);
      progress.textContent="100% saved in slot "+targetSlot+" ("+kb(blob.size)+"). ";
      const link=document.createElement("a");link.href="/album";link.textContent="Refresh album";progress.appendChild(link);
    }catch(err){progress.textContent=err.message;busy=false;fields.forEach(el=>el.disabled=false);}
  });
  window.addEventListener("pagehide",revoke,{once:true});
};
)AAPJS";
