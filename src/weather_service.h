#pragma once
#include <lwip/dns.h>
#include <lwip/tcp.h>
#include <lwip/pbuf.h>
#include <EEPROM.h>
#include "calendar_face.h"

namespace aap_weather {
constexpr int OFFSET=160;
constexpr uint32_t MAGIC=0x41575031;
struct Config { uint32_t magic; float lat,lon; char city[48]; uint32_t checksum; };
constexpr int INTERVAL_OFFSET=224;
static_assert(OFFSET+sizeof(Config)<=INTERVAL_OFFSET,"Weather settings do not overlap refresh interval");
static_assert(INTERVAL_OFFSET+sizeof(uint32_t)<=256,"Weather interval fits EEPROM");
uint8_t intervalMinutes=15;
bool intervalValid(unsigned n){return n==5||n==10||n==15||n==30||n==60;}
uint32_t intervalMs(){return uint32_t(intervalMinutes)*60000u;}
Config location{MAGIC,40.4168f,-3.7038f,"Madrid",0};
aap_face::Weather data;
uint32_t attemptedAt=0;
bool attempted=false;
enum Phase { IDLE, DNS, CONNECTING, READING, COMPLETE, FAILED };
Phase phase=IDLE;
struct tcp_pcb* connection=nullptr;
uint32_t started=0, generation=0;
char response[4097];
size_t received=0;
const char* failure="network error";
void cancel(){
  ++generation;
  if(connection){struct tcp_pcb* p=connection;connection=nullptr;tcp_arg(p,nullptr);tcp_err(p,nullptr);tcp_recv(p,nullptr);tcp_abort(p);}
  phase=IDLE;
}

String state="waiting";
uint32_t checksum(const Config& c){
  uint32_t h=2166136261u;const uint8_t* p=reinterpret_cast<const uint8_t*>(&c);
  for(size_t i=0;i<offsetof(Config,checksum);++i)h=(h^p[i])*16777619u;
  return h;
}
bool coords(float lat,float lon){return isfinite(lat)&&isfinite(lon)&&lat>=-90&&lat<=90&&lon>=-180&&lon<=180;}
void load(){
  Config c{};EEPROM.get(OFFSET,c);
  if(c.magic==MAGIC&&c.city[47]==0&&c.city[0]&&coords(c.lat,c.lon)&&c.checksum==checksum(c))location=c;
  uint32_t setting=0;EEPROM.get(INTERVAL_OFFSET,setting);
  if((setting&0xffffff00u)==0x57495000u&&intervalValid(setting&255u))intervalMinutes=setting&255u;
}
bool save(float lat,float lon,const String& city,uint8_t minutes){
  Config c{};c.magic=MAGIC;c.lat=lat;c.lon=lon;city.toCharArray(c.city,sizeof c.city);
  c.checksum=checksum(c);EEPROM.put(OFFSET,c);EEPROM.put(INTERVAL_OFFSET,0x57495000u|minutes);
  if(!EEPROM.commit())return false;
  cancel();location=c;intervalMinutes=minutes;data.valid=false;++data.revision;attempted=false;state="waiting";return true;
}
bool number(const String& body,int start,const char* key,float& value,bool array=false){
  String term=String('"')+key+'"';int p=body.indexOf(term,start);
  if(p<0)return false;
  p=body.indexOf(':',p+term.length());if(p<0)return false;
  ++p;
  while(p<(int)body.length()&&isspace((unsigned char)body[p]))++p;
  if(array){if(body[p]!='[')return false;++p;}
  const char* raw=body.c_str()+p;char* end=nullptr;value=strtof(raw,&end);
  return end!=raw&&isfinite(value);
}
bool decode(const String& body){
  int current=body.indexOf("\"current\""),daily=body.indexOf("\"daily\"");
  if(current<0||daily<0)return false;
  float temp,lo,hi,code,day,humidity,wind;
  if(!number(body,current,"temperature_2m",temp)||!number(body,current,"weather_code",code)||
     !number(body,current,"is_day",day)||!number(body,daily,"temperature_2m_min",lo,true)||
     !number(body,daily,"temperature_2m_max",hi,true))return false;
  if(temp<-100||temp>80||lo<-100||hi>80||lo>hi||code<0||code>99)return false;
  data.temp=lroundf(temp);data.low=lroundf(lo);data.high=lroundf(hi);data.code=(int)code;data.day=day>=0.5;
  data.humidity=number(body,current,"relative_humidity_2m",humidity)&&humidity>=0&&humidity<=100?lroundf(humidity):-1;
  data.wind=number(body,current,"wind_speed_10m",wind)&&wind>=0&&wind<=150?wind:-1;
  data.valid=true;data.updated=millis();++data.revision;return true;
}
void onError(void*,err_t){connection=nullptr;failure="TCP error";phase=FAILED;}
err_t abortRequest(struct tcp_pcb* p,const char* why){
  connection=nullptr;failure=why;phase=FAILED;tcp_arg(p,nullptr);tcp_err(p,nullptr);tcp_recv(p,nullptr);tcp_abort(p);return ERR_ABRT;
}
err_t onReceive(void*,struct tcp_pcb* p,struct pbuf* packet,err_t e){
  if(e!=ERR_OK){if(packet)pbuf_free(packet);return abortRequest(p,"receive error");}
  if(!packet){
    response[received]=0;connection=nullptr;phase=COMPLETE;
    tcp_arg(p,nullptr);tcp_err(p,nullptr);tcp_recv(p,nullptr);
    if(tcp_close(p)!=ERR_OK){tcp_abort(p);return ERR_ABRT;}return ERR_OK;
  }
  if(received+packet->tot_len>sizeof(response)-1){pbuf_free(packet);return abortRequest(p,"response too large");}
  pbuf_copy_partial(packet,response+received,packet->tot_len,0);
  received+=packet->tot_len;response[received]=0;tcp_recved(p,packet->tot_len);pbuf_free(packet);
  return ERR_OK;
}
err_t onConnected(void*,struct tcp_pcb* p,err_t e){
  if(e!=ERR_OK)return abortRequest(p,"connect error");
  String req=F("GET /v1/forecast?latitude=");
  req+=String(location.lat,4);req+=F("&longitude=");req+=String(location.lon,4);
  req+=F("&current=temperature_2m,weather_code,is_day,relative_humidity_2m,wind_speed_10m&wind_speed_unit=ms&daily=temperature_2m_min,temperature_2m_max&timezone=auto&forecast_days=1 HTTP/1.0\r\nHost: api.open-meteo.com\r\nConnection: close\r\nAccept: application/json\r\nAccept-Encoding: identity\r\n\r\n");
  if(tcp_write(p,req.c_str(),req.length(),TCP_WRITE_FLAG_COPY)!=ERR_OK)return abortRequest(p,"send error");
  phase=READING;tcp_output(p);return ERR_OK;
}
void onDNS(const char*,const ip_addr_t* ip,void* arg){
  if(phase!=DNS||reinterpret_cast<uintptr_t>(arg)!=generation)return;
  if(!ip){failure="DNS error";phase=FAILED;return;}
  connection=tcp_new();
  if(!connection){failure="low memory";phase=FAILED;return;}
  tcp_err(connection,onError);tcp_recv(connection,onReceive);
  phase=CONNECTING;
  if(tcp_connect(connection,ip,80,onConnected)!=ERR_OK){abortRequest(connection,"connect error");}
}
bool poll(bool online){
  uint32_t now=millis();
  if(data.valid&&now-data.updated>(intervalMs()>1800000u?intervalMs()*2u:3600000u)){data.valid=false;++data.revision;}
  if(!online){if(phase!=IDLE)cancel();return false;}
  if(phase==COMPLETE){
    phase=IDLE;
    int status=0;sscanf(response,"HTTP/%*s %d",&status);
    char* body=strstr(response,"\r\n\r\n");
    if(status==200&&body&&decode(String(body+4)))state="ok";
    else if(status>=300&&status<400)state="HTTPS required; use web refresh";
    else state=status==200?"invalid response":String("HTTP ")+status;
    return true;
  }
  if(phase==FAILED){state=failure;cancel();return true;}
  if(phase!=IDLE){
    if(now-started>7000u){cancel();state="timeout";}
    return false;
  }
  if(attempted&&now-attemptedAt<(data.valid?intervalMs():120000u))return false;
  attempted=true;attemptedAt=started=now;received=0;
  if(ESP.getFreeHeap()<16000){state="low memory";return false;}
  state="fetching";phase=DNS;++generation;
  ip_addr_t ip{};
  void* token=reinterpret_cast<void*>(static_cast<uintptr_t>(generation));
  err_t e=dns_gethostbyname("api.open-meteo.com",&ip,onDNS,token);
  if(e==ERR_OK)onDNS("api.open-meteo.com",&ip,token);
  else if(e!=ERR_INPROGRESS){failure="DNS error";phase=FAILED;}
  return true;
}
bool receiveBrowser(const String& body,float lat,float lon){
  if(fabsf(lat-location.lat)>0.001f||fabsf(lon-location.lon)>0.001f||body.length()>4096)return false;
  if(!decode(body))return false;
  cancel();attempted=true;attemptedAt=millis();state="ok (web)";return true;
}
String html(){
  String page=F("<h2>Weather</h2><form action='/weather' method='post'><input type='hidden' name='csrf' value='");
  return page;
}
void appendForm(String& page,const char* token){
  page+=html();page+=token;
  page+=F("'><label>City search <input id='query' type='search' placeholder='Madrid, Moscow...' maxlength='80'></label>"
    "<button type='button' id='search'>Find city</button><select id='results' style='display:none'></select><p id='hint' aria-live='polite'></p>"
    "<label>Selected city <input id='city' name='city' maxlength='47' required value='");
  String city=location.city;city.replace("&","&amp;");city.replace("<","&lt;");city.replace(">","&gt;");city.replace("'","&#39;");city.replace("\"","&quot;");
  page+=city;
  page+=F("'></label><label>Latitude <input id='lat' name='lat' type='number' step='any' min='-90' max='90' required value='");page+=String(location.lat,5);
  page+=F("'></label><label>Longitude <input id='lon' name='lon' type='number' step='any' min='-180' max='180' required value='");page+=String(location.lon,5);
  page+=F("'></label><label>Refresh interval <select name='interval' id='weatherInterval'>");
  const uint8_t values[]={5,10,15,30,60};
  for(uint8_t v:values){page+=F("<option value='");page+=String(v);page+="'";if(v==intervalMinutes)page+=F(" selected");page+='>';page+=String(v);page+=F(" min</option>");}
  page+=F("</select></label><button type='submit'>Save weather settings</button><small>Open-Meteo &middot; ");page+=state;
  page+=F("</small><button type='button' id='weatherRefresh'>Refresh weather via browser</button><p id='weatherResult' aria-live='polite'></p></form><script>"
    "const weatherForm=document.getElementById('weatherRefresh').form,weatherResult=document.getElementById('weatherResult');"
    "const savedLat=document.getElementById('lat').value,savedLon=document.getElementById('lon').value;"
    "async function refreshWeather(){weatherResult.textContent='Fetching weather...';try{const u='https://api.open-meteo.com/v1/forecast?latitude='+encodeURIComponent(savedLat)+'&longitude='+encodeURIComponent(savedLon)+'&current=temperature_2m,weather_code,is_day,relative_humidity_2m,wind_speed_10m&wind_speed_unit=ms&daily=temperature_2m_min,temperature_2m_max&timezone=auto&forecast_days=1';"
    "const res=await fetch(u);if(!res.ok)throw Error('Weather HTTP '+res.status);const body=await res.text();"
    "const sent=await fetch('/weather/data',{method:'POST',body:new URLSearchParams({csrf:weatherForm.elements.csrf.value,lat:savedLat,lon:savedLon,data:body})});"
    "if(!sent.ok)throw Error('Device HTTP '+sent.status);weatherResult.textContent='Weather updated';}catch(e){weatherResult.textContent='Weather unavailable: '+e.message;}}"
    "document.getElementById('weatherRefresh').onclick=refreshWeather;refreshWeather();setInterval(refreshWeather,Number(document.getElementById('weatherInterval').value)*60000);"

    "const q=document.getElementById('query'),r=document.getElementById('results'),h=document.getElementById('hint');let cities=[];"
    "function choose(){const c=cities[Number(r.value)];if(!c)return;document.getElementById('city').value=c.name;document.getElementById('lat').value=c.latitude;document.getElementById('lon').value=c.longitude;}"
    "r.onchange=choose;document.getElementById('search').onclick=async()=>{if(q.value.trim().length<2){h.textContent='Enter a city name';return;}h.textContent='Searching...';"
    "try{const res=await fetch('https://geocoding-api.open-meteo.com/v1/search?count=10&language=ru&name='+encodeURIComponent(q.value.trim()));"
    "if(!res.ok)throw Error();cities=(await res.json()).results||[];r.replaceChildren();r.style.display=cities.length?'block':'none';"
    "for(let i=0;i<cities.length;i++){const c=cities[i];r.add(new Option([c.name,c.admin1,c.country].filter(Boolean).join(', '),i));}"
    "h.textContent=cities.length?'Select the city and save.':'No cities found';if(cities.length)choose();}"
    "catch(e){h.textContent='Search unavailable. Enter city and coordinates manually.';}};"
    "</script>");
}
}
