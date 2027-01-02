#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include "recovery.h"
#include <time.h>
#include <coredecls.h>
#include "calendar_face.h"
#include "web_assets.h"
#include "weather_service.h"
#include "gif_player.h"

#include "extra_screens.h"

#define AAP_VERSION "0.5.0"
#define AAP_HEAD "<!doctype html><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1,viewport-fit=cover'>" \
 "<meta name='theme-color' content='#eef4fa'><meta name='apple-mobile-web-app-capable' content='yes'><meta name='mobile-web-app-capable' content='yes'>" \
 "<meta name='apple-mobile-web-app-title' content='SmallTV'><link rel='apple-touch-icon' href='/icon192.png'><link rel='manifest' href='/app.webmanifest'>" \
 "<script defer src='/mobile.js?v=" AAP_UI_HASH "'></script>"

namespace {
constexpr char PRODUCT[] = "GeekMagic SmallTV Ultra AAP Custom Firmware";
constexpr char VERSION[] = AAP_VERSION;
constexpr char ADMIN[] = "aap";
#ifdef AAP_PUBLIC_BUILD
char DEVICE_PASSWORD[11]={};
bool passwordCreated=false;
#else
#include "aap_device.h"
#endif
constexpr uint8_t TFT_CS = 15, TFT_DC = 0, TFT_RST = 2, TFT_BL = 5;
constexpr uint8_t TFT_ROTATION = 2;  // 180 degrees; correct upside-down report on PCB 20260206
constexpr uint32_t CONFIG_MAGIC = 0x41415031;
constexpr uint32_t CONNECT_TIMEOUT = 25000;
constexpr uint32_t KEEP_AP_MS = 5000;
constexpr uint32_t DISPLAY_MAGIC = 0x41415032;
constexpr int DISPLAY_CONFIG_OFFSET = 128;
constexpr uint8_t BRIGHTNESS_MIN = 10, BRIGHTNESS_MAX = 75;
constexpr uint8_t MODE_CLOCK=0, MODE_SYSTEM=1, MODE_FORECAST=3, MODE_MONTH=4, MODE_GIF=5, MODE_CAROUSEL=6, MODE_DAILY=7, MODE_SKY=8;
bool modeValid(uint8_t mode){return mode<=MODE_SKY&&mode!=2&&mode!=MODE_MONTH;}
const char* modeName(uint8_t mode){
  switch(mode){case MODE_CLOCK:return "calendar";case MODE_SYSTEM:return "system";case MODE_SKY:return "sky";case MODE_DAILY:return "daily";case MODE_FORECAST:return "forecast";case MODE_MONTH:return "month";case MODE_GIF:return "gif";case MODE_CAROUSEL:return "carousel";default:return "unknown";}
}
constexpr uint8_t CAROUSEL_MODES[]={MODE_CLOCK,MODE_FORECAST,MODE_DAILY,MODE_GIF,MODE_SKY};
constexpr unsigned CAROUSEL_COUNT=sizeof(CAROUSEL_MODES)/sizeof(CAROUSEL_MODES[0]);
// Keep the original bit positions in EEPROM; bit 2 now selects the five-day forecast.
constexpr uint8_t CAROUSEL_MASK=0x1f;
constexpr int ALBUM_OFFSET=232;
struct AlbumConfig {uint32_t magic;uint8_t slot,slideSeconds,gifSeconds,mask;uint32_t checksum;};
constexpr uint32_t ALBUM_MAGIC=0x41415034;
static_assert(ALBUM_OFFSET+sizeof(AlbumConfig)<=256,"Album config fits EEPROM");
AlbumConfig albumConfig{ALBUM_MAGIC,0,30,30,CAROUSEL_MASK,0};
aap_gif::Player player;
bool fsReady=false;
uint8_t actualMode=MODE_SYSTEM,carIndex=0;
uint32_t slideStarted=0,gifStarted=0,extraRevision=UINT32_MAX,lastExtraAt=0;
int gifSlot=0;
unsigned nextGif=0,probeOffset=0;
uint32_t lastProbe=0,transitionFrom=0,lastGapMs=0,maxGapMs=0,albumChanges=0;
bool measuringGap=false;
uint32_t lastClockAllocAt=0;
bool slideReset=true;
bool gifPaused=false;
bool gifWebRequest=false,gifWaiting=false;
uint32_t gifWaitStarted=0,gifWebStops=0,gifRamRetries=0;
uint8_t gifRetryCount=0;
uint32_t gifLowHeapStops=0,gifLastLowHeap=0;
bool pagesInFlight();
void clearGifWait(){gifWaiting=false;gifRetryCount=0;}
void holdGifForWeb(){
  if(!player.active()&&!gifWaiting)return;
  if(player.active()){player.stop();++gifWebStops;}
  gifWebRequest=true;
  gifWaiting=true;
  gifWaitStarted=millis();
}
uint32_t gifFailures=0;
void pauseGif(){player.stop();gifPaused=true;++gifFailures;}
constexpr bool gifDeadline=true;
constexpr bool gifTurbo=true; // GIF slices only. Boot and recovery stay at board frequency.
uint32_t gifCpuMHz=0;
uint32_t lastHeapSample=0;
uint32_t albumChecksum(const AlbumConfig& c){return c.magic^(uint32_t(c.slot)<<24)^(uint32_t(c.slideSeconds)<<16)^(uint32_t(c.gifSeconds)<<8)^c.mask^0x75A12E90u;}
// Preserve bytes 0..255, including the public password and the legacy album.
constexpr int TIMING_OFFSET=256;
struct Timings {
  uint32_t magic;
  uint8_t gif[aap_gif::SLOTS],screen[CAROUSEL_COUNT],volume,padding[2];
  uint32_t hash;
};
static_assert(sizeof(Timings)==32,"Unexpected playback layout");
Timings timings{};
uint32_t timingHash(const Timings& t){
  uint32_t h=2166136261u;
  const uint8_t* p=reinterpret_cast<const uint8_t*>(&t);
  for(unsigned i=0;i<offsetof(Timings,hash);++i)h=(h^p[i])*16777619u;
  return h;
}
uint8_t gifSeconds(unsigned slot){
  return slot>=1&&slot<=aap_gif::SLOTS?timings.gif[slot-1]:albumConfig.gifSeconds;
}
uint32_t gifPeriod(){return uint32_t(gifSeconds(gifSlot))*1000u;}
uint32_t pagePeriod(){return uint32_t(timings.screen[carIndex])*1000u;}
constexpr uint32_t STORAGE_END=0x3fa000;
bool validLayout(){
  return ESP.getFlashChipRealSize()==0x400000u&&FS_PHYS_ADDR==0x200000u&&
    FS_PHYS_ADDR+FS_PHYS_SIZE==STORAGE_END&&FS_PHYS_BLOCK==8192;
}
bool selectVolume(uint8_t volume){
  if(!validLayout()||volume>1)return false;
  const uint32_t start=volume?FS_PHYS_ADDR:0x300000u;
  // The linker always reserves the maximum filesystem, also for OTA.
  auto* impl=new(std::nothrow) littlefs_impl::LittleFSImpl(start,STORAGE_END-start,FS_PHYS_PAGE,FS_PHYS_BLOCK,5);
  if(!impl)return false;
  LittleFS.end();
  LittleFS=fs::FS(fs::FSImplPtr(impl));
  return LittleFS.setConfig(LittleFSConfig(false));
}
void loadAlbum(){
  AlbumConfig c{};EEPROM.get(ALBUM_OFFSET,c);
  if(c.magic==ALBUM_MAGIC&&c.checksum==albumChecksum(c)&&c.slot<=aap_gif::SLOTS&&c.slideSeconds>=5&&c.slideSeconds<=120&&c.gifSeconds>=5&&c.gifSeconds<=120&&c.mask>0&&c.mask<=CAROUSEL_MASK)albumConfig=c;
  albumConfig.mask&=CAROUSEL_MASK;
  if(!albumConfig.mask)albumConfig.mask=1;
  albumConfig.checksum=albumChecksum(albumConfig);
  EEPROM.get(TIMING_OFFSET,timings);
  if(timings.magic!=0x41415054u||timings.hash!=timingHash(timings)||timings.volume>1){
    timings=Timings{};timings.magic=0x41415054u;
    memset(timings.gif,albumConfig.gifSeconds,sizeof timings.gif);
    memset(timings.screen,albumConfig.slideSeconds,sizeof timings.screen);
    timings.hash=timingHash(timings);
  }
}
bool savePlayback(AlbumConfig c,Timings t){
  c.checksum=albumChecksum(c);t.hash=timingHash(t);
  EEPROM.put(ALBUM_OFFSET,c);EEPROM.put(TIMING_OFFSET,t);
  if(!EEPROM.commit()){
    EEPROM.put(ALBUM_OFFSET,albumConfig);EEPROM.put(TIMING_OFFSET,timings);
    return false;
  }
  albumConfig=c;timings=t;return true;
}
constexpr uint8_t DEFAULT_ZONE = 1;
aap_spi::FastST7789 tft(TFT_CS, TFT_DC, TFT_RST);
ESP8266WebServer server(80);

aap_face::CalendarFace calendarFace;
uint32_t trafficAt=0;
bool trafficSeen=false;
void markTraffic(){trafficAt=millis();trafficSeen=true;}

struct Config {
  uint32_t magic;
  char ssid[33];
  char psk[65];
  uint32_t checksum;
};
// Store display preferences after the unchanged 0.1.x Wi-Fi configuration.
struct DisplayConfig {
  uint32_t magic;
  uint8_t brightness, mode, zone, language;
  uint32_t checksum;
};
static_assert(sizeof(Config) <= DISPLAY_CONFIG_OFFSET, "Wi-Fi config must not overlap display settings");
static_assert(DISPLAY_CONFIG_OFFSET + sizeof(DisplayConfig) <= 256, "EEPROM layout must fit");
Config config{};
DisplayConfig displayConfig{DISPLAY_MAGIC, 30, MODE_CLOCK, DEFAULT_ZONE, 0, 0};
struct Zone { const char* label; const char* rule; };
const Zone ZONES[] = {
  {"UTC", "UTC0"},
  {"Europe/Madrid", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Europe/Moscow", "MSK-3"},
  {"Asia/Yekaterinburg", "<+05>-5"},
};
constexpr size_t ZONE_COUNT = sizeof(ZONES) / sizeof(ZONES[0]);
char apName[24];
char csrfToken[33];
bool apActive = false, connectPending = false, haveConfig = false;
bool wasConnected = false;
uint32_t connectStarted = 0, connectedSince = 0, offlineSince = 0;
String currentPage;
uint32_t lastRenderAt = 0;
uint32_t lastRssiAt=0;
int wifiRssi=-127;
bool startupWindow=false, serviceMode=false, crashRecovery=false, networkWindowStarted=false;
bool graphicsReady=false, normalStarted=false, otaUdpActive=false, stableRecorded=false, clockSyncPending=false;
uint32_t windowStarted=0, serviceStarted=0, normalStartedAt=0, faultCount=0;
uint32_t heapLow=UINT32_MAX, blockLow=UINT32_MAX, otaHeap=0, otaBlock=0;
uint32_t otaBytes=0, otaExpected=0, otaLimit=0;
uint8_t otaError=0, otaLastByte=0;
bool httpOtaStarted=false, httpOtaComplete=false, httpOtaSeen=false;
const char* otaResult="idle";
WiFiSleepType_t otaSleep=WIFI_NONE_SLEEP;
bool maintenance(){return startupWindow||serviceMode||crashRecovery;}
void enterService();
void servicePage();


uint32_t checksum(const Config& c) {
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&c);
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < offsetof(Config, checksum); ++i) h = (h ^ p[i]) * 16777619u;
  return h;
}

