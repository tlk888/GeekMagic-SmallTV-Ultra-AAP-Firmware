// Only manual export/removal of obsolete files. Never play or overwrite them.
String legacyPath(unsigned i){return String("/aap-gif-")+i+".aap";}
void redirectAlbum(){server.sendHeader("Location","/album");server.send(303,"text/plain","Saved");}
bool albumAuth(){if(!auth())return false;noCache();if(server.arg("csrf")!=csrfToken){server.send(403,"text/plain","Session expired");return false;}return true;}
void albumPage(){
  if(!auth())return;
  noCache();
  // Snapshot metadata once so both passes see identical storage contents.
  FSInfo info{};
  const bool haveInfo=fsReady&&LittleFS.info(info);
  const uint32_t budget=haveInfo&&info.totalBytes>info.usedBytes+aap_gif::RESERVE
      ?uint32_t(info.totalBytes-info.usedBytes-aap_gif::RESERVE):0;
  uint16_t legacy=0;
  size_t sizes[aap_gif::SLOTS+1]={};
  bool present[aap_gif::SLOTS+1]={};
  if(fsReady)for(unsigned i=1;i<=aap_gif::SLOTS;++i){
    if(LittleFS.exists(legacyPath(i)))legacy|=1u<<(i-1);
    if(!aap_gif::exists(i))continue;
    const String filename=aap_gif::path(i);
    File f=LittleFS.open(filename,"r");
    if(!f){server.send(503,"text/plain","Storage busy");return;}
    present[i]=true;sizes[i]=f.size();f.close();
  }
  webPage.render([&](WebPage& p){
  p+=F(AAP_HEAD "<title>AAP GIF album</title>"
    "<style>body{font:17px system-ui;max-width:620px;margin:auto;padding:18px;background:#eef4fa;color:#18334e}*{box-sizing:border-box}a{color:#125eaf}form,section{background:#ffffff;padding:14px;border-radius:12px;margin:12px 0}button,input,select{font:inherit;min-height:48px;width:100%;margin:8px 0;padding:9px;border-radius:8px;color:#18334e;background:#f7faff;border:1px solid #c6d6e6}button{background:#125eaf;color:#fff;font-weight:650}label{display:block;margin:10px 0}input[type=checkbox]{width:24px;min-height:24px;margin:10px;vertical-align:middle}small{color:#48617a}[hidden]{display:none!important}#gifPreview{margin:12px 0;text-align:center}#gifStage{position:relative;display:inline-block;max-width:100%;overflow:hidden;vertical-align:middle;background:#000}#gifImage{display:block;width:100%;height:auto}#gifCropBox{position:absolute;border:3px solid #fffffff7;box-shadow:0 0 0 1000px #ffffffe8;cursor:move;touch-action:none}#gifCropHandle{position:absolute;right:0;bottom:0;width:28px;height:28px;background:#fff;border:1px solid #444;cursor:nwse-resize;touch-action:none}#gifCropControls{text-align:left}input[type=range]{padding:0;accent-color:#125eaf}button:disabled{opacity:.5}</style>"
    "<h1>GIF album</h1><a href='/'>Display settings</a><h2>Playlist</h2>");
  if(!fsReady){
    p+=F("<p>Storage unavailable</p><a href='/settings#storage'>Album storage</a>");
  }else{
    if(haveInfo){p+=F("<p>Storage: ");p+=String(info.usedBytes/1024);p+=F(" / ");p+=String(info.totalBytes/1024);p+=F(" KiB used &middot; ");p+=String(budget/1024);p+=F(" KiB available after reserve</p>");}
    if(legacy){
      p+=F("<details><summary>Old files (not playable)</summary>");
      for(unsigned i=1;i<=aap_gif::SLOTS;++i)if(legacy&(1u<<(i-1))){
        p+=F("<a href='/album/file?legacy=1&amp;slot=");p+=String(i);p+=F("'>Download old file ");p+=String(i);
        p+=F("</a><form method='post' action='/album/delete' onsubmit='return confirm(&quot;Permanently remove this old file?&quot;)'><input type='hidden' name='legacy' value='1'><input type='hidden' name='slot' value='");
        p+=String(i);p+=F("'><input type='hidden' name='csrf' value='");p+=csrfToken;p+=F("'><button>Remove old file ");p+=String(i);p+=F("</button></form>");
      }
      p+=F("</details>");
    }
    bool freeSlot=false;
    p+=F("<form action='/album/settings' method='post'><button type='submit' hidden>Save playlist</button><input type='hidden' name='csrf' value='");p+=csrfToken;
    p+=F("'><label>GIF selection<select name='slot'><option value='0'>Playlist (slot order)</option>");
    for(unsigned i=1;i<=aap_gif::SLOTS;++i)if(present[i]){
      p+=F("<option value='");p+=String(i);p+="'";if(albumConfig.slot==i)p+=F(" selected");
      p+=F(">Slot ");p+=String(i);p+=F("</option>");
    }
    p+=F("</select></label><p>Seconds per GIF (5–120)</p>");
    for(unsigned i=1;i<=aap_gif::SLOTS;++i){
      if(!present[i]){freeSlot=true;continue;}
      p+=F("<div class='duration'><a href='/album/file?slot=");p+=String(i);p+=F("'>Slot ");p+=String(i);
      p+=F("<br><small>");p+=String(sizes[i]/1024.0,1);p+=F(" KiB</small></a><input type='number' required min='5' max='120' aria-label='Slot ");
      p+=String(i);p+=F("' name='g");p+=String(i);p+=F("' value='");p+=String(gifSeconds(i));
      p+=F("'><button class='danger' name='remove' value='");p+=String(i);p+=F("' formaction='/album/delete' formnovalidate>Delete</button></div>");
    }
    p+=F("<button type='submit'>Save playlist</button></form>");
    if(freeSlot){
      p+=F("<form id='upload' data-block='");p+=String(haveInfo?info.blockSize:4096);p+=F("' data-budget='");p+=String(budget);p+=F("' method='post' enctype='multipart/form-data' action='/album/upload?csrf=");p+=csrfToken;
      p+=F("'><label>Free slot <select id='uploadSlot'>");
      for(unsigned i=1;i<=aap_gif::SLOTS;++i)if(!present[i]){p+=F("<option value='");p+=String(i);p+=F("'>");p+=String(i);p+=F("</option>");}
      p+=F("</select></label><label>Animated GIF or WebP <input type='file' name='gif' accept='.gif,.webp,image/gif,image/webp' required></label>"
        "<fieldset class='framing'><legend>Framing</legend>"
        "<label><input type='radio' name='framing' value='crop' checked>Crop selected square</label>"
        "<label><input type='radio' name='framing' value='fit'>Fit whole image</label></fieldset>"
        "<label><input type='checkbox' id='gifDither'>Dithering</label>"
        "<label>Colors per frame <select id='gifColors'><option value='256'>256 (default)</option><option>128</option><option>64</option><option>32</option><option>16</option></select></label>"
        "<div class='pair'><label>FPS limit<select id='gifFps'><option value='0'>Original</option><option>30</option><option>25</option><option>20</option><option>15</option><option>12</option><option>10</option><option>8</option><option>5</option></select></label>"
        "<label>Speed<select id='gifSpeed'><option value='0.5'>0.5x</option><option value='0.75'>0.75x</option><option value='1' selected>1x</option><option value='1.25'>1.25x</option><option value='1.5'>1.5x</option><option value='2'>2x</option></select></label></div>"
        "<div id='gifPreview' hidden><div id='gifStage'><canvas id='gifImage' aria-label='Animation preview'></canvas><div id='gifCropBox' hidden><span id='gifCropHandle' aria-hidden='true'></span></div></div>"
        "<div id='gifCropControls' hidden><small>Drag the square or its lower-right corner. Sliders adjust the same crop.</small>"
        "<label>Square size <input id='gifCropSize' type='range' min='1' step='1'></label>"
        "<label>Horizontal position <input id='gifCropX' type='range' min='0' step='1'></label>"
        "<label>Vertical position <input id='gifCropY' type='range' min='0' step='1'></label>"
        "<button id='gifResetCrop' type='button'>Reset crop</button></div><p id='gifInfo'></p></div>"
        "<div id='gifTrim' hidden><div class='pair'><label>First frame<input type='number' id='gifStart' min='1' required></label>"
        "<label>Last frame<input type='number' id='gifEnd' min='2' required></label></div>"
        "<div id='trimRail'><input type='range' id='trimLeft' min='1' aria-label='First frame'>"
        "<input type='range' id='trimRight' min='2' aria-label='Last frame'></div></div>"
        "<label><input id='gifSmooth' type='checkbox'>Smooth edges</label>"
        "<details id='grade'><summary>Color adjustments</summary>"
        "<div id='gradeSliders'></div><div class='pair'><button id='compare' type='button'>Hold original</button>"
        "<button id='resetGrade' type='button'>Reset colors</button></div></details>"
        "<canvas id='gifResult' aria-label='Encoded output' hidden></canvas><p id='gifSummary' aria-live='polite'></p>"
        "<small>GIF output. Up to 800 KiB each. Crop outputs 240 × 240. Dithering may increase file size.</small>"
        "<button id='gifUploadButton' disabled>Upload previewed GIF</button><p id='uploadProgress' aria-live='polite'></p></form>"
        "<script src='/album/gif.js?v=" AAP_GIF_HASH "'></script><script>AAPGif.setupEditor(document.getElementById('upload'));</script>");
    }else p+=F("<p>All 16 slots are occupied.</p>");
  }
  if(aap_face::english)p+=F("<i hidden id=langEN></i>");
  });
}
void carouselPage(){
  if(!auth())return;
  noCache();
  webPage.render([](WebPage& p){
    p+=F(AAP_HEAD "<title>AAP Carousel</title><h1>Carousel</h1><form action='/carousel' method='post'><input type='hidden' name='csrf' value='");p+=csrfToken;
    p+=F("'><p>Seconds per screen (5–120)</p>");
    const char* names[]={"Calendar clock","24-hour charts","5-day forecast","GIF album","Sun &amp; Moon"};
    for(unsigned i=0;i<CAROUSEL_COUNT;++i){
      p+=F("<div class='duration'><label><input type='checkbox' name='s");p+=String(i);p+=F("' value='1'");
      if(albumConfig.mask&(1u<<i))p+=F(" checked");
      p+='>';p+=names[i];p+=F("</label>");
      if(CAROUSEL_MODES[i]==MODE_GIF)p+=F("<a href='/album'>Album</a>");
      else{
        p+=F("<input type='number' required min='5' max='120' aria-label='");p+=names[i];
        p+=F("' name='t");p+=String(i);p+=F("' value='");p+=String(timings.screen[i]);p+=F("'>");
      }
      p+=F("</div>");
    }
    p+=F("<p>GIF playback follows the album selection and timings.</p><button>Save playback settings</button></form>");
    if(aap_face::english)p+=F("<i hidden id=langEN></i>");
  });
}
bool albumReceiving();
void discardAlbumUpload();
void initAlbum(){
  if(!albumAuth())return;
  uint8_t volume;
  if(server.arg("confirm")!="erase"||!parseNumber(server.arg("volume"),0,1,volume)){
    server.send(400,"text/plain","Confirm album erasure and capacity");return;
  }
  if(!normalStarted||albumReceiving()||Update.isRunning()||!validLayout()){
    server.send(409,"text/plain","Storage busy or incompatible flash layout");return;
  }
  resetSlides();discardAlbumUpload();
  if(!selectVolume(volume)){fsReady=false;server.send(500,"text/plain","Storage unavailable");return;}
  fsReady=false;
  if(!LittleFS.format()||!LittleFS.begin()){
    server.send(500,"text/plain","Filesystem format failed");return;
  }
  AlbumConfig c=albumConfig;c.slot=0;
  Timings t=timings;t.volume=volume;memset(t.gif,c.gifSeconds,sizeof t.gif);
  if(!savePlayback(c,t)){
    LittleFS.end();server.send(500,"text/plain","Cannot save storage layout");return;
  }
  fsReady=true;gifPaused=false;redirectAlbum();
}
void albumSettings(){
  if(!albumAuth())return;
  AlbumConfig c=albumConfig;Timings t=timings;
  if(!fsReady||!parseNumber(server.arg("slot"),0,aap_gif::SLOTS,c.slot)||(c.slot&&!aap_gif::exists(c.slot))){
    server.send(400,"text/plain","Invalid GIF selection");return;
  }
  for(unsigned i=1;i<=aap_gif::SLOTS;++i)if(aap_gif::exists(i)){
    if(!parseNumber(server.arg(String("g")+i),5,120,t.gif[i-1])){
      server.send(400,"text/plain","Check GIF durations or reload album");return;
    }
  }
  if(!savePlayback(c,t)){server.send(500,"text/plain","Cannot save playlist");return;}
  resetSlides();redirectAlbum();
}
void carouselSettings(){
  if(!albumAuth())return;
  AlbumConfig c=albumConfig;Timings t=timings;c.mask=0;
  for(unsigned i=0;i<CAROUSEL_COUNT;++i){
    if(server.arg(String("s")+i)=="1")c.mask|=1u<<i;
    if(CAROUSEL_MODES[i]!=MODE_GIF&&!parseNumber(server.arg(String("t")+i),5,120,t.screen[i])){
      server.send(400,"text/plain","Invalid screen duration");return;
    }
  }
  if(!c.mask){server.send(400,"text/plain","Select at least one carousel screen");return;}
  if(!savePlayback(c,t)){server.send(500,"text/plain","Cannot save playback settings");return;}
  resetSlides();server.sendHeader("Location","/carousel");server.send(303,"text/plain","Saved");
}
void deleteAlbum(){
  if(!albumAuth())return;
  uint8_t slot=0;
  const bool old=server.arg("legacy")=="1";
  if(!fsReady||!parseNumber(server.arg(old?"slot":"remove"),1,aap_gif::SLOTS,slot)||!(old?LittleFS.exists(legacyPath(slot)):aap_gif::exists(slot))){server.send(404,"text/plain","GIF not found");return;}
  resetSlides();
  if(old){if(LittleFS.remove(legacyPath(slot)))redirectAlbum();else server.send(500,"text/plain","Cannot remove old file");return;}
  if(!LittleFS.remove(aap_gif::path(slot))){server.send(500,"text/plain","Cannot delete GIF");return;}
  AlbumConfig c=albumConfig;if(c.slot==slot)c.slot=0;
  Timings t=timings;t.gif[slot-1]=c.gifSeconds;
  if(!savePlayback(c,t)){albumConfig.slot=c.slot;server.send(500,"text/plain","Deleted, but settings could not be saved");return;}
  redirectAlbum();
}
void viewGif(){
  if(!auth())return;
  noCache();uint8_t slot=0;
  const bool old=server.arg("legacy")=="1";
  if(!fsReady||!parseNumber(server.arg("slot"),1,aap_gif::SLOTS,slot)||!(old?LittleFS.exists(legacyPath(slot)):aap_gif::exists(slot))){server.send(404,"text/plain","GIF not found");return;}
  const String filename=old?legacyPath(slot):aap_gif::path(slot);
  File f=LittleFS.open(filename,"r");
  if(!f){server.send(404,"text/plain","Animation unavailable");return;}
  if(old)server.sendHeader("Content-Disposition","attachment; filename=animation.aap");
  server.streamFile(f,old?"application/octet-stream":"image/gif");f.close();
}
// One in-flight file. Each multipart POST contains at most 16 KiB.
// A duplicate POST after a lost response returns the same committed offset.
File uploadFile;
uint8_t uploadSlot=0;
uint32_t uploadBytes=0,uploadTotal=0,uploadAt=0,uploadPart=0,uploadWritten=0,uploadSeen=0;
String uploadId;
bool uploadOpen=false,uploadSaved=false,uploadDuplicate=false,uploadComplete=false;
const char* uploadError="Missing upload";
constexpr uint32_t ALBUM_CHUNK=16384;
void discardAlbumUpload(){
  uploadFile.close();
  if(fsReady&&uploadOpen)LittleFS.remove("/aap-upload.tmp");
  uploadOpen=false;uploadSaved=false;uploadId="";
}
bool albumReceiving(){
  if(uploadOpen&&millis()-uploadSeen>60000u)discardAlbumUpload();
  return uploadOpen;
}
bool albumNumber(const String& s,uint32_t& v){
  if(!s.length()||s.length()>6)return false;
  v=0;
  for(unsigned i=0;i<s.length();++i){
    if(s[i]<'0'||s[i]>'9')return false;
    v=v*10u+uint32_t(s[i]-'0');
  }
  return true;
}
void albumUpload(){
  HTTPUpload& u=server.upload();
  if(u.status==UPLOAD_FILE_START){
    uploadFile.close();uploadError="Unauthorized";uploadComplete=false;uploadDuplicate=false;uploadWritten=0;
    if(!server.authenticate(ADMIN,DEVICE_PASSWORD)||server.arg("csrf")!=csrfToken)return;
    uploadError="Invalid upload or stale editor. Reload album.";
    uint8_t slot=0;uint32_t offset=0,total=0;
    const String id=server.arg("id");
    if(!fsReady||id.length()!=16||!parseNumber(server.arg("slot"),1,aap_gif::SLOTS,slot)||
       !albumNumber(server.arg("offset"),offset)||!albumNumber(server.arg("total"),total)||
       total>aap_gif::MAX_FILE||offset>=total||offset%ALBUM_CHUNK)return;
    albumReceiving();
    uploadAt=offset;uploadPart=std::min(ALBUM_CHUNK,total-offset);
    if(id==uploadId&&slot==uploadSlot&&total==uploadTotal&&uploadBytes==offset+uploadPart&&
       (uploadOpen||(uploadSaved&&aap_gif::exists(slot)))){
      uploadDuplicate=true;uploadError=nullptr;uploadSeen=millis();return;
    }
    if(aap_gif::exists(slot)){uploadError="Slot already occupied. Reload album.";return;}
    if(!offset){
      if(uploadOpen){uploadError="Upload busy. Retry after 60 seconds.";return;}
      resetSlides();LittleFS.remove("/aap-upload.tmp");
      FSInfo info{};
      if(!LittleFS.info(info)||info.totalBytes<info.usedBytes+aap_gif::RESERVE+total){
        uploadError="Insufficient storage";return;
      }
      uploadId=id;uploadSlot=slot;uploadTotal=total;uploadBytes=0;uploadSaved=false;uploadOpen=true;
    }
    if(!uploadOpen||uploadId!=id||uploadSlot!=slot||uploadTotal!=total||uploadBytes!=offset)return;
    uploadFile=LittleFS.open("/aap-upload.tmp",offset?"a":"w");
    if(!uploadFile||uploadFile.size()!=offset){discardAlbumUpload();uploadError="Storage offset mismatch";return;}
    uploadSeen=millis();uploadError=nullptr;
  }else if(u.status==UPLOAD_FILE_WRITE){
    if(uploadError)return;
    if(u.currentSize>uploadPart-uploadWritten||(!uploadDuplicate&&uploadFile.write(u.buf,u.currentSize)!=u.currentSize)){
      if(!uploadDuplicate)discardAlbumUpload();
      uploadError="Chunk write failed";return;
    }
    uploadWritten+=u.currentSize;
  }else if(u.status==UPLOAD_FILE_END){
    if(uploadError)return;
    uploadFile.close();
    if(uploadWritten!=uploadPart){
      if(!uploadDuplicate)discardAlbumUpload();
      uploadError="Truncated chunk";return;
    }
    if(!uploadDuplicate){
      File f=LittleFS.open("/aap-upload.tmp","r");
      if(!f||f.size()!=uploadAt+uploadPart){f.close();discardAlbumUpload();uploadError="Stored length mismatch";return;}
      uploadBytes=uploadAt+uploadPart;
      if(uploadBytes==uploadTotal){
        const bool valid=aap_gif::validate(f);
        f.close();
        if(!valid)uploadError="Invalid animated GIF";
        else if(aap_gif::exists(uploadSlot)||!LittleFS.rename("/aap-upload.tmp",aap_gif::path(uploadSlot)))uploadError="Cannot save animation";
        if(uploadError){discardAlbumUpload();return;}
        uploadOpen=false;uploadSaved=true;resetSlides();
      }else f.close();
    }
    uploadSeen=millis();uploadComplete=true;
  }else if(u.status==UPLOAD_FILE_ABORTED){
    if(uploadFile)discardAlbumUpload();
    uploadError="Upload aborted";
  }
}
void albumUploadDone(){
  if(!albumAuth())return;
  if(uploadError||!uploadComplete){server.send(400,"text/plain",uploadError?uploadError:"Missing chunk");return;}
  uploadComplete=false;
  server.send(200,"text/plain",String(uploadSaved?"saved ":"received ")+String(uploadBytes));
}
