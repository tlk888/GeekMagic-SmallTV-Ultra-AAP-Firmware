#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPUpdateServer.h>
#include <time.h>
#include <coredecls.h>
#include "calendar_face.h"
#include "weather_service.h"

#define AAP_VERSION "0.3.4"

namespace {
constexpr char PRODUCT[] = "GeekMagic SmallTV Ultra AAP Custom Firmware";
constexpr char VERSION[] = AAP_VERSION;
constexpr char ADMIN[] = "aap";
char DEVICE_PASSWORD[11]={};
bool passwordCreated=false;

constexpr uint8_t TFT_CS = 15, TFT_DC = 0, TFT_RST = 2, TFT_BL = 5;
constexpr uint8_t TFT_ROTATION = 2;  // 180 degrees; correct upside-down report on PCB 20260206
constexpr uint32_t CONFIG_MAGIC = 0x41415031;
constexpr uint32_t CONNECT_TIMEOUT = 25000;
constexpr uint32_t KEEP_AP_MS = 5000;
constexpr uint32_t DISPLAY_MAGIC = 0x41415032;
constexpr int DISPLAY_CONFIG_OFFSET = 128;
constexpr uint8_t BRIGHTNESS_MIN = 10, BRIGHTNESS_MAX = 75;
constexpr uint8_t MODE_CLOCK = 0, MODE_SYSTEM = 1;
constexpr uint8_t DEFAULT_ZONE = 1;
Adafruit_ST7789 tft(TFT_CS, TFT_DC, TFT_RST);
ESP8266WebServer server(80);
ESP8266HTTPUpdateServer updater;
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
  uint8_t brightness, mode, zone, reserved;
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

uint32_t checksum(const Config& c) {
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&c);
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < offsetof(Config, checksum); ++i) h = (h ^ p[i]) * 16777619u;
  return h;
}

// Public images never include a private header. Bytes 244..255 were unused.
static_assert(DISPLAY_CONFIG_OFFSET+sizeof(DisplayConfig)<=244,"Password overlaps display");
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
bool loadConfig() {
  EEPROM.begin(256);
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
         c.mode <= MODE_SYSTEM && c.zone < ZONE_COUNT;
}

void loadDisplayConfig() {
  DisplayConfig stored{};
  EEPROM.get(DISPLAY_CONFIG_OFFSET, stored);
  if (stored.mode==2 && stored.magic==DISPLAY_MAGIC && stored.checksum==displayChecksum(stored)) { stored.mode=MODE_CLOCK; stored.checksum=displayChecksum(stored); }
  if (displayConfigValid(stored)) displayConfig = stored;
  else displayConfig.checksum = displayChecksum(displayConfig);
}