#ifdef AAP_PUBLIC_BUILD
// Public images never include a private header. Bytes 244..255 were unused.
static_assert(ALBUM_OFFSET+sizeof(AlbumConfig)<=244,"Password overlaps album");
void loadPublicPassword(){
  constexpr char alphabet[]="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  static_assert(sizeof(alphabet)==33,"32 password symbols");
  bool valid=EEPROM.read(244)==0xa7&&EEPROM.read(245)==0x53;
  for(unsigned i=0;i<10;++i){
    const char c=char(EEPROM.read(246+i));
    DEVICE_PASSWORD[i]=c;
    if(!c||!strchr(alphabet,c))valid=false;
  }
  if(valid)return;
  EEPROM.write(244,0xa7);EEPROM.write(245,0x53);
  for(unsigned i=0;i<10;++i){
    DEVICE_PASSWORD[i]=alphabet[ESP.random()&31u];
    EEPROM.write(246+i,DEVICE_PASSWORD[i]);
  }
  // If flash fails the in-memory password remains usable for this boot.
  EEPROM.commit();
  passwordCreated=true;
}
#endif
bool loadConfig() {
  EEPROM.begin(TIMING_OFFSET+sizeof(Timings));
  EEPROM.get(0, config);
  return config.magic == CONFIG_MAGIC && config.ssid[0] != '\0' &&
         config.ssid[32] == '\0' && config.psk[64] == '\0' &&
         config.checksum == checksum(config);
}

bool saveConfig(const String& ssid, const String& psk) {
  Config next{};
  next.magic = CONFIG_MAGIC;
  ssid.toCharArray(next.ssid, sizeof(next.ssid));
  psk.toCharArray(next.psk, sizeof(next.psk));
  next.checksum = checksum(next);
  EEPROM.put(0, next);
  if (!EEPROM.commit()) return false;
  config = next;
  haveConfig = true;
  return true;
}

uint32_t displayChecksum(const DisplayConfig& c) {
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&c);
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < offsetof(DisplayConfig, checksum); ++i) h = (h ^ p[i]) * 16777619u;
  return h;
}

bool displayConfigValid(const DisplayConfig& c) {
  return c.magic == DISPLAY_MAGIC && c.checksum == displayChecksum(c) &&
         c.brightness >= BRIGHTNESS_MIN && c.brightness <= BRIGHTNESS_MAX &&
         modeValid(c.mode) && c.zone < ZONE_COUNT;
}

void loadDisplayConfig() {
  DisplayConfig stored{};
  EEPROM.get(DISPLAY_CONFIG_OFFSET, stored);
  if ((stored.mode==2||stored.mode==MODE_MONTH) && stored.magic==DISPLAY_MAGIC && stored.checksum==displayChecksum(stored)) { stored.mode=MODE_CLOCK; stored.checksum=displayChecksum(stored); }
  if (displayConfigValid(stored)) displayConfig = stored;
  else displayConfig.checksum = displayChecksum(displayConfig);
}

bool saveDisplayConfig(uint8_t brightness, uint8_t mode, uint8_t zone, uint8_t language) {
  if (displayConfig.brightness == brightness && displayConfig.mode == mode && displayConfig.zone == zone && displayConfig.language == language) return true;
  DisplayConfig next{DISPLAY_MAGIC, brightness, mode, zone, language, 0};
  next.checksum = displayChecksum(next);
  EEPROM.put(DISPLAY_CONFIG_OFFSET, next);
  if (!EEPROM.commit()) return false;
  displayConfig = next;
  return true;
}

void applyBrightness() {
  // Active-low PWM. Cap duty at 75% for the small backlight circuit.
  analogWrite(TFT_BL, 1023u - (1023u * displayConfig.brightness / 100u));
}

uint32_t firstWifiMs=0,firstSyncStartMs=0,firstNtpMs=0,wifiDrops=0;
void syncClock() {
  if(!firstSyncStartMs)firstSyncStartMs=millis();
  configTime(ZONES[displayConfig.zone].rule, "pool.ntp.org", "time.cloudflare.com");
}

bool clockReady() { return time(nullptr) >= 1577836800; }

void line(int y, const String& value, uint16_t color, uint8_t size = 1) {
  aap_face::label(tft,12,y,value.c_str(),color,size,size);
}

void showStatus() {
  const bool online = WiFi.status() == WL_CONNECTED;
  const String ip = online ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  const String page = String(online ? "LAN" : apActive ? "AP" : "WAIT") + "|" + ip + "|" + (apActive ? "1" : "0");
  if (page == currentPage) return;
  currentPage = page;
  tft.fillScreen(ST77XX_BLACK);
  line(15, "AAP FIRMWARE", ST77XX_CYAN, 2);
  line(44, "GeekMagic SmallTV Ultra", ST77XX_WHITE);
  line(61, String(aap_face::tr("Версия ","Version ")) + VERSION, ST77XX_WHITE);
  line(83, online ? aap_face::tr("СЕТЬ ПОДКЛЮЧЕНА","LAN CONNECTED") : apActive ? aap_face::tr("ТОЧКА ДОСТУПА","SETUP ACCESS POINT") : aap_face::tr("ПОДКЛЮЧЕНИЕ...","CONNECTING..."), online ? ST77XX_GREEN : ST77XX_YELLOW);
  if (apActive) line(100, String("WiFi: ") + apName, ST77XX_WHITE);
  line(118, ip, ST77XX_CYAN, 2);
  if (apActive) {
    line(150, aap_face::tr("Логин: aap","Web login: aap"), ST77XX_WHITE);
    line(168, aap_face::tr("Пароль устройства:","Device password:"), ST77XX_WHITE);
    line(184, DEVICE_PASSWORD, ST77XX_YELLOW, 2);
  } else {
    line(150, "ESP8266 / 4 MB FLASH", ST77XX_WHITE);
    line(168, String(aap_face::tr("Свободно ОЗУ: ","Free RAM: ")) + ESP.getFreeHeap() + " B", ST77XX_WHITE);
    line(186, String(aap_face::tr("Яркость: ","Brightness: ")) + displayConfig.brightness + "%", ST77XX_WHITE);
  }
  line(219, "OTA: /update", ST77XX_GREEN);
}

void centerText(int y, const char* value, uint8_t size, uint16_t color) {
  aap_face::center(tft,120,y,value,color,size,size);
}

bool gifAvailable(){return player.active()||(fsReady&&(albumConfig.slot?aap_gif::exists(albumConfig.slot):aap_gif::nextSlot(0)!=0));}
void releaseGif(){if(player.active()){player.stop();currentPage="";}}
void resetSlides(){clearGifWait();releaseGif();slideReset=true;currentPage="";gifSlot=0;}
void enterService(){
  if(!serviceMode){otaSleep=WiFi.getSleepMode();releaseGif();calendarFace.release();aap_weather::cancel();resetSlides();}
  serviceMode=true;serviceStarted=millis();actualMode=MODE_SYSTEM;
}
void restoreOtaSleep(){if(WiFi.getSleepMode()!=otaSleep)WiFi.setSleepMode(otaSleep);}
void leaveService(){
  startupWindow=false;serviceMode=false;crashRecovery=false;
  if(otaUdpActive){ArduinoOTA.end();otaUdpActive=false;}
  if(normalStarted){resetSlides();currentPage="";if(!stableRecorded)normalStartedAt=millis();}
}

