#pragma once
#include "calendar_face.h"
#include "weather_service.h"

namespace aap_screens {
using namespace aap_face;
inline void dateText(char* out,size_t n,uint32_t stamp,int32_t offset,const char* fmt){
  time_t t=time_t(stamp)+offset;tm local{};
  if(!stamp||!gmtime_r(&t,&local)||!strftime(out,n,fmt,&local))snprintf(out,n,"--");
}
inline void weather(Adafruit_ST7789& t){
  const auto& d=aap_weather::data;const auto& f=aap_weather::forecast;
  t.fillScreen(BLACK);
  // Limit city text by display width without cutting UTF-8 bytes.
  char city[48];strlcpy(city,aap_weather::location.city,sizeof city);
  while(width(city,2)>224){size_t n=strlen(city);do{--n;}while(n>0&&(uint8_t(city[n])&0xc0)==0x80);city[n]=0;}
  center(t,120,4,city,WHITE,2,2);
  char b[48];
  if(!d.valid){center(t,120,57,"Ожидание погоды",MUTED,1,2);center(t,120,84,"Настройки в веб-панели",CYAN);return;}
  char hum[12]="--",wind[12]="--";if(d.humidity>=0)snprintf(hum,sizeof hum,"%d%%",d.humidity);if(d.wind>=0)snprintf(wind,sizeof wind,"%.1f",d.wind);
  snprintf(b,sizeof b,"%+d C  %s  %s м/с",d.temp,hum,wind);center(t,120,25,b,WHITE);
  if(f.pressure>0)snprintf(b,sizeof b,"%d гПа",f.pressure);else snprintf(b,sizeof b,"-- гПа");
  label(t,8,39,b,MUTED);
  char rise[8],set[8];dateText(rise,sizeof rise,f.sunrise,f.utcOffset,"%H:%M");dateText(set,sizeof set,f.sunset,f.utcOffset,"%H:%M");
  snprintf(b,sizeof b,"^%s  v%s",rise,set);label(t,232-width(b),39,b,MUTED);
  if(!f.valid){center(t,120,85,"Прогноз пока недоступен",MUTED);return;}
  center(t,120,55,"Следующие 24 часа",CYAN);
  int low=80,high=-100;
  for(unsigned i=0;i<24;++i){low=std::min(low,int(f.temperature[i]));high=std::max(high,int(f.temperature[i]));}
  int span=std::max(2,high-low),lastX=0,lastY=0;
  for(int i=0;i<24;++i){
    int x=13+i*9,y=104-(f.temperature[i]-low)*35/span;
    t.fillRect(x-2,122-f.precipitation[i]*13/100,4,f.precipitation[i]*13/100,CYAN);
    if(i)t.drawLine(lastX,lastY,x,y,AMBER);
    t.fillCircle(x,y,1,AMBER);lastX=x;lastY=y;
    if(i%6==0||i==23){dateText(b,sizeof b,f.hour[i],f.utcOffset,"%H");center(t,x,126,b,MUTED);}
  }
  snprintf(b,sizeof b,"%+d / %+d C",low,high);center(t,120,138,b,AMBER);
  t.drawFastHLine(8,150,224,BORDER);
  for(int i=0;i<5;++i){
    int x=24+i*48;dateText(b,sizeof b,f.day[i],f.utcOffset,"%d.%m");center(t,x,157,b,i==0?CYAN:WHITE);
    // Compact WMO weather symbols.
    int code=f.code[i];uint16_t cloud=0xbdf7;
    if(code<=2){t.fillCircle(x,179,6,AMBER);for(int k=0;k<8;++k){float a=k*0.785398f;t.drawLine(x+cosf(a)*8,179+sinf(a)*8,x+cosf(a)*10,179+sinf(a)*10,AMBER);}}
    if(code>=2){t.fillCircle(x-6,181,4,cloud);t.fillCircle(x,177,6,cloud);t.fillCircle(x+6,181,4,cloud);t.fillRoundRect(x-10,181,20,5,2,cloud);}
    if(code>=51)for(int j=-1;j<=1;++j){if(code>=71&&code<=77){t.drawFastHLine(x+j*6-1,190,3,WHITE);t.drawFastVLine(x+j*6,189,3,WHITE);}else t.drawLine(x+j*6,188,x+j*6-2,192,CYAN);}
    snprintf(b,sizeof b,"%+d",int(f.high[i]));center(t,x,197,b,AMBER);
    snprintf(b,sizeof b,"%+d",int(f.low[i]));center(t,x,208,b,WHITE);
    snprintf(b,sizeof b,"%d%%",int(f.rain[i]));center(t,x,219,b,CYAN);
  }
  uint32_t age=aap_weather::ageSeconds()/60;
  snprintf(b,sizeof b,"Обновлено %lu мин назад",(unsigned long)age);center(t,120,232,b,age>aap_weather::intervalMinutes*2u?AMBER:MUTED);
}
}