bool saveDisplayConfig(uint8_t brightness, uint8_t mode, uint8_t zone) {
  if (displayConfig.brightness == brightness && displayConfig.mode == mode && displayConfig.zone == zone) return true;
  DisplayConfig next{DISPLAY_MAGIC, brightness, mode, zone, 0, 0};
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

void syncClock() {
  configTime(ZONES[displayConfig.zone].rule, "pool.ntp.org", "time.cloudflare.com");
}

bool clockReady() { return time(nullptr) >= 1577836800; }

void line(int y, const String& value, uint16_t color, uint8_t size = 1) {
  tft.setCursor(12, y);
  tft.setTextSize(size);
  tft.setTextColor(color, ST77XX_BLACK);
  tft.print(value);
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
  line(61, String("Version ") + VERSION, ST77XX_WHITE);
  line(83, online ? "LAN CONNECTED" : apActive ? "SETUP ACCESS POINT" : "CONNECTING...", online ? ST77XX_GREEN : ST77XX_YELLOW);
  if (apActive) line(100, String("WiFi: ") + apName, ST77XX_WHITE);
  line(118, ip, ST77XX_CYAN, 2);
  if (apActive) {
    line(150, "Web login: aap", ST77XX_WHITE);
    line(168, "Device password:", ST77XX_WHITE);
    line(184, DEVICE_PASSWORD, ST77XX_YELLOW, 2);
  } else {
    line(150, "ESP8266 / 4 MB FLASH", ST77XX_WHITE);
    line(168, String("Free RAM: ") + ESP.getFreeHeap() + " B", ST77XX_WHITE);
    line(186, String("Brightness: ") + displayConfig.brightness + "%", ST77XX_WHITE);
  }
  line(219, "OTA: /update", ST77XX_GREEN);
}

void centerText(int y, const char* value, uint8_t size, uint16_t color) {
  int x = (240 - static_cast<int>(strlen(value)) * 6 * size) / 2;
  tft.setCursor(x > 0 ? x : 0, y);
  tft.setTextSize(size);
  tft.setTextColor(color, ST77XX_BLACK);
  tft.print(value);
}

void renderDisplay() {
  if (WiFi.status() != WL_CONNECTED || apActive || displayConfig.mode == MODE_SYSTEM) showStatus();
  else if (!clockReady() || !calendarFace.ready()) { if(currentPage!="SYNC"){currentPage="SYNC";tft.fillScreen(ST77XX_BLACK);centerText(90,calendarFace.ready()?"SYNCING NTP...":"DISPLAY MEMORY ERROR",1,ST77XX_WHITE);centerText(115,WiFi.localIP().toString().c_str(),1,ST77XX_GREEN);} }
  else {
    time_t now=time(nullptr);
    struct tm local{};
    if (!localtime_r(&now,&local)) return;
    if (currentPage!="CALENDAR") { calendarFace.reset(); currentPage="CALENDAR"; }
    calendarFace.render(tft,local,WiFi.localIP().toString(),millis(),trafficAt,trafficSeen,aap_weather::data,aap_weather::location.city);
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

void noCache() { server.sendHeader(F("Cache-Control"), F("no-store")); }

void root() {
  if (!auth()) return;
  noCache();
  String page;
  page.reserve(6400);
  page = F(
    "<!doctype html><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>AAP Custom Firmware</title><style>body{font:17px system-ui;max-width:620px;margin:0 auto;padding:18px;background:#10202a;color:#e8f4fa}*{box-sizing:border-box}h1{font-size:26px;margin:8px 0}h2{font-size:20px;margin-top:22px}form{background:#19303d;padding:16px;border-radius:14px}nav{display:flex;gap:12px;flex-wrap:wrap}"
    "a{color:#65dfd6}nav a{display:inline-flex;align-items:center;padding:12px;min-height:48px;background:#19303d;border-radius:10px;text-decoration:none}input,button,select{display:block;margin:10px 0;padding:12px;width:100%;min-height:50px;border:1px solid #456677;border-radius:9px;font:inherit;background:#10202a;color:#fff;touch-action:manipulation}button{background:#65dfd6;color:#10202a;border:0;font-weight:650}label{display:block;margin-top:12px}input[type=range]{accent-color:#65dfd6;padding:0;min-height:42px}output{color:#65dfd6}.choices{display:flex;gap:8px}.choices label{flex:1;position:relative;margin:0}.choices input{position:absolute;opacity:0;width:1px;min-height:1px;height:1px}.choices span{display:flex;align-items:center;justify-content:center;text-align:center;min-height:56px;padding:8px;border:1px solid #456677;border-radius:10px;cursor:pointer}.choices input:checked+span{background:#65dfd6;color:#10202a;font-weight:650}.choices input:focus-visible+span{outline:2px solid white}small{color:#b0c5d0}</style>"
    "<h1>AAP Custom Firmware</h1><p>GeekMagic SmallTV Ultra &middot; v" AAP_VERSION "</p>"
    "<nav><a href='/status.json'>Diagnostics</a><a href='/update'>Firmware OTA</a></nav>");
  page += F("<h2>Display</h2><form action='/display' method='post'><input type='hidden' name='csrf' value='");
  page += csrfToken;
  page += F("'><div class='choices' role='group' aria-label='Screen'><label><input type='radio' name='mode' value='0'");
  if(displayConfig.mode==MODE_CLOCK)page += F(" checked");
  page += F("><span>Calendar clock</span></label><label><input type='radio' name='mode' value='1'");
  if(displayConfig.mode==MODE_SYSTEM)page += F(" checked");
  page += F("><span>System information</span></label></div><label>Brightness (%) <input type='range' name='brightness' min='10' max='75' oninput=\"this.nextElementSibling.value=this.value+'%'\" value='");
  page += String(displayConfig.brightness);
  page += F("'><output>");page+=String(displayConfig.brightness);page+=F("%</output></label><label>Time zone <select name='zone'>");
  for (size_t i = 0; i < ZONE_COUNT; ++i) {
    page += F("<option value='"); page += String(i); page += '\'';
    if (displayConfig.zone == i) page += F(" selected");
    page += '>'; page += ZONES[i].label; page += F("</option>");
  }
  page += F("</select></label><button type='submit'>Apply display settings</button></form>");
  aap_weather::appendForm(page,csrfToken);
  if (apActive && server.client().localIP() == WiFi.softAPIP()) {
    page += F(
    "<h2>Device Wi-Fi setup</h2><p>Connect directly to the device's protected setup access point to configure its network.</p>"
    "<form action='/wifi' method='post'><input type='hidden' name='csrf' value='");
    page += csrfToken;
    page += F("'><label>Wi-Fi network name<input name='ssid' maxlength='32' required></label>"
    "<label>Wi-Fi password<input type='password' name='psk' maxlength='63' autocomplete='off'></label>"
    "<button type='submit'>Save device network</button></form>");
  }
  server.send(200, F("text/html; charset=utf-8"), page);
}

bool parseNumber(const String& value, uint8_t minimum, uint8_t maximum, uint8_t& out) {
  if (value.length() == 0 || value.length() > 3) return false;
  for (unsigned int i = 0; i < value.length(); ++i) if (value[i] < '0' || value[i] > '9') return false;
  long number = value.toInt();
  if (number < minimum || number > maximum) return false;
  out = static_cast<uint8_t>(number);
  return true;
}

void displaySetup() {
  if (!auth()) return;
  noCache();
  if (server.arg("csrf") != csrfToken) {
    server.send(403, F("text/plain"), F("Session expired. Reload the page and try again."));
    return;
  }
  uint8_t brightness, mode, zone;
  if (!parseNumber(server.arg("brightness"), BRIGHTNESS_MIN, BRIGHTNESS_MAX, brightness) ||
      !parseNumber(server.arg("mode"), MODE_CLOCK, MODE_SYSTEM, mode) ||
      !parseNumber(server.arg("zone"), 0, ZONE_COUNT - 1, zone)) {
    server.send(400, F("text/plain"), F("Invalid display settings."));
    return;
  }
  const bool zoneChanged = zone != displayConfig.zone;
  if (!saveDisplayConfig(brightness, mode, zone)) {
    server.send(500, F("text/plain"), F("Cannot save display settings."));
    return;
  }
  applyBrightness();
  if (zoneChanged && WiFi.status() == WL_CONNECTED) syncClock();
  currentPage = "";
  server.sendHeader(F("Location"), F("/"));
  server.send(303, F("text/plain"), F("Saved"));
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
  server.sendHeader("Location","/");server.send(303,"text/plain","Saved");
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

void status() {
  if (!auth()) return;
  noCache();
  String json;
  json.reserve(340);
  json = F("{\"firmware\":\"AAP\",\"version\":\"" AAP_VERSION "\",\"chip\":\"ESP8266\",\"flash_bytes\":");
  json += ESP.getFlashChipRealSize();
  json += F(",\"display_rotation\":"); json += TFT_ROTATION;
  json += F(",\"brightness\":"); json += displayConfig.brightness;
  json += F(",\"screen\":\""); json += displayConfig.mode == MODE_CLOCK ? "calendar" : "system";
  json += F("\",\"timezone\":\""); json += ZONES[displayConfig.zone].label;
  json += F("\",\"time_synced\":"); json += clockReady() ? "true" : "false";
  json += F(",\"reset_reason\":\"");json+=ESP.getResetReason();json+='"';
  json += F(",\"cpu_mhz\":");json+=ESP.getCpuFreqMHz();
  json += F(",\"wifi_sleep_mode\":");json+=int(WiFi.getSleepMode());
  json += F(",\"dial_pixels_sent\":");json+=calendarFace.pixelsSent();
  json += F(",\"free_heap\":"); json += ESP.getFreeHeap();
  json += F(",\"sketch_bytes\":"); json += ESP.getSketchSize();
  json += F(",\"free_sketch_bytes\":"); json += ESP.getFreeSketchSpace();
  json += F(",\"uptime_seconds\":"); json += millis() / 1000;
  json += F(",\"lan_ip\":\""); json += WiFi.localIP().toString();
  json += F("\",\"setup_ap\":"); json += apActive ? "true" : "false";
  json += F(",\"weather_valid\":");json += aap_weather::data.valid?"true":"false";
  json += F(",\"weather_status\":\"");json+=aap_weather::state;json+='"';
  json+=F(",\"weather_interval_min\":");json+=aap_weather::intervalMinutes;
  if(aap_weather::data.valid){json+=F(",\"temperature\":");json+=aap_weather::data.temp;json+=F(",\"weather_low\":");json+=aap_weather::data.low;json+=F(",\"weather_high\":");json+=aap_weather::data.high;json+=F(",\"humidity\":");json+=aap_weather::data.humidity;json+=F(",\"wind_m_s\":");json+=String(aap_weather::data.wind,1);}
  json += '}';
  server.send(200, F("application/json"), json);
}
} // namespace

void setup() {
  Serial.begin(115200);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH); // active-low; keep off until display initialised
  tft.init(240, 240, SPI_MODE3);
  tft.setRotation(TFT_ROTATION);
  tft.invertDisplay(true);
  tft.setTextWrap(false);
  analogWriteRange(1023);
  analogWriteFreq(22000);
  analogWrite(TFT_BL, 715); // keep conservative brightness until preferences load
  snprintf(apName, sizeof(apName), "AAP-SmallTV-%06X", ESP.getChipId());
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  snprintf(csrfToken, sizeof(csrfToken), "%08lx%08lx%08lx%08lx",
           static_cast<unsigned long>(ESP.random()), static_cast<unsigned long>(ESP.random()),
           static_cast<unsigned long>(ESP.random()), static_cast<unsigned long>(ESP.random()));
  WiFi.hostname("aap-smalltv");
  WiFi.setAutoReconnect(true);
  haveConfig = loadConfig();
  loadPublicPassword();
  loadDisplayConfig();
  aap_weather::load();
  applyBrightness();
  if (haveConfig) beginConnect(); else beginAP();
  offlineSince = millis();

  server.on("/", HTTP_GET, root);
  server.on("/wifi", HTTP_POST, wifiSetup);
  server.on("/display", HTTP_POST, displaySetup);
  server.on("/weather", HTTP_POST, weatherSetup);
  server.on("/weather/data", HTTP_POST, browserWeather);
  server.on("/status.json", HTTP_GET, status);
  server.on("/v.json", HTTP_GET, [] {
    server.send(200, F("application/json"), F("{\"m\":\"SmallTV-Ultra\",\"v\":\"AAP-" AAP_VERSION "\"}"));
  });
  updater.setup(&server, "/update", ADMIN, DEVICE_PASSWORD);
  server.addHook([](const String&, const String&, WiFiClient*, auto) {
    markTraffic();
    return ESP8266WebServer::CLIENT_REQUEST_CAN_CONTINUE;
  });
  settimeofday_cb([](bool from_sntp) { if(from_sntp) markTraffic(); });
  server.begin();
  Serial.println(PRODUCT);
  showStatus();
}

void loop() {
  server.handleClient();
  const uint32_t now = millis();
  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected != wasConnected) {
    wasConnected = connected;
    if (connected) { connectedSince = now; connectPending = false; syncClock(); }
    else offlineSince = now;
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
  static const uint32_t normalStartedAt=now;
  if(now-normalStartedAt>=30000u)passwordCreated=false;
  if(passwordCreated&&now-normalStartedAt<30000u){
    if(currentPage!="PAIR"){
      tft.fillScreen(ST77XX_BLACK);
      line(42,"AAP PUBLIC BUILD",ST77XX_CYAN,2);
      line(90,"Web login: aap",ST77XX_WHITE,2);
      line(126,DEVICE_PASSWORD,ST77XX_YELLOW,2);
      line(176,"Save this password",ST77XX_WHITE);
      currentPage="PAIR";
    }
    delay(10);return;
  }
  if (now - lastRenderAt >= 90) {
    lastRenderAt = now;
    renderDisplay();
  }
  if(aap_weather::poll(connected&&!apActive&&clockReady()&&now-connectedSince>=5000))markTraffic();
  delay(10);
}