bool screenAllowed(unsigned i){return (CAROUSEL_MASK&albumConfig.mask&(1u<<i))&&(CAROUSEL_MODES[i]!=MODE_GIF||gifAvailable());}
uint8_t chooseScreen(uint32_t now){
  if(displayConfig.mode!=MODE_CAROUSEL)return displayConfig.mode;
  bool advance=slideReset||now-slideStarted>=pagePeriod();
  // In playlist mode the entire ordered album occupies one carousel turn.
  // The slot timer starts when the player opens each file, after any web wait.
  if(!slideReset&&CAROUSEL_MODES[carIndex]==MODE_GIF){
    if(player.active()){
      if(player.decoding()||now-gifStarted<gifPeriod())return MODE_GIF;
      if(!albumConfig.slot&&!nextGif)nextGif=aap_gif::nextSlot(gifSlot);
      if(!albumConfig.slot&&nextGif>unsigned(gifSlot))return MODE_GIF;
      // Wrapped to the first slot. A GIF-only carousel selects GIF again.
      advance=true;
    }else if(gifAvailable())return MODE_GIF;
    else advance=true;
  }
  if(advance){
    unsigned start=slideReset?0:(carIndex+1)%CAROUSEL_COUNT;slideReset=false;slideStarted=now;
    for(unsigned n=0;n<CAROUSEL_COUNT;++n){unsigned i=(start+n)%CAROUSEL_COUNT;if(screenAllowed(i)){carIndex=i;return CAROUSEL_MODES[i];}}
    return MODE_CLOCK;
  }
  return screenAllowed(carIndex)?CAROUSEL_MODES[carIndex]:MODE_CLOCK;
}
void playGifSlice(uint32_t now){
  if(!pagesInFlight())player.preferWide(now);
  if(!player.dueNow(now))return;
  const uint8_t before=system_get_cpu_freq();
  const bool raised=gifTurbo&&before==80&&system_update_cpu_freq(160);
  gifCpuMHz=system_get_cpu_freq();
  // Only turbo GIF slices request 40 MHz HSPI. Restore Adafruit default
  // even when a malformed frame terminates playback.
  if(gifTurbo)tft.setSPISpeed(40000000u);
  const bool ok=player.tick(tft);
  if(gifTurbo)tft.setSPISpeed(32000000u);
  if(raised)system_update_cpu_freq(before);
  if(ok&&!player.decoding()&&player.framesPlayed){
    if(measuringGap){
      lastGapMs=player.lastFrameDoneMs()-transitionFrom;
      maxGapMs=std::max(maxGapMs,lastGapMs);
      ++albumChanges;measuringGap=false;
    }
    // Probe at most one slot after a completed frame, outside the SPI transaction.
    if(!albumConfig.slot&&!nextGif&&!pagesInFlight()&&now-lastProbe>=100u){
      lastProbe=now;
      const unsigned candidate=(unsigned(gifSlot)+probeOffset)%aap_gif::SLOTS+1;
      ++probeOffset;
      if(candidate==unsigned(gifSlot)||aap_gif::exists(candidate))nextGif=candidate;
    }
  }
  if(!ok){
    if(player.memoryBlocked){
      ++gifLowHeapStops;gifLastLowHeap=player.failedHeap;
      gifWaiting=true;gifWaitStarted=millis();gifRetryCount=0;
      return;
    }
    pauseGif();currentPage="";
  }
}
void renderDisplay() {
  const uint32_t now=millis();
  if(WiFi.status()!=WL_CONNECTED||apActive||displayConfig.mode==MODE_SYSTEM){releaseGif();calendarFace.release();actualMode=MODE_SYSTEM;showStatus();return;}
  if(gifPaused&&(displayConfig.mode==MODE_GIF||displayConfig.mode==MODE_CAROUSEL)){
    actualMode=MODE_SYSTEM;
    if(currentPage!=aap_face::tr("GIF НА ПАУЗЕ","GIF PAUSED")){
      currentPage=aap_face::tr("GIF НА ПАУЗЕ","GIF PAUSED");tft.fillScreen(0);
      centerText(80,aap_face::tr("GIF НА ПАУЗЕ","GIF PAUSED"),2,ST77XX_YELLOW);
      centerText(116,player.error,1,ST77XX_WHITE);
      centerText(140,WiFi.localIP().toString().c_str(),1,ST77XX_GREEN);
      centerText(164,aap_face::tr("Примените настройки экрана","Apply display to retry"),1,ST77XX_WHITE);
    }
    return;
  }
  if(actualMode==MODE_GIF&&player.active()&&
     (displayConfig.mode==MODE_GIF||(displayConfig.mode==MODE_CAROUSEL&&!slideReset&&
       (!albumConfig.slot||now-gifStarted<gifPeriod())))&&
     aap_weather::phase==aap_weather::IDLE&&
     (albumConfig.slot||player.decoding()||now-gifStarted<gifPeriod())){
    playGifSlice(now);return;
  }
  const uint8_t mode=chooseScreen(now);
  if(mode!=MODE_GIF&&!clockReady()){
    releaseGif();calendarFace.release();if(currentPage!="SYNC"){currentPage="SYNC";tft.fillScreen(ST77XX_BLACK);centerText(90,aap_face::tr("СИНХРОНИЗАЦИЯ NTP...","SYNCING NTP..."),1,ST77XX_WHITE);centerText(115,WiFi.localIP().toString().c_str(),1,ST77XX_GREEN);}return;
  }
  tm local{};
  if(mode==MODE_CLOCK){time_t timestamp=time(nullptr);if(!localtime_r(&timestamp,&local))return;}
  if(mode!=actualMode){releaseGif();actualMode=mode;currentPage="";gifSlot=0;}
  if(mode!=MODE_CLOCK)calendarFace.release();
  if(mode==MODE_GIF){
    // Weather takes priority over animation's dictionary allocation.
    if(aap_weather::phase!=aap_weather::IDLE){releaseGif();return;}
    if(gifWaiting){
      const uint32_t elapsed=now-gifWaitStarted;
      if(elapsed<900u)return;
      // Never allocate the dictionary over queued page buffers. Bound
      // deferral so a stream of diagnostic requests cannot starve playback.
      if(elapsed<7000u && (pagesInFlight()||ESP.getFreeHeap()<26000u||
                          ESP.getMaxFreeBlockSize()<6144u))return;
    }
    if(!gifAvailable()){if(currentPage!="GIF EMPTY"){currentPage="GIF EMPTY";tft.fillScreen(0);centerText(100,aap_face::tr("НЕТ GIF","NO GIF FILES"),2,ST77XX_WHITE);centerText(130,aap_face::tr("Загрузите через /album","Upload via /album"),1,ST77XX_CYAN);}return;}

    bool switching=false;
    if(player.active()&&!player.decoding()&&!albumConfig.slot&&now-gifStarted>=gifPeriod()){
      const int next=nextGif?int(nextGif):aap_gif::nextSlot(gifSlot);
      if(next&&next!=gifSlot){
        transitionFrom=player.lastFrameDoneMs();
        switching=true;gifSlot=next;
      }
      gifStarted=now;
    }
    if(switching||!player.active()){
      gifWaiting=false;
      measuringGap=switching&&player.framesPlayed;
      nextGif=probeOffset=0;lastProbe=now;
      if(!switching&&(!gifSlot||!aap_gif::exists(gifSlot)))gifSlot=albumConfig.slot?albumConfig.slot:aap_gif::nextSlot(0);
      gifStarted=now;
      if(!player.start(tft,gifSlot)){
        if(player.memoryBlocked && gifRetryCount<5){
          ++gifRetryCount;++gifRamRetries;gifWaiting=true;gifWaitStarted=millis();return;
        }
        clearGifWait();pauseGif();currentPage="";return;
      }
      clearGifWait();
      currentPage="GIF";
    }
    playGifSlice(now);
    return;
  }
  clearGifWait();releaseGif();
  if(mode==MODE_FORECAST||mode==MODE_DAILY||mode==MODE_SKY){
    const char* page=mode==MODE_SKY?"SKY":mode==MODE_DAILY?"DAILY":"FORECAST";
    if(currentPage!=page||extraRevision!=aap_weather::data.revision||now-lastExtraAt>=60000u){
      currentPage=page;extraRevision=aap_weather::data.revision;lastExtraAt=now;
      if(mode==MODE_SKY)aap_screens::sky(tft,time(nullptr));
      else aap_screens::weather(tft,mode==MODE_DAILY);
    }
  }else{
    if(!calendarFace.ready()){
      if(currentPage=="CLOCK MEMORY ERROR"&&now-lastClockAllocAt<1000u)return;
      lastClockAllocAt=now;
      if(!calendarFace.ensure()){
        if(currentPage!="CLOCK MEMORY ERROR"){currentPage="CLOCK MEMORY ERROR";tft.fillScreen(ST77XX_BLACK);centerText(90,aap_face::tr("НЕ ХВАТАЕТ ПАМЯТИ","DISPLAY MEMORY ERROR"),1,ST77XX_WHITE);}
        return;
      }
      currentPage="";
    }
    if(currentPage!="CALENDAR"){calendarFace.reset();currentPage="CALENDAR";}
    calendarFace.render(tft,local,WiFi.localIP().toString(),now,trafficAt,trafficSeen,aap_weather::data,aap_weather::location.city,wifiRssi);
  }
}

void beginAP() {
  if (apActive) return;
  WiFi.mode(WIFI_AP_STA);
  apActive = WiFi.softAP(apName, DEVICE_PASSWORD);
  if (!apActive) Serial.println(F("AP start failed"));
}

void beginConnect() {
  if (!haveConfig) return;
  connectPending = true;
  connectStarted = millis();
  WiFi.begin(config.ssid, config.psk);
}

bool auth() {
  if (server.authenticate(ADMIN, DEVICE_PASSWORD)) return true;
  server.requestAuthentication();
  return false;
}

