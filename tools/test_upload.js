const assert=require("node:assert/strict"),fs=require("fs"),path=require("path");
global.window={};
if(!global.crypto)global.crypto=require("node:crypto").webcrypto;
eval(fs.readFileSync(path.join(__dirname,"../src/gif_browser.h"),"utf8").split('R"AAPJS(')[1].split(')AAPJS"')[0]);
const api=window.AAPGif;
(async()=>{
 const options={gif:{size:101},packed:{size:70}};
 assert.equal(api.choose(null,options,101,"gif").name,"GIF delta");
 assert.equal(api.choose(null,options,100,"gif"),null);
 assert.equal(api.choose({size:80},options,101,"gif").name,"GIF original");
 for(const size of [1,16384,16385,219.5*1024,800*1024]){
  const bytes=Buffer.alloc(size);for(let i=0;i<size;i++)bytes[i]=i%251;
  let received=0,id,requests=0;
  const lost=new Set([0,Math.floor((size-1)/16384)*16384]);
  global.fetch=async (url,req)=>{
   const q=new URL(url).searchParams;
   id??=q.get("id");assert.equal(q.get("id"),id);assert.equal(+q.get("total"),size);
   const start=+q.get("offset"),part=Buffer.from(await req.body.get("gif").arrayBuffer());
   const end=start+part.length;requests++;
   assert.deepEqual(part,bytes.subarray(start,start+16384));
   if(start===received)received=end;else assert.equal(end,received);
   if(lost.delete(start))throw Error("lost reply");
   return {ok:true,text:async()=>(received===size?"saved ":"received ")+received};
  };
  await api.uploadParts("http://test.invalid/upload?slot=1",new Blob([bytes]),"test.gif",()=>{});
  assert.equal(received,size);assert.equal(requests,Math.ceil(size/16384)+(size>16384?2:1));
 }
 const fail=()=>api.uploadParts("/upload?slot=1",new Blob(["x"]),"x.gif",()=>{});
 global.fetch=async()=>({ok:true,text:async()=>"received 1"});
 await assert.rejects(fail,/Unexpected/);
 global.fetch=async()=>({ok:false,text:async()=>"Invalid file"});
 await assert.rejects(fail,/Invalid file/);
 let tries=0;global.fetch=async()=>{tries++;throw Error("offline")};
 await assert.rejects(fail,/No reply/);assert.equal(tries,2);
 console.log("GIF selection, 1..819200 bytes, lost ACKs, duplicate parts, malformed and missing replies OK");
})().catch(err=>{console.error(err);process.exitCode=1;});
