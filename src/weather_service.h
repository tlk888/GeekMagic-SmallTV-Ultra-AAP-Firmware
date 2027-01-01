#pragma once
#include <lwip/dns.h>
#include <lwip/tcp.h>
#include <lwip/pbuf.h>
#include <EEPROM.h>
#include <memory>
#include <new>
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
struct Forecast {
  bool valid=false;
  bool hourlyOK=false,dailyOK=false,windOK=false,pressureOK=false,dailyWindOK=false;
  int16_t pressure[24]{},direction[5]{};
  bool directionOK=false,offsetOK=false;
  uint8_t wind[24]{},dailyWind[5]{};
  int8_t temperature[24]{}, precipitation[24]{}, low[5]{}, high[5]{}, rain[5]{}, code[5]{};
  uint32_t hour[24]{}, day[5]{}, sunrise=0,sunset=0;
  int32_t utcOffset=0;
};
Forecast forecast;
constexpr char QUERY[]="&current=temperature_2m,weather_code,is_day,relative_humidity_2m,wind_speed_10m,wind_direction_10m,surface_pressure&wind_speed_unit=ms&hourly=temperature_2m,precipitation_probability,wind_speed_10m,surface_pressure&daily=temperature_2m_min,temperature_2m_max,weather_code,precipitation_probability_max,wind_speed_10m_max,wind_direction_10m_dominant,sunrise,sunset&timezone=auto&timeformat=unixtime&forecast_hours=24&forecast_days=5";
uint32_t ageSeconds(){return data.valid?(millis()-data.updated)/1000u:UINT32_MAX;}
uint32_t attemptedAt=0;
bool attempted=false;
enum Phase { IDLE, DNS, CONNECTING, READING, COMPLETE, FAILED };
Phase phase=IDLE;
struct tcp_pcb* connection=nullptr;
uint32_t started=0, generation=0;
size_t received=0;
constexpr size_t RESPONSE_CAP=6145;
std::unique_ptr<char[]> responseStorage;
char* response=nullptr;
void freeResponse(){response=nullptr;responseStorage.reset();received=0;}

const char* failure="network error";
void cancel(){
  ++generation;
  if(connection){struct tcp_pcb* p=connection;connection=nullptr;tcp_arg(p,nullptr);tcp_err(p,nullptr);tcp_recv(p,nullptr);tcp_abort(p);}
  phase=IDLE;freeResponse();
}