// Only one synchronous request is active. Reuse a small buffer across pages.
uint32_t httpQuietUntil=0, httpSlowResponses=0;
uint32_t httpAborts=0,httpMaxMs=0,loopGapMaxMs=0,lastHttpEnd=0;
uint32_t httpAckTimeouts=0,httpStalls=0,httpPeerClosed=0,httpLengthErrors=0;
uint32_t lastWebActivity=0,radioWakeErrors=0;
bool webAwake=false;
WiFiSleepType_t idleSleep=WIFI_MODEM_SLEEP;
void wakeWebRadio(){
  lastWebActivity=millis();
  if(webAwake||WiFi.status()!=WL_CONNECTED)return;
  idleSleep=WiFi.getSleepMode();
  if(idleSleep==WIFI_NONE_SLEEP)return;
  webAwake=WiFi.setSleepMode(WIFI_NONE_SLEEP);
  if(!webAwake)++radioWakeErrors;
}
void noCache() { server.keepAlive(false);server.sendHeader(F("Cache-Control"), F("no-store")); }

// Retain a socket independently of the synchronous request parser. Each
// pass queues at most one segment per response. No waits for TCP room.
uint32_t httpBusy=0,httpDeliveryMax=0,httpNoRoom=0,httpWriteZero=0;
constexpr size_t WEB_SEGMENT=536;
static_assert(TCP_MSS==WEB_SEGMENT,"Check PlatformIO lwIP build flags");
struct PendingPage {
  WiFiClient peer;
  std::unique_ptr<uint8_t[]> ram;
  String ownedJson;
  const uint8_t* flash=nullptr;
  size_t expected=0,sent=0;
  uint32_t started=0,lastProgress=0,lastKick=0;
  int initialRoom=0;
  bool active=false;
  void done(bool aborted){
    const uint32_t elapsed=millis()-started;
    httpDeliveryMax=std::max(httpDeliveryMax,elapsed);
    if(elapsed>1000u)++httpSlowResponses;
    if(aborted)++httpAborts;
    peer=WiFiClient();
    ram.reset();ownedJson=String();flash=nullptr;active=false;
    lastWebActivity=millis();
  }
  void pump(uint8_t* scratch){
    if(!active)return;
    const int room=peer.availableForWrite();
    if(sent==expected&&(room>=initialRoom||!peer.connected())){done(false);return;}
    if(!peer.connected()){++httpPeerClosed;done(true);return;}
    if(millis()-lastProgress>6500u||millis()-started>20000u){
      if(sent==expected)++httpAckTimeouts;else ++httpStalls;
      done(true);return;
    }
    // A full send buffer used to cause nothing but polling until timeout.
    // WiFiClient::flush nudges tcp_output. Only do this on stalled sockets.
    const uint32_t now=millis();
    if((room<=0||sent==expected)&&now-lastProgress>=250u&&now-lastKick>=250u){
      lastKick=now;peer.flush(1);return;
    }
    if(sent==expected)return;
    if(room<=0){++httpNoRoom;return;}
    const size_t count=std::min(size_t(room),std::min(WEB_SEGMENT,expected-sent));
    const uint8_t* data;
    if(flash){memcpy_P(scratch,flash+sent,count);data=scratch;}
    else if(ram)data=ram.get()+sent;
    else data=reinterpret_cast<const uint8_t*>(ownedJson.c_str())+sent;
    const size_t n=peer.write(data,count);
    if(!n)++httpWriteZero;
    if(n){
      sent+=n;lastProgress=millis();
      // setSync(false) uses TCP_WRITE_FLAG_COPY. Keep the socket for
      // ACK tracking but release the body as soon as all bytes are queued.
      if(sent==expected){ram.reset();ownedJson=String();}
    }
  }
};
class WebPage {
  PendingPage queue[2];
  alignas(4) uint8_t scratch[WEB_SEGMENT];
  size_t expected=0,used=0;
  bool counting=false,failed=false;
  PendingPage* output=nullptr;
  void reject(){
    ++httpBusy;server.keepAlive(false);server.sendHeader("Retry-After","2");
    server.send(503,"text/plain","Busy. Retry in 2 seconds.");
  }
  bool prepare(const uint8_t* flash=nullptr,bool ownJson=false){
    output=nullptr;
    for(auto& q:queue)if(!q.active){output=&q;break;}
    if(!output||!expected||expected>16384u){reject();return false;}
    if(!flash&&!ownJson){
      if(ESP.getFreeHeap()<expected+8500u){reject();return false;}
      output->ram.reset(new(std::nothrow) uint8_t[expected]);
      if(!output->ram){reject();return false;}
    }
    output->flash=flash;
    used=0;counting=false;failed=false;
    return true;
  }
  void append(const char* data,size_t n,bool flash){
    if(counting){expected+=n;return;}
    if(!n||failed)return;
    if(n>expected-used){failed=true;return;}
    if(flash)memcpy_P(output->ram.get()+used,data,n);
    else memcpy(output->ram.get()+used,data,n);
    used+=n;
  }
  void dispatch(const char* type){
    PendingPage& q=*output;
    if(failed||(!q.flash&&used!=expected)){
      ++httpLengthErrors;q.ram.reset();q.ownedJson=String();reject();return;
    }
    server.keepAlive(false);
    q.initialRoom=server.client().availableForWrite();
    server.client().setTimeout(250);
    server.setContentLength(expected);
    server.send(200,type,"");
    if(server.method()==HTTP_HEAD){q.ram.reset();q.ownedJson=String();return;}
    q.peer=server.client();
    server.client()=WiFiClient();
    q.peer.setNoDelay(true);q.peer.setSync(false);q.peer.setTimeout(8);
    q.started=q.lastProgress=q.lastKick=millis();q.expected=expected;q.sent=0;q.active=true;
  }
public:
  void pump(){for(auto& q:queue)q.pump(scratch);}
  bool busy()const{return queue[0].active||queue[1].active;}
  void cancel(){for(auto& q:queue)if(q.active)q.done(true);}
  template<class Render> void render(Render body){
    counting=true;expected=0;body(*this);
    if(!prepare())return;
    body(*this);dispatch("text/html; charset=utf-8");
  }
  void json(String& body){
    expected=body.length();if(!prepare(nullptr,true))return;
    output->ownedJson=std::move(body);used=output->ownedJson.length();
    dispatch("application/json");
  }
  void icon(const uint8_t* data,size_t length){
    expected=length;if(!prepare(data))return;
    server.sendHeader("Cache-Control","public, max-age=86400");
    dispatch("image/png");
  }
  void asset(const uint8_t* data,size_t length){
    expected=length;if(!prepare(data))return;
    server.sendHeader("Content-Encoding","gzip");
    server.sendHeader("Cache-Control","private, max-age=86400");
    dispatch("application/javascript");
  }
  void operator+=(const __FlashStringHelper* value){
    const char* data=reinterpret_cast<const char*>(value);
    append(data,strlen_P(data),true);
  }
  void operator+=(const String& value){append(value.c_str(),value.length(),false);}
  void operator+=(const char* value){append(value,strlen(value),false);}
  void operator+=(char value){append(&value,1,false);}
};
WebPage webPage;
bool pagesInFlight(){return webPage.busy();}
void root() {
  if(maintenance()){servicePage();return;}
  if (!auth()) return;
  noCache();
  holdGifForWeb();
  webPage.render([](WebPage& page){
    page+=F(AAP_HEAD "<title>AAP SmallTV</title><nav><a href='/settings'>Settings</a> <a href='/album'>Album</a> <a href='/carousel'>Carousel</a> <a href='/update'>Update</a></nav>");
    if(aap_face::english)page+=F("<i hidden id=langEN></i>");
    page+=F("<form action='/display' method='post'><input type='hidden' name='csrf' value='");page+=csrfToken;
    page+=F("'><label>Screen <select name='mode'>");
  const uint8_t modes[]={MODE_CLOCK,MODE_FORECAST,MODE_DAILY,MODE_SKY,MODE_GIF,MODE_CAROUSEL,MODE_SYSTEM};
  const char* labels[]={"Calendar clock","24-hour charts","5-day forecast","Sun & Moon","Animated GIF album","Auto carousel","System information"};
  for(unsigned i=0;i<sizeof(modes);++i){page+=F("<option value='");page+=String(modes[i]);page+="'";if(displayConfig.mode==modes[i])page+=F(" selected");page+='>';page+=labels[i];page+=F("</option>");}
    page+=F("</select></label><button type='submit'>Apply</button></form>");
  });
}

void settingsPage(){
  if(maintenance()){servicePage();return;}
  if(!auth())return;
  noCache();holdGifForWeb();
  const bool showSetup=apActive && server.client().localIP()==WiFi.softAPIP();
  FSInfo info{};
  const bool mounted=fsReady&&LittleFS.info(info);
  webPage.render([&](WebPage& page){
  page+=F(AAP_HEAD "<title>AAP Settings</title><h1>Settings</h1><p>Firmware " AAP_VERSION " &middot; <a href='/status.json'>Diagnostics</a></p>"
    "<form action='/settings' method='post'><input type='hidden' name='csrf' value='");
  page+=csrfToken;
  page+=F("'><label>Language <select name='language'><option value='0'>Русский</option><option value='1'");
  if(aap_face::english)page+=F(" selected");
  page+=F(">English</option>");
  page += F("</select></label><label>Brightness (%) <input type='range' name='brightness' min='10' max='75' oninput=\"this.nextElementSibling.value=this.value+'%'\" value='");
  page += String(displayConfig.brightness);
  page += F("'><output>");page+=String(displayConfig.brightness);page+=F("%</output></label><label>Time zone <select name='zone'>");
  for (size_t i = 0; i < ZONE_COUNT; ++i) {
    page += F("<option value='"); page += String(i); page += '\'';
    if (displayConfig.zone == i) page += F(" selected");
    page += '>'; page += ZONES[i].label; page += F("</option>");
  }
  page += F("</select></label><button type='submit'>Save settings</button></form>");
  page+=F("<div id='weather'>");
  aap_weather::appendForm(page,csrfToken);
  page+=F("</div><details id='storage'><summary>Album storage</summary>");
  if(mounted){page+=F("<p>Storage: ");page+=String(info.usedBytes/1024);page+=F(" / ");page+=String(info.totalBytes/1024);page+=F(" KiB</p>");}
  else page+=F("<p>Storage unavailable</p>");
  page+=F("<form action='/album/init' method='post'><input type='hidden' name='csrf' value='");page+=csrfToken;
  page+=F("'><label>LittleFS capacity<select name='volume'><option value='0'>1000 KiB</option><option value='1'");
  if(timings.volume)page+=F(" selected");
  page+=F(">2024 KiB</option></select></label>"
    "<p>Formatting or changing capacity erases the entire album. Download GIFs first. Older firmware cannot use the expanded album.</p>"
    "<label><input type='checkbox' name='confirm' value='erase' required>Erase all album files</label>"
    "<button class='danger' type='submit'>Format LittleFS</button></form></details>");
  if (showSetup) {
    page += F(
    "<h2>Device Wi-Fi setup</h2><p>Connect directly to the device's protected setup access point to configure its network.</p>"
    "<form action='/wifi' method='post'><input type='hidden' name='csrf' value='");
    page += csrfToken;
    page += F("'><label>Wi-Fi network name<input name='ssid' maxlength='32' required></label>"
    "<label>Wi-Fi password<input type='password' name='psk' maxlength='63' autocomplete='off'></label>"
    "<button type='submit'>Save device network</button></form>");
  }
  });
}

