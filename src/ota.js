(()=>{
const form=document.getElementById("ota"),field=document.getElementById("fw"),bar=document.getElementById("otaBar"),status=document.getElementById("otaStatus");
let sending=false;
window.addEventListener("beforeunload",e=>{if(sending){e.preventDefault();e.returnValue=""}});
form.addEventListener("submit",e=>{
  e.preventDefault();
  if(sending)return;
  const file=field.files[0];
  if(!file||!(/\.bin(\.gz)?$/i).test(file.name)||file.size<4096){status.textContent="Choose a valid BIN or BIN.GZ file.";return}
  const data=new FormData(form),xhr=new XMLHttpRequest();
  sending=true;bar.hidden=false;bar.value=0;
  const controls=document.querySelectorAll("button,input");controls.forEach(b=>b.disabled=true);
  status.textContent="Sending firmware... Keep power connected.";
  function finish(msg,ok){
    sending=false;status.textContent=msg;
    if(!ok){controls.forEach(b=>b.disabled=false);bar.hidden=true}
    else bar.value=100;
  }
  xhr.upload.onprogress=evt=>{
    if(!evt.lengthComputable)return;
    const percent=Math.floor(100*evt.loaded/evt.total);
    bar.value=Math.min(99,percent);
    status.textContent=percent===100?"Transfer complete. Waiting for flash confirmation...":percent+"% sent - "+Math.floor(file.size*percent/102400)+" / "+Math.ceil(file.size/1024)+" KiB";
  };
  xhr.onload=()=>{
    if(xhr.status===200&&xhr.responseText.startsWith("Update Success:"))finish("100% - Firmware accepted. Rebooting... Check version after restart.",true);
    else finish("Update not confirmed - HTTP "+xhr.status+" "+xhr.responseText.slice(0,140),false);
  };
  xhr.onerror=xhr.ontimeout=xhr.onabort=()=>finish("Connection lost. Result unknown. Keep power connected and check the version before retrying.",false);
  try{xhr.open("POST","/update?size="+file.size);xhr.timeout=240000;xhr.send(data)}
  catch(e){finish(e.message,false)}
});
})();