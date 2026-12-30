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
  p+=F("<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'><title>AAP GIF album</title>"
    "<style>body{font:17px system-ui;max-width:620px;margin:auto;padding:18px;background:#10202a;color:#e8f4fa}*{box-sizing:border-box}a{color:#65dfd6}form,section{background:#19303d;padding:14px;border-radius:12px;margin:12px 0}button,input,select{font:inherit;min-height:48px;width:100%;margin:8px 0;padding:9px;border-radius:8px;color:#fff;background:#10202a;border:1px solid #456677}button{background:#65dfd6;color:#10202a;font-weight:650}label{display:block;margin:10px 0}input[type=checkbox]{width:24px;min-height:24px;margin:10px;vertical-align:middle}small{color:#b0c5d0}[hidden]{display:none!important}#gifPreview{margin:12px 0;text-align:center}#gifStage{position:relative;display:inline-block;max-width:100%;overflow:hidden;vertical-align:middle;background:#000}#gifImage{display:block;width:100%;height:auto}#gifCropBox{position:absolute;border:2px solid #65dfd6;box-shadow:0 0 0 1000px #0009;cursor:move;touch-action:none}#gifCropHandle{position:absolute;right:0;bottom:0;width:28px;height:28px;background:#65dfd6;cursor:nwse-resize;touch-action:none}#gifCropControls{text-align:left}input[type=range]{padding:0;accent-color:#65dfd6}button:disabled{opacity:.5}</style>"
    "<h1>GIF &amp; carousel</h1><a href='/'>Display settings</a><h2>Playlist</h2>");
  if(!fsReady){
    p+=F("<section>Storage not mounted. Initializing erases only the filesystem partition (old files may be lost). Firmware and EEPROM Wi-Fi settings are not affected."
      "<form method='post' action='/album/init'><input type='hidden' name='csrf' value='");p+=csrfToken;
    p+=F("'><label><input type='checkbox' name='confirm' value='1' required> I agree to erase the filesystem partition</label><button>Initialize LittleFS</button></form></section>");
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
    for(unsigned i=1;i<=aap_gif::SLOTS;++i){
      if(!present[i]){freeSlot=true;continue;}
      size_t bytes=sizes[i];
      p+=F("<section><strong>Slot ");p+=String(i);p+=F("</strong> &middot; ");p+=String(bytes/1024.0,1);p+=F(" KiB &middot; <a href='/album/file?slot=");p+=String(i);p+=F("'>View GIF</a>");
      p+=F("<form method='post' action='/album/delete'><input type='hidden' name='csrf' value='");p+=csrfToken;p+=F("'><input type='hidden' name='slot' value='");p+=String(i);p+=F("'><button>Delete slot ");p+=String(i);p+=F("</button></form></section>");
    }
    if(freeSlot){
      p+=F("<form id='upload' data-budget='");p+=String(budget);p+=F("' method='post' enctype='multipart/form-data' action='/album/upload?csrf=");p+=csrfToken;
      p+=F("'><label>Free slot <select id='uploadSlot'>");
      for(unsigned i=1;i<=aap_gif::SLOTS;++i)if(!present[i]){p+=F("<option value='");p+=String(i);p+=F("'>");p+=String(i);p+=F("</option>");}
      p+=F("</select></label><label>Animated GIF or WebP <input type='file' name='gif' accept='.gif,.webp,image/gif,image/webp' required></label>"
        "<label>Framing <select id='gifMode'><option value='fit'>Fit whole image (keep proportions)</option><option value='crop'>Crop selected square</option></select></label>"
        "<label>Maximum size <select id='gifMax'><option value='240'>240 px</option><option value='216'>216 px</option><option value='200'>200 px</option><option value='160'>160 px</option><option value='120'>120 px</option></select></label>"
        "<label>File budget <select id='gifBudget'><option value='800'>Auto (available space)</option><option>64</option><option>96</option><option>128</option><option>200</option><option>256</option></select> KiB</label>"
        "<label>Colors per frame <select id='gifColors'><option value='256'>256 (default)</option><option>128</option><option>64</option><option>32</option><option>16</option></select></label>"
        "<div id='gifPreview' hidden><div id='gifStage'><img id='gifImage' alt='Animation preview'><div id='gifCropBox' hidden><span id='gifCropHandle' aria-hidden='true'></span></div></div>"
        "<div id='gifCropControls' hidden><small>Drag the square or its lower-right corner. Sliders adjust the same crop.</small>"
        "<label>Square size <input id='gifCropSize' type='range' min='1' step='1'></label>"
        "<label>Horizontal position <input id='gifCropX' type='range' min='0' step='1'></label>"
        "<label>Vertical position <input id='gifCropY' type='range' min='0' step='1'></label>"
        "<button id='gifResetCrop' type='button'>Reset crop</button></div><p id='gifInfo'></p></div>"
        "<small>GIF output. Up to 800 KiB each. If needed, resolution is reduced to fit. Only one version is stored.</small>"
        "<button id='gifUploadButton' disabled>Compare sizes</button><p id='uploadProgress' aria-live='polite'></p></form>"
        "<script src='/album/gif.js?v=" AAP_GIF_HASH "'></script><script>AAPGif.setupEditor(document.getElementById('upload'));</script>");
    }else p+=F("<p>All 16 slots are occupied.</p>");
  }
  p+=F("<h2>Playback settings</h2><form action='/album/settings' method='post'><input type='hidden' name='csrf' value='");p+=csrfToken;
  p+=F("'><label>GIF selection <select name='slot'><option value='0'>Playlist (slot order)</option>");
  if(fsReady)for(unsigned i=1;i<=aap_gif::SLOTS;++i)if(present[i]){p+=F("<option value='");p+=String(i);p+="'";if(albumConfig.slot==i)p+=F(" selected");p+=F(">Slot ");p+=String(i);p+=F("</option>");}
  p+=F("</select></label><label>Seconds per GIF (5–120)<input name='gifSeconds' type='number' min='5' max='120' value='");p+=String(albumConfig.gifSeconds);
  p+=F("'></label><label>Seconds per screen (5–120)<input name='slideSeconds' type='number' min='5' max='120' value='");p+=String(albumConfig.slideSeconds);
  p+=F("'></label><p>Auto carousel plays every GIF in slot order before returning to the other screens. Seconds per GIF applies to the playlist. Seconds per screen applies to other screens and a fixed GIF slot.</p><strong>Carousel screens</strong>");
  const char* names[]={"Calendar clock","Weather forecast","","GIF playlist"};
  for(unsigned i=0;i<4;++i){if(!(CAROUSEL_MASK&(1u<<i)))continue;p+=F("<label><input type='checkbox' name='s");p+=String(i);p+=F("' value='1'");if(albumConfig.mask&(1u<<i))p+=F(" checked");p+='>';p+=names[i];p+=F("</label>");}
  p+=F("<button>Save playback settings</button></form><p><a href='/'>Choose the active screen</a></p>");
  });
}
void initAlbum(){
  if(!albumAuth())return;
  if(fsReady||server.arg("confirm")!="1"){server.send(400,"text/plain","Already initialized or confirmation missing");return;}
  if(!LittleFS.format()){server.send(500,"text/plain","Filesystem format failed");return;}
  fsReady=LittleFS.begin();if(!fsReady){server.send(500,"text/plain","Filesystem mount failed");return;}
  resetSlides();redirectAlbum();
}
void albumSettings(){
  if(!albumAuth())return;
  AlbumConfig c=albumConfig;c.mask=0;
  if(!parseNumber(server.arg("slot"),0,aap_gif::SLOTS,c.slot)||!parseNumber(server.arg("slideSeconds"),5,120,c.slideSeconds)||!parseNumber(server.arg("gifSeconds"),5,120,c.gifSeconds)||(c.slot&&(!fsReady||!aap_gif::exists(c.slot)))){
    server.send(400,"text/plain","Invalid playback settings");return;
  }
  for(unsigned i=0;i<4;++i)if((CAROUSEL_MASK&(1u<<i))&&server.arg(String("s")+i)=="1")c.mask|=1u<<i;
  if(!c.mask){server.send(400,"text/plain","Select at least one carousel screen");return;}
  if(!saveAlbum(c)){server.send(500,"text/plain","Cannot save playback settings");return;}
  resetSlides();redirectAlbum();
}
void deleteAlbum(){
  if(!albumAuth())return;
  uint8_t slot=0;
  const bool old=server.arg("legacy")=="1";
  if(!fsReady||!parseNumber(server.arg("slot"),1,aap_gif::SLOTS,slot)||!(old?LittleFS.exists(legacyPath(slot)):aap_gif::exists(slot))){server.send(404,"text/plain","GIF not found");return;}
  resetSlides();
  if(old){if(LittleFS.remove(legacyPath(slot)))redirectAlbum();else server.send(500,"text/plain","Cannot remove old file");return;}
  if(!LittleFS.remove(aap_gif::path(slot))){server.send(500,"text/plain","Cannot delete GIF");return;}
  if(albumConfig.slot==slot){AlbumConfig c=albumConfig;c.slot=0;if(!saveAlbum(c)){albumConfig.slot=0;server.send(500,"text/plain","Deleted, but selection could not be saved");return;}}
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