void servicePage(){
  if(!auth())return;
  noCache();
  String page;page.reserve(2400);
  page=F(AAP_HEAD "<title>AAP Recovery</title>"
    "<style>body{font:18px system-ui;max-width:620px;margin:auto;padding:20px;background:#eef4fa;color:#18334e}a{color:#125eaf}button,input{font:inherit;padding:12px;width:100%;box-sizing:border-box;margin:8px 0}button{background:#125eaf;color:#fff;border:0;border-radius:8px}small{color:#48617a}</style>"
    "<h1>AAP Firmware " AAP_VERSION "</h1><h2>Recovery / OTA service</h2><p>Graphics and weather are paused. Firmware only; Wi-Fi settings and stored GIF files are preserved.</p>");
  if(crashRecovery)page+=F("<p>Repeated watchdog/exception resets detected. Automatic startup is paused.</p>");
  else if(startupWindow&&!serviceMode)page+=F("<p>Startup recovery window: 30 seconds after networking becomes available.</p>");
  else page+=F("<p>Maintenance window: 5 minutes after activation or the last upload activity.</p>");
  page+=F("<p><a href='/update'>Firmware upload (BIN or BIN.GZ)</a> &nbsp; <a href='/status.json'>Diagnostics</a></p><p>ArduinoOTA: UDP 8266 in this mode only, firmware only, existing device password.</p><form action='/resume' method='post'><input type='hidden' name='csrf' value='");
  page+=csrfToken;page+=F("'><button>Resume display</button></form>");
  if(apActive&&server.client().localIP()==WiFi.softAPIP()){
    page+=F("<form action='/wifi' method='post'><h2>Device Wi-Fi setup</h2><input type='hidden' name='csrf' value='");page+=csrfToken;
    page+=F("'><label>Wi-Fi network name<input name='ssid' maxlength='32' required></label><label>Wi-Fi password<input type='password' name='psk' maxlength='63' autocomplete='off'></label><button>Save device network</button></form>");
  }
  if(aap_face::english)page+=F("<i hidden id=langEN></i>");
  webPage.render([&](WebPage& out){out+=page;});
}
void updatePage(){
  if(!auth())return;
  noCache();
  webPage.render([](WebPage& out){out+=F(
    AAP_HEAD "<title>AAP Firmware OTA</title>"
    "<style>body{font:18px system-ui;max-width:620px;margin:auto;padding:20px;background:#eef4fa;color:#18334e}a{color:#125eaf}button,input{font:inherit;padding:12px;width:100%;box-sizing:border-box;margin:8px 0}button{background:#125eaf;color:#fff;border:0;border-radius:8px}</style>"
    "<h1>Firmware OTA</h1><p>Choose verified .bin.gz (preferred) or .bin. Do not disconnect power. Filesystem uploads are not supported.</p>"
    "<form id='ota' method='POST' enctype='multipart/form-data' action='/update'><input id='fw' type='file' name='firmware' accept='.bin,.bin.gz' required><button>Update firmware</button><progress hidden id='otaBar' max='100' value='0'></progress><p id='otaStatus' role='status'></p></form>"
    "<p><a href='/'>Back to dashboard</a></p>");
    if(!maintenance()){
      out+=F("<form action='/service' method='post'><input type='hidden' name='csrf' value='");
      out+=csrfToken;
      out+=F("'><button>Enable ArduinoOTA for 5 minutes</button></form><p>Pauses playback. Only needed for ArduinoOTA, not browser uploads.</p>");
    }
    if(aap_face::english)out+=F("<i hidden id=langEN></i>");
    out+=F("<script>");out+=FPSTR(OTA_SCRIPT);out+=F("</script>");});
}
void abortHttpOta(const char* reason){
  otaResult=reason;otaError=Update.getError();
  // The final byte is withheld until the POST handler validates the full
  // multipart request. Therefore end(false) cannot commit an interrupted upload.
  if(httpOtaStarted){if(Update.isRunning()&&(!Update.isFinished()||Update.hasError()))Update.end(false);restoreOtaSleep();}
  httpOtaStarted=false;httpOtaComplete=false;
}
void httpOtaUpload(){
  HTTPUpload& u=server.upload();
  if(u.status==UPLOAD_FILE_START){
    if(httpOtaSeen){abortHttpOta("multiple files rejected");return;}
    httpOtaSeen=true;httpOtaComplete=false;otaBytes=0;otaExpected=0;
    if(!server.authenticate(ADMIN,DEVICE_PASSWORD)){otaResult="unauthorized";return;}
    enterService();
    if(otaUdpActive){ArduinoOTA.end();otaUdpActive=false;}
    otaHeap=ESP.getFreeHeap();otaBlock=ESP.getMaxFreeBlockSize();otaError=0;
    const uint32_t staging=aap_recovery::stagingSpace();otaLimit=aap_recovery::payloadLimit(staging);
    if(u.name!="firmware"||!otaLimit){otaResult="firmware only / insufficient flash";return;}
    const String value=server.arg("size");char* end=nullptr;
    if(!value.length()||value.length()>7){otaResult="missing or invalid size";return;}
    for(unsigned int i=0;i<value.length();++i)if(value[i]<'0'||value[i]>'9'){otaResult="invalid size";return;}
    otaExpected=strtoul(value.c_str(),&end,10);
    if(!end||*end||otaExpected<4096u||otaExpected>otaLimit){otaResult="invalid size";return;}
    if(!Update.begin(otaExpected,U_FLASH)){otaResult="update begin failed";otaError=Update.getError();restoreOtaSleep();return;}
    httpOtaStarted=true;otaResult="receiving HTTP image";
  }else if(u.status==UPLOAD_FILE_WRITE){
    if(!httpOtaStarted||!u.currentSize)return;
    if(u.currentSize>otaLimit-otaBytes||(otaExpected&&u.currentSize>otaExpected-otaBytes)){abortHttpOta("image too large");return;}
    if(!otaBytes&&(u.currentSize<2||(u.buf[0]!=0xe9&&(u.buf[0]!=0x1f||u.buf[1]!=0x8b)))){abortHttpOta("invalid image header");return;}
    // Keep the staging update incomplete until the entire form is parsed.
    // This also makes end(false) a safe cancellation on every earlier path.
    size_t writable=u.currentSize;
    if(otaBytes+u.currentSize==otaExpected)otaLastByte=u.buf[--writable];
    if(writable&&Update.write(u.buf,writable)!=writable){abortHttpOta("flash write failed");return;}
    otaBytes+=u.currentSize;serviceStarted=millis();
  }else if(u.status==UPLOAD_FILE_END){
    if(httpOtaStarted){
      if(otaBytes<4096u||otaBytes!=u.totalSize||(otaExpected&&otaExpected!=otaBytes)){abortHttpOta("incomplete image");return;}
      httpOtaComplete=true;
    }
  }else if(u.status==UPLOAD_FILE_ABORTED){abortHttpOta("HTTP upload aborted");}
  yield();
}
void httpOtaDone(){
  if(!auth()){abortHttpOta("unauthorized");return;}
  noCache();
  if(!httpOtaComplete||!httpOtaStarted){server.send(400,"text/plain",otaResult);return;}
  if(Update.write(&otaLastByte,1)!=1||!Update.isFinished()||Update.hasError()){
    abortHttpOta("final flash write failed");server.send(500,"text/plain",otaResult);return;
  }
  if(!Update.end(false)){abortHttpOta("image finalization failed");server.send(500,"text/plain",otaResult);return;}
  httpOtaStarted=false;httpOtaComplete=false;otaResult="success";
  server.send(200,"text/plain","Update Success: Rebooting...");delay(200);server.client().stop();ESP.restart();
}
void resumeNormal(){
  if(!auth())return;
  if(server.arg("csrf")!=csrfToken){server.send(403,"text/plain","Session expired");return;}
  leaveService();server.sendHeader("Location","/");server.send(303,"text/plain","Resuming");
}
void unavailable(){server.send(503,"text/plain","Recovery mode active; resume normal operation first.");}

bool parseNumber(const String& value, uint8_t minimum, uint8_t maximum, uint8_t& out) {
  if (value.length() == 0 || value.length() > 3) return false;
  for (unsigned int i = 0; i < value.length(); ++i) if (value[i] < '0' || value[i] > '9') return false;
  long number = value.toInt();
  if (number < minimum || number > maximum) return false;
  out = static_cast<uint8_t>(number);
  return true;
}