String state="waiting";
String directState="waiting";
const char* source="none";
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
  cancel();location=c;intervalMinutes=minutes;data.valid=false;forecast.valid=false;++data.revision;attempted=false;state="waiting";directState="waiting";source="none";return true;
}
// The API returns flat objects; restrict all key searches to the requested object.
const char* valueAt(const char* body,const char* key,const char* end){
  char term[64];snprintf(term,sizeof term,"\"%s\"",key);
  const char* p=strstr(body,term);if(!p||(end&&p>=end))return nullptr;
  p=strchr(p+strlen(term),':');if(!p||(end&&p>=end))return nullptr;
  ++p;while(isspace((unsigned char)*p))++p;return p;
}
bool number(const char* obj,const char* end,const char* key,double& v){
  const char* p=valueAt(obj,key,end);if(!p)return false;
  char* next=nullptr;v=strtod(p,&next);return next!=p&&(!end||next<=end)&&isfinite(v);
}
template<class T> bool array(const char* obj,const char* end,const char* key,T* out,unsigned count,double lo,double hi,double scale=1.0){
  const char* p=valueAt(obj,key,end);if(!p||*p++!='[')return false;
  for(unsigned i=0;i<count;++i){
    while(isspace((unsigned char)*p))++p;
    char* next=nullptr;double v=strtod(p,&next);
    if(next==p||next>end||!isfinite(v)||v<lo||v>hi)return false;
    out[i]=static_cast<T>(round(v*scale));p=next;
    while(isspace((unsigned char)*p))++p;
    if(i+1<count&&*p++!=',')return false;
  }
  return *p==']'||*p==',';
}
bool decode(const char* body){
  const char* current=valueAt(body,"current",nullptr),*daily=valueAt(body,"daily",nullptr),*hourly=valueAt(body,"hourly",nullptr);
  if(!current||!daily||*current!='{'||*daily!='{')return false;
  const char* ce=strchr(current,'}'),*de=strchr(daily,'}');if(!ce||!de)return false;
  double temp,code,day,humidity,wind,pressure,offset;
  int8_t lo,hi;
  if(!number(current,ce,"temperature_2m",temp)||!number(current,ce,"weather_code",code)||
     !number(current,ce,"is_day",day)||!array(daily,de,"temperature_2m_min",&lo,1,-100,80)||
     !array(daily,de,"temperature_2m_max",&hi,1,-100,80))return false;
  if(temp<-100||temp>80||lo>hi||code<0||code>99)return false;
  data.temp=lround(temp);data.low=lo;data.high=hi;data.code=(int)code;data.day=day>=0.5;
  data.humidity=number(current,ce,"relative_humidity_2m",humidity)&&humidity>=0&&humidity<=100?lround(humidity):-1;
  data.wind=number(current,ce,"wind_speed_10m",wind)&&wind>=0&&wind<=150?wind:-1;
  Forecast f;
  data.pressure=number(current,ce,"surface_pressure",pressure)&&pressure>=300&&pressure<=1100?lround(pressure*0.750061683):-1;
  double direction;
  data.direction=number(current,ce,"wind_direction_10m",direction)&&direction>=0&&direction<=360?lround(direction)%360:-1;
  if(number(body,nullptr,"utc_offset_seconds",offset)&&offset>=-43200&&offset<=50400){f.utcOffset=offset;f.offsetOK=true;}
  const char* he=hourly&&*hourly=='{'?strchr(hourly,'}'):nullptr;
  f.hourlyOK=he&&array(hourly,he,"time",f.hour,24,1577836800.,4102444800.)&&
    array(hourly,he,"temperature_2m",f.temperature,24,-100,80)&&array(hourly,he,"precipitation_probability",f.precipitation,24,0,100);
  f.windOK=he&&array(hourly,he,"wind_speed_10m",f.wind,24,0,150);
  f.pressureOK=he&&array(hourly,he,"surface_pressure",f.pressure,24,300,1100,0.750061683);
  f.directionOK=array(daily,de,"wind_direction_10m_dominant",f.direction,5,0,360);
  f.dailyWindOK=array(daily,de,"wind_speed_10m_max",f.dailyWind,5,0,150);
  f.dailyOK=
    array(daily,de,"time",f.day,5,1577836800.,4102444800.)&&array(daily,de,"temperature_2m_min",f.low,5,-100,80)&&
    array(daily,de,"temperature_2m_max",f.high,5,-100,80)&&array(daily,de,"weather_code",f.code,5,0,99)&&
    array(daily,de,"precipitation_probability_max",f.rain,5,0,100);
  array(daily,de,"sunrise",&f.sunrise,1,1577836800.,4102444800.);
  array(daily,de,"sunset",&f.sunset,1,1577836800.,4102444800.);
  f.valid=f.hourlyOK&&f.dailyOK;
  forecast=f;data.valid=true;data.updated=millis();++data.revision;return true;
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
  if(received+packet->tot_len>RESPONSE_CAP-1){pbuf_free(packet);return abortRequest(p,"response too large");}
  pbuf_copy_partial(packet,response+received,packet->tot_len,0);
  received+=packet->tot_len;response[received]=0;tcp_recved(p,packet->tot_len);pbuf_free(packet);
  return ERR_OK;
}
err_t onConnected(void*,struct tcp_pcb* p,err_t e){
  if(e!=ERR_OK)return abortRequest(p,"connect error");
  String req=F("GET /v1/forecast?latitude=");
  req+=String(location.lat,4);req+=F("&longitude=");req+=String(location.lon,4);
  req+=QUERY;
  req+=F(" HTTP/1.0\r\nHost: api.open-meteo.com\r\nConnection: close\r\nAccept: application/json\r\nAccept-Encoding: identity\r\n\r\n");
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
bool unchunk(char* body){
  char* in=body;char* out=body;const char* end=response+received;
  while(in<end){
    char* e=nullptr;unsigned long count=strtoul(in,&e,16);
    if(e==in||e>=end)return false;
    char* line=strstr(e,"\r\n");if(!line||line>=end)return false;
    in=line+2;
    if(!count){*out=0;return true;}
    if(count>unsigned(end-in)||end-in-count<2||in[count]!='\r'||in[count+1]!='\n')return false;
    memmove(out,in,count);out+=count;in+=count+2;
  }
  return false;
}
bool poll(bool online){
  uint32_t now=millis();
  if(data.valid&&now-data.updated>(intervalMs()>1800000u?intervalMs()*2u:3600000u)){data.valid=false;forecast.valid=false;++data.revision;}
  if(!online){if(phase!=IDLE)cancel();return false;}
  if(phase==COMPLETE){
    phase=IDLE;
    int status=0;sscanf(response,"HTTP/%*s %d",&status);
    char* body=strstr(response,"\r\n\r\n");
    bool decoded=false;
    if(status==200&&body){
      *body=0;
      bool chunked=strstr(response,"Transfer-Encoding: chunked")||strstr(response,"transfer-encoding: chunked");
      char* json=body+4;
      decoded=(!chunked||unchunk(json))&&decode(json);
    }
    if(decoded){state="ok";source="device HTTP";}
    else if(status>=300&&status<400)state="HTTPS required; use web refresh";
    else state=status==200?"invalid response":String("HTTP ")+status;
    directState=state;freeResponse();return true;
  }
  if(phase==FAILED){state=failure;directState=state;cancel();return true;}
  if(phase!=IDLE){
    if(now-started>7000u){
      directState=phase==DNS?"DNS timeout":phase==CONNECTING?"TCP connect timeout":received?"HTTP incomplete":"HTTP no data";
      cancel();if(data.valid)state="cached";else state=directState;
    }
    return false;
  }
  if(attempted&&now-attemptedAt<(data.valid?intervalMs():120000u))return false;
  attempted=true;attemptedAt=started=now;received=0;
  if(ESP.getFreeHeap()<16000){state="low memory";directState=state;return false;}
  responseStorage.reset(new(std::nothrow) char[RESPONSE_CAP]);
  response=responseStorage.get();
  if(!response){state="weather allocation failed";directState=state;return false;}
  response[0]=0;
  state="fetching";directState=state;phase=DNS;++generation;
  ip_addr_t ip{};
  void* token=reinterpret_cast<void*>(static_cast<uintptr_t>(generation));
  err_t e=dns_gethostbyname("api.open-meteo.com",&ip,onDNS,token);
  if(e==ERR_OK)onDNS("api.open-meteo.com",&ip,token);
  else if(e!=ERR_INPROGRESS){failure="DNS error";phase=FAILED;}
  return true;
}
bool receiveBrowser(const String& body,float lat,float lon){
  if(fabsf(lat-location.lat)>0.001f||fabsf(lon-location.lon)>0.001f||body.length()>=RESPONSE_CAP)return false;
  // A valid browser result can supersede an in-flight direct request.
  if(!decode(body.c_str()))return false;
  if(phase!=IDLE)directState="superseded by browser";
  cancel();attempted=true;attemptedAt=millis();state="ok (web)";source="browser HTTPS";return true;
}
String html(){
  String page=F("<h2>Weather</h2><form action='/weather' method='post'><input type='hidden' name='csrf' value='");
  return page;
}
template<class Page> void appendForm(Page& page,const char* token){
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
  page+=F("</small><button type='button' id='weatherRefresh'>Refresh weather via browser</button><p id='weatherResult' aria-live='polite'></p></form><script defer src='/weather.js?v=" AAP_WEATHER_HASH "'></script>");
}
}