void displaySetup(bool settings=false) {
  if(!auth())return;
  noCache();
  if(server.arg("csrf")!=csrfToken){server.send(403,"text/plain","Session expired");return;}
  uint8_t mode=displayConfig.mode,zone=displayConfig.zone,brightness=displayConfig.brightness,language=displayConfig.language;
  if(settings){
    if(!parseNumber(server.arg("brightness"),BRIGHTNESS_MIN,BRIGHTNESS_MAX,brightness)||
       !parseNumber(server.arg("zone"),0,ZONE_COUNT-1,zone)||
       !parseNumber(server.arg("language"),0,1,language)){
      server.send(400,"text/plain","Invalid settings");return;
    }
  }else if(!parseNumber(server.arg("mode"),MODE_CLOCK,MODE_SKY,mode)||!modeValid(mode)){
    server.send(400,"text/plain","Invalid screen");return;
  }
  const bool zoneChanged=zone!=displayConfig.zone;
  if(!saveDisplayConfig(brightness,mode,zone,language)){
    server.send(500,"text/plain","Cannot save display settings");return;
  }
  aap_face::english=language==1;calendarFace.reset();currentPage="";
  if(!settings)gifPaused=false;
  if(settings)applyBrightness();
  if(zoneChanged&&WiFi.status()==WL_CONNECTED)syncClock();
  resetSlides();
  server.sendHeader("Location",settings?"/settings":"/");
  server.send(303,"text/plain","Saved");
}

void weatherSetup(){
  if (!auth()) return;
  noCache();
  if(server.arg("csrf")!=csrfToken){server.send(403,"text/plain","Session expired");return;}
  const String city=server.arg("city"),latS=server.arg("lat"),lonS=server.arg("lon");
  char *a=nullptr,*b=nullptr;float lat=strtof(latS.c_str(),&a),lon=strtof(lonS.c_str(),&b);
  if(!city.length()||city.length()>47||a==latS.c_str()||b==lonS.c_str()||*a||*b||!aap_weather::coords(lat,lon)){
    server.send(400,"text/plain","Invalid city or coordinates");return;
  }
  uint8_t minutes=0;
  if(!parseNumber(server.arg("interval"),5,60,minutes)||!aap_weather::intervalValid(minutes)){server.send(400,"text/plain","Invalid refresh interval");return;}
  if(!aap_weather::save(lat,lon,city,minutes)){server.send(500,"text/plain","Cannot save weather settings");return;}
  server.sendHeader("Location","/settings#weather");server.send(303,"text/plain","Saved");
}

void browserWeather(){
  if (!auth()) return;
  noCache();
  if(server.arg("csrf")!=csrfToken){server.send(403,"text/plain","Session expired");return;}
  const float lat=server.arg("lat").toFloat(),lon=server.arg("lon").toFloat();
  if(!aap_weather::coords(lat,lon)||!aap_weather::receiveBrowser(server.arg("data"),lat,lon)){server.send(400,"text/plain","Invalid weather");return;}
  server.send(200,"text/plain","OK");
}
void wifiSetup() {
  if (!auth()) return;
  noCache();
  if (!apActive || server.client().localIP() != WiFi.softAPIP()) {
    server.send(403, F("text/plain"), F("Wi-Fi setup is only available via the protected device access point."));
    return;
  }
  const String ssid = server.arg("ssid"), psk = server.arg("psk");
  if (server.arg("csrf") != csrfToken) {
    server.send(403, F("text/plain"), F("Session expired. Reload the settings page and try again."));
    return;
  }
  if (ssid.length() == 0 || ssid.length() > 32 ||
      (psk.length() != 0 && (psk.length() < 8 || psk.length() > 63))) {
    server.send(400, F("text/plain"), F("Invalid Wi-Fi settings."));
    return;
  }
  if (!saveConfig(ssid, psk)) {
    server.send(500, F("text/plain"), F("Settings could not be saved."));
    return;
  }
  server.send(200, F("text/plain"), F("Saved. The device will try to connect. Check its screen for the LAN IP."));
  beginConnect();
}

#include "album_routes.inc"

void status() {
  if (!auth()) return;
  noCache();
  String json;
  if(!json.reserve(2320)){server.send(503,"text/plain","Low RAM");return;}
  json = F("{\"firmware\":\"AAP\",\"version\":\"" AAP_VERSION "\",\"chip\":\"ESP8266\",\"flash_bytes\":");
  json += ESP.getFlashChipRealSize();
  json += F(",\"display_rotation\":"); json += TFT_ROTATION;
  json+=aap_face::english?F(",\"language\":\"en\""):F(",\"language\":\"ru\"");
  json += F(",\"brightness\":"); json += displayConfig.brightness;
  json += F(",\"screen\":\""); json += modeName(displayConfig.mode);
  json += F("\",\"active_screen\":\"");json+=modeName(actualMode);
  json += F("\",\"timezone\":\""); json += ZONES[displayConfig.zone].label;
  json += F("\",\"time_synced\":"); json += clockReady() ? "true" : "false";
  json += F(",\"reset_reason\":\"");json+=ESP.getResetReason();json+='"';
  json += F(",\"cpu_mhz\":");json+=ESP.getCpuFreqMHz();
  json += F(",\"wifi_sleep_mode\":");json+=int(WiFi.getSleepMode());
  json += F(",\"wifi_rssi_dbm\":");json+=wifiRssi;
  json += F(",\"wifi_signal_level\":");json+=aap_face::signalLevel(wifiRssi);
  json += F(",\"dial_pixels_sent\":");json+=calendarFace.pixelsSent();
  json += F(",\"free_heap\":"); json += ESP.getFreeHeap();
  json += F(",\"max_free_block\":");json+=ESP.getMaxFreeBlockSize();
  json += F(",\"clock_buffers\":");json+=calendarFace.ready()?"true":"false";
  json += F(",\"maintenance\":");json+=maintenance()?"true":"false";
  json += F(",\"startup_window\":");json+=startupWindow?"true":"false";
  json += F(",\"crash_recovery\":");json+=crashRecovery?"true":"false";
  json += F(",\"boot_faults\":");json+=faultCount;
  json += F(",\"graphics_ready\":");json+=graphicsReady?"true":"false";
  json += F(",\"heap_low\":");json+=heapLow==UINT32_MAX?ESP.getFreeHeap():heapLow;
  json += F(",\"block_low\":");json+=blockLow==UINT32_MAX?ESP.getMaxFreeBlockSize():blockLow;
  json += F(",\"ota_heap\":");json+=otaHeap;
  json += F(",\"ota_block\":");json+=otaBlock;
  json += F(",\"ota_bytes\":");json+=otaBytes;
  json += F(",\"ota_error_code\":");json+=otaError;
  json += F(",\"ota_result\":\"");json+=otaResult;json+='"';
  json += F(",\"arduino_ota\":");json+=otaUdpActive?"true":"false";
  json += F(",\"sketch_bytes\":"); json += ESP.getSketchSize();
  json += F(",\"free_sketch_bytes\":"); json += ESP.getFreeSketchSpace();
  json += F(",\"uptime_seconds\":"); json += millis() / 1000;
  json += F(",\"lan_ip\":\""); json += WiFi.localIP().toString();
  json += F("\",\"setup_ap\":"); json += apActive ? "true" : "false";
  json += F(",\"weather_valid\":");json += aap_weather::data.valid?"true":"false";
  json += F(",\"weather_status\":\"");json+=aap_weather::state;json+='"';
  json+=F(",\"weather_interval_min\":");json+=aap_weather::intervalMinutes;
  if(aap_weather::data.valid){json+=F(",\"temperature\":");json+=aap_weather::data.temp;json+=F(",\"weather_low\":");json+=aap_weather::data.low;json+=F(",\"weather_high\":");json+=aap_weather::data.high;json+=F(",\"humidity\":");json+=aap_weather::data.humidity;json+=F(",\"wind_m_s\":");json+=String(aap_weather::data.wind,1);}
  json+=F(",\"weather_direct_status\":\"");json+=aap_weather::directState;json+='\"';
  json+=F(",\"weather_source\":\"");json+=aap_weather::source;json+='\"';
  json+=F(",\"pressure_mmhg\":");json+=aap_weather::data.valid?aap_weather::data.pressure:-1;
  json+=F(",\"wind_direction_deg\":");json+=aap_weather::data.valid?aap_weather::data.direction:-1;
  json+=F(",\"forecast_valid\":");json+=aap_weather::forecast.valid?"true":"false";
  json+=F(",\"weather_age_seconds\":");if(aap_weather::data.valid)json+=aap_weather::ageSeconds();else json+="null";
  json+=F(",\"gif_fs_ready\":");json+=fsReady?"true":"false";
  json+=F(",\"gif_paused\":");json+=gifPaused?"true":"false";
  json+=F(",\"gif_failures\":");json+=gifFailures;
  json+=F(",\"gif_waiting\":");json+=gifWaiting?"true":"false";
  json+=F(",\"gif_web_stops\":");json+=gifWebStops;
  json+=F(",\"gif_ram_retries\":");json+=gifRamRetries;
  json+=F(",\"gif_low_heap_stops\":");json+=gifLowHeapStops;
  json+=F(",\"gif_last_low_heap\":");json+=gifLastLowHeap;
  json+=F(",\"gif_slot\":");json+=player.slot;
  json+=F(",\"gif_heap_before\":");json+=player.heapBefore;
  json+=F(",\"gif_heap_after\":");json+=player.heapAfter;
  json+=F(",\"gif_block_before\":");json+=player.blockBefore;
  json+=F(",\"gif_block_after\":");json+=player.blockAfter;
  json+=F(",\"gif_error\":\"");json+=player.error;json+='"';
  json+=F(",\"gif_cpu_mhz\":");json+=gifCpuMHz;
  json+=F(",\"gif_draw_us\":");json+=player.lastDrawUs;
  json+=F(",\"gif_wide_dictionary\":");json+=player.wideDictionary()?"true":"false";
  json+=F(",\"animation_format\":");json+=player.active()?"\"GIF\"":"null";
  json+=F(",\"gif_lzw_short\":");json+=player.active()&&player.lastShort?"true":"false";
  json+=F(",\"gif_promotions\":");json+=player.promotions;
  json+=F(",\"gif_read_bytes\":");json+=player.active()?player.readCapacity():0u;
  json+=F(",\"gif_lzw_extended\":");json+=player.extendedLzw?"true":"false";
  json+=F(",\"gif_single_pass\":");json+=player.singlePass?"true":"false";
  json+=F(",\"gif_long_phrases\":");json+=player.lastExtended;
  json+=F(",\"gif_spi_rows\":");json+=unsigned(aap_spi::overlapEnabled?(player.groupRows?4:1):0);
  json+=F(",\"gif_pipelined\":");json+=player.active()&&player.lastOverlap?"true":"false";
  json+=F(",\"gif_lzw_io_us\":");json+=player.lastDecodeUs;
  json+=F(",\"gif_flash_us\":");json+=player.lastReadUs;
  json+=F(",\"gif_flash_reads\":");json+=player.lastReadCalls;
  json+=F(",\"gif_expand_us\":");json+=player.lastExpandUs;
  json+=F(",\"gif_avg_fps\":");json+=String(player.averageFps(),2);
  json+=F(",\"gif_frames\":");json+=player.framesPlayed;
  json+=F(",\"gif_late_frames\":");json+=player.lateFrames;
  json+=F(",\"gif_decode_ms\":");json+=player.lastDecodeMs;
  json+=F(",\"gif_period_ms\":");json+=player.lastPeriodMs;
  json+=F(",\"gif_target_ms\":");json+=player.lastTargetMs;
  json+=F(",\"gif_frame_pixels\":");json+=player.lastFramePixels;
  json+=F(",\"gif_fps\":");if(player.lastPeriodMs)json+=String(1000.0f/player.lastPeriodMs,1);else json+="null";
  json+=F(",\"carousel_interval_s\":");json+=(actualMode==MODE_GIF?gifSeconds(gifSlot):timings.screen[carIndex]);
  json+=F(",\"album_size_kib\":");json+=timings.volume?2024:1000;
  json+=F(",\"http_slow_responses\":");json+=httpSlowResponses;
  json+=F(",\"http_page_aborts\":");json+=httpAborts;
  json+=F(",\"http_stalls\":");json+=httpStalls;
  json+=F(",\"http_peer_closed\":");json+=httpPeerClosed;
  json+=F(",\"http_length_errors\":");json+=httpLengthErrors;
  json+=F(",\"http_ack_timeouts\":");json+=httpAckTimeouts;
  json+=F(",\"http_busy\":");json+=httpBusy;
  json+=F(",\"tcp_mss\":");json+=WEB_SEGMENT;
  json+=F(",\"http_no_room_polls\":");json+=httpNoRoom;
  json+=F(",\"http_zero_writes\":");json+=httpWriteZero;
  json+=F(",\"http_delivery_max_ms\":");json+=httpDeliveryMax;
  json+=F(",\"radio_wake_errors\":");json+=radioWakeErrors;
  json+=F(",\"http_max_ms\":");json+=httpMaxMs;
  json+=F(",\"loop_gap_max_ms\":");json+=loopGapMaxMs;
  json += '}';
  // JSON already exists in RAM. Send its exact length without chunk framing.
  webPage.json(json);
}
} // namespace

void setup() {
  Serial.begin(115200);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH); // active-low; keep off until display initialised
  faultCount=aap_recovery::bootFaults();crashRecovery=faultCount>=2u;
  // Reserve the pre-display recovery window for a watchdog/exception reset.
  startupWindow=faultCount>0u;
  snprintf(apName, sizeof(apName), "AAP-SmallTV-%06X", ESP.getChipId());
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  snprintf(csrfToken, sizeof(csrfToken), "%08lx%08lx%08lx%08lx",
           static_cast<unsigned long>(ESP.random()), static_cast<unsigned long>(ESP.random()),
           static_cast<unsigned long>(ESP.random()), static_cast<unsigned long>(ESP.random()));
  WiFi.hostname("aap-smalltv");
  WiFi.setAutoReconnect(true);
  haveConfig = loadConfig();
#ifdef AAP_PUBLIC_BUILD
  loadPublicPassword();
#endif
  loadDisplayConfig();
  aap_face::english=displayConfig.language==1;
  if(faultCount&&(displayConfig.mode==MODE_GIF||displayConfig.mode==MODE_CAROUSEL)){gifPaused=true;player.error="Previous reset";}
  aap_weather::load();
  loadAlbum();

  if (haveConfig) beginConnect(); else beginAP();
  offlineSince = millis();

  server.on("/app.webmanifest",HTTP_GET,[]{
    server.sendHeader("Cache-Control","public, max-age=86400");
    server.send_P(200,PSTR("application/manifest+json"),PSTR(R"AAP({"name":"AAP SmallTV Ultra","short_name":"SmallTV","start_url":"/","scope":"/","display":"fullscreen","background_color":"#eef4fa","theme_color":"#eef4fa","icons":[{"src":"/icon192.png","sizes":"192x192","type":"image/png"},{"src":"/icon512.png","sizes":"512x512","type":"image/png"}]})AAP"));
  });
  server.on("/mobile.js",HTTP_GET,[]{webPage.asset(UI_GZ,sizeof(UI_GZ));});
  server.on("/icon192.png",HTTP_GET,[]{webPage.icon(ICON192,sizeof(ICON192));});
  server.on("/icon512.png",HTTP_GET,[]{webPage.icon(ICON512,sizeof(ICON512));});
  server.on("/favicon.ico",HTTP_GET,[]{server.keepAlive(false);server.send(204,"text/plain","");});
  server.on("/", HTTP_GET, root);
  server.on("/wifi", HTTP_POST, wifiSetup);
  server.on("/display",HTTP_POST,[]{if(maintenance())unavailable();else displaySetup();});
  server.on("/settings",HTTP_GET,settingsPage);
  server.on("/settings",HTTP_POST,[]{if(maintenance())unavailable();else displaySetup(true);});
  server.on("/weather",HTTP_GET,[]{server.sendHeader("Location","/settings#weather");server.send(303,"text/plain","Moved");});
  server.on("/weather",HTTP_POST,[]{if(maintenance())unavailable();else weatherSetup();});
  server.on("/weather/data",HTTP_POST,[]{if(maintenance())unavailable();else browserWeather();});
  server.on("/status.json", HTTP_GET, status);
  server.on("/perf.json",HTTP_GET,[]{
    if(!auth())return;
    noCache();
    char out[576];
    const int n=snprintf_P(out,sizeof(out),PSTR("{\"version\":\"" AAP_VERSION "\",\"active\":%s,\"cpu_mhz\":%u,\"spi_requested_mhz\":%u,\"frames\":%u,\"late\":%u,\"period_ms\":%u,\"target_ms\":%u,\"draw_us\":%u,\"lzw_io_us\":%u,\"flash_us\":%u,\"expand_us\":%u,\"free_heap\":%u,\"fifo16\":%s,\"deadline\":%s,\"wifi_at_ms\":%u,\"sync_start_ms\":%u,\"ntp_at_ms\":%u,\"wifi_drops\":%u,\"changes\":%u,\"gap_ms\":%u,\"max_gap_ms\":%u}"),
      player.active()?"true":"false",unsigned(gifCpuMHz),gifTurbo?40u:32u,
      unsigned(player.framesPlayed),unsigned(player.lateFrames),unsigned(player.lastPeriodMs),
      unsigned(player.lastTargetMs),unsigned(player.lastDrawUs),unsigned(player.lastDecodeUs),unsigned(player.lastReadUs),unsigned(player.lastExpandUs),unsigned(ESP.getFreeHeap()),
      player.fastFifo?"true":"false",gifDeadline?"true":"false",unsigned(firstWifiMs),unsigned(firstSyncStartMs),unsigned(firstNtpMs),unsigned(wifiDrops),
      unsigned(albumChanges),unsigned(lastGapMs),unsigned(maxGapMs));
    if(n<0||size_t(n)>=sizeof(out)){server.send(500,"text/plain","Metrics overflow");return;}
    server.send(200,"application/json",out);
  });
  server.on("/carousel",HTTP_GET,[]{if(maintenance())unavailable();else carouselPage();});
  server.on("/album",HTTP_GET,[]{if(maintenance())unavailable();else albumPage();});
  server.on("/album/gif.js",HTTP_GET,[]{if(maintenance()){unavailable();return;}if(auth()){holdGifForWeb();webPage.asset(GIF_GZ,sizeof(GIF_GZ));}});
  server.on("/weather.js",HTTP_GET,[]{if(maintenance()){unavailable();return;}if(auth()){holdGifForWeb();webPage.asset(WEATHER_GZ,sizeof(WEATHER_GZ));}});
  server.on("/album/init",HTTP_POST,[]{if(maintenance())unavailable();else initAlbum();});
  server.on("/carousel",HTTP_POST,[]{if(maintenance())unavailable();else carouselSettings();});
  server.on("/album/settings",HTTP_POST,[]{if(maintenance())unavailable();else albumSettings();});
  server.on("/album/delete",HTTP_POST,[]{if(maintenance())unavailable();else deleteAlbum();});
  server.on("/album/file",HTTP_GET,[]{if(maintenance())unavailable();else viewGif();});
  server.on("/album/upload",HTTP_POST,[]{if(maintenance())unavailable();else albumUploadDone();},[]{if(!maintenance())albumUpload();});
  server.on("/v.json", HTTP_GET, [] {
    noCache();
    server.send(200, F("application/json"), F("{\"m\":\"SmallTV-Ultra\",\"v\":\"AAP-" AAP_VERSION "\"}"));
  });
  // Legacy bookmarks share the authenticated dashboard. No tuning POST.
  server.on("/gif-cpu",HTTP_GET,root);
  server.on("/update",HTTP_GET,updatePage);
  server.on("/service",HTTP_POST,[]{
    if(!auth())return;
    if(server.arg("csrf")!=csrfToken){server.send(403,"text/plain","Session expired");return;}
    enterService();
    server.sendHeader("Location","/");server.send(303,"text/plain","ArduinoOTA enabled");
  });
  server.on("/update",HTTP_POST,httpOtaDone,httpOtaUpload);
  server.on("/resume",HTTP_POST,resumeNormal);
  server.addHook([](const String& method, const String& uri, WiFiClient* client, auto) {
    wakeWebRadio();
    if(client&&method=="GET")client->setNoDelay(true);
    markTraffic();
    if(uri!="/status.json"&&uri!="/perf.json"&&uri!="/v.json"&&uri!="/favicon.ico"&&
       !(method=="GET"&&(uri=="/"||uri=="/settings"||uri=="/weather"||uri=="/gif-cpu"||uri=="/update"||uri=="/weather.js"||uri=="/album/gif.js"||uri=="/mobile.js"||uri=="/app.webmanifest"||uri=="/icon192.png"||uri=="/icon512.png"))){
      holdGifForWeb();releaseGif();httpQuietUntil=millis()+250u;
    }
    if(uri=="/album/upload"&&method=="POST"){
      calendarFace.release();aap_weather::cancel();currentPage="";
    }
    if(uri=="/update"&&method=="POST"){
      webPage.cancel();
      // Free memory before multipart parser allocates HTTPUpload. Do not
      // latch service mode until the upload handler has authenticated.
      calendarFace.release();aap_weather::cancel();currentPage="";
      httpOtaSeen=false;httpOtaStarted=false;httpOtaComplete=false;otaResult="waiting for upload";
    }
    return ESP8266WebServer::CLIENT_REQUEST_CAN_CONTINUE;
  });
  ArduinoOTA.setHostname("aap-smalltv");ArduinoOTA.setPassword(DEVICE_PASSWORD);
  ArduinoOTA.onStart([]{
    otaBytes=0;otaError=0;otaHeap=ESP.getFreeHeap();otaBlock=ESP.getMaxFreeBlockSize();
    if(ArduinoOTA.getCommand()!=U_FLASH){Update.end(false);otaResult="filesystem OTA rejected";return;}
    otaResult="receiving ArduinoOTA image";serviceStarted=millis();
  });
  ArduinoOTA.onProgress([](unsigned int done,unsigned int){if(ArduinoOTA.getCommand()==U_FLASH){otaBytes=done;serviceStarted=millis();}});
  ArduinoOTA.onError([](ota_error_t error){
    // AUTH errors arrive from UDP receive context: never touch the updater
    // or radio there (HTTP may be handling a request).
    if(error==OTA_AUTH_ERROR)return;
    otaError=Update.getError();
    if(otaResult!=nullptr&&strcmp(otaResult,"filesystem OTA rejected")!=0)otaResult="ArduinoOTA failed";
    if(Update.isRunning()&&(!Update.isFinished()||Update.hasError()))Update.end(false);
    restoreOtaSleep();
  });
  ArduinoOTA.onEnd([]{otaResult="success";});
  settimeofday_cb([](bool from_sntp) { if(from_sntp){if(!firstNtpMs)firstNtpMs=millis();markTraffic();} });
  server.begin();
  Serial.println(PRODUCT);
}

void loop() {
  const uint32_t httpStart=millis();
  if(lastHttpEnd)loopGapMaxMs=std::max(loopGapMaxMs,uint32_t(httpStart-lastHttpEnd));
  webPage.pump();
  server.handleClient();
  webPage.pump();
  lastHttpEnd=millis();
  // A stalled browser must not continually extend the GIF restart delay.
  if(gifWebRequest){gifWebRequest=false;if(gifWaiting)gifWaitStarted=lastHttpEnd;}
  httpMaxMs=std::max(httpMaxMs,uint32_t(lastHttpEnd-httpStart));
  // ESPWebServer parses the entire multipart request synchronously. If it
  // returns without the final POST handler, never leave an updater pending.
  if(httpOtaStarted)abortHttpOta("HTTP transfer interrupted");
  const uint32_t now = millis();
  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected != wasConnected) {
    wasConnected = connected;
    if (connected) { if(!firstWifiMs)firstWifiMs=now; connectedSince = now; connectPending = false; wifiRssi=WiFi.RSSI();lastRssiAt=now;clockSyncPending=true; }
    else { if(firstWifiMs)++wifiDrops; offlineSince = now;wifiRssi=-127; }
  }
  if (!connected && connectPending && now - connectStarted >= CONNECT_TIMEOUT) {
    connectPending = false;
    beginAP();
  }
  if (!connected && !apActive && !connectPending && now - offlineSince >= CONNECT_TIMEOUT) beginAP();
  if (connected && apActive && now - connectedSince >= KEEP_AP_MS) {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apActive = false;
  }
  if(connected&&now-lastRssiAt>=2000u){lastRssiAt=now;wifiRssi=WiFi.RSSI();}
  if(now-lastHeapSample>=500u||heapLow==UINT32_MAX){
    lastHeapSample=now;heapLow=std::min(heapLow,ESP.getFreeHeap());blockLow=std::min(blockLow,ESP.getMaxFreeBlockSize());
  }
  if(startupWindow&&!networkWindowStarted&&(connected||apActive)){networkWindowStarted=true;windowStarted=now;otaSleep=WiFi.getSleepMode();}
  if(startupWindow&&networkWindowStarted&&now-windowStarted>=aap_recovery::BOOT_WINDOW_MS)startupWindow=false;
  if(serviceMode&&now-serviceStarted>=aap_recovery::SERVICE_WINDOW_MS){serviceMode=false;if(normalStarted&&!stableRecorded)normalStartedAt=now;}
  if(maintenance()){
    if((connected||apActive)&&!otaUdpActive){ArduinoOTA.begin(false);otaUdpActive=true;}
    if(otaUdpActive)ArduinoOTA.handle();
    // No SPI transactions or filesystem initialization while servicing OTA.
    delay(webPage.busy()?1:10);return;
  }
  if(otaUdpActive){ArduinoOTA.end();otaUdpActive=false;}
  if(webAwake&&!webPage.busy()&&now-lastWebActivity>=15000u){
    if(WiFi.setSleepMode(idleSleep))webAwake=false;
    else{++radioWakeErrors;lastWebActivity=now;}
  }
  if(!normalStarted){
    normalStarted=true;normalStartedAt=now;
    tft.init(240,240,SPI_MODE3);tft.setRotation(TFT_ROTATION);tft.invertDisplay(true);tft.setTextWrap(false);
    analogWriteRange(1023);analogWriteFreq(22000);applyBrightness();graphicsReady=true;
    fsReady=selectVolume(timings.volume)&&LittleFS.begin();
    if(fsReady){
      LittleFS.remove("/aap-upload.tmp");
      if(albumConfig.slot&&!aap_gif::exists(albumConfig.slot))albumConfig.slot=0;
    }
    currentPage="";
  }
  if(connected&&clockSyncPending){syncClock();clockSyncPending=false;}
#ifdef AAP_PUBLIC_BUILD
  if(passwordCreated&&now-normalStartedAt<30000u){
    if(currentPage!="PAIR"){
      tft.fillScreen(ST77XX_BLACK);
      line(42,"AAP PUBLIC BUILD",ST77XX_CYAN,2);
      line(90,aap_face::tr("Логин: aap","Web login: aap"),ST77XX_WHITE,2);
      line(126,DEVICE_PASSWORD,ST77XX_YELLOW,2);
      line(176,aap_face::tr("Сохраните пароль","Save this password"),ST77XX_WHITE);
      currentPage="PAIR";
    }
    delay(10);return;
  }
#endif
  if(!stableRecorded&&now-normalStartedAt>=aap_recovery::STABLE_MS){stableRecorded=true;faultCount=0;aap_recovery::store(0);}
  if(albumReceiving()){delay(1);return;}
  if(httpQuietUntil&&int32_t(now-httpQuietUntil)<0){delay(1);return;}
  httpQuietUntil=0;
  // Do not tear down the LZW dictionary for a timer-driven weather retry.
  const bool gifOnly=displayConfig.mode==MODE_GIF&&!gifPaused;
  if(!gifOnly&&actualMode!=MODE_GIF&&connected&&!apActive&&clockReady()&&now-connectedSince>=5000&&
     aap_weather::phase==aap_weather::IDLE&&(!aap_weather::attempted||now-aap_weather::attemptedAt>=(aap_weather::data.valid?aap_weather::intervalMs():120000u)))releaseGif();
  if(aap_weather::poll(!gifOnly&&actualMode!=MODE_GIF&&connected&&!apActive&&clockReady()&&now-connectedSince>=5000))markTraffic();
  // While a GIF frame is being decoded, run the next bounded work slice
  // immediately after servicing HTTP/weather. Retain the slow clock path.
  if (player.decoding() || now - lastRenderAt >= (actualMode==MODE_GIF?(player.active()?1u:20u):90u)) {
    lastRenderAt = now;
    renderDisplay();
  }
  // Only yield through the final millisecond or when already late.
  // Never spin here: each pass services HTTP and tick() checks the real deadline.
  const bool nearFrame=gifDeadline&&actualMode==MODE_GIF&&player.active()&&
                       !webPage.busy()&&player.dueNow(millis()+1u);
  if(player.decoding()||nearFrame)yield();
  else delay((webPage.busy()||actualMode==MODE_GIF)?1:10);
}
