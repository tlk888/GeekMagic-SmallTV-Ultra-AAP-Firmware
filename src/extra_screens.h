#pragma once
#include "calendar_face.h"
#include "weather_service.h"

namespace aap_screens {
using namespace aap_face;
inline void dateText(char* out,size_t n,uint32_t stamp,int32_t offset,const char* fmt){
  time_t t=time_t(stamp)+offset;tm local{};
  if(!stamp||!gmtime_r(&t,&local)||!strftime(out,n,fmt,&local))snprintf(out,n,"--");
}
constexpr uint16_t MINT=0x47f3, VIOLET=0xe53f, SUN=0xff46, BLUE=0x04ff;
struct Curve {
  int v[24],lo=0,hi=0;
  bool valid;
  template<class T> Curve(const T* values,bool good):valid(good){
    hi=lo=values[0];
    for(int i=0;i<24;i++){v[i]=int(values[i]);lo=std::min(lo,v[i]);hi=std::max(hi,v[i]);}
  }
  void legend(Adafruit_ST7789& t,int x,int y,const char* unit,uint16_t c)const{
    char b[36];
    if(!valid)snprintf(b,sizeof b,"-- %s",unit);
    else if(lo==hi)snprintf(b,sizeof b,"%d %s",lo,unit);
    else snprintf(b,sizeof b,"%d / %d %s",lo,hi,unit);
    metric(t,x,y,b,c,109,18);
  }
  void draw(Adafruit_ST7789& t,int top,int bottom,uint16_t c)const{
    if(!valid)return;
    int last=0;
    for(int i=0;i<24;i++){
      int x=5+10*i;
      int y=hi==lo?(top+bottom)/2:bottom-(v[i]-lo)*(bottom-top)/(hi-lo);
      if(i){
        t.drawLine(x-10,last+2,x,y+2,glow(6,c));
        t.drawLine(x-10,last+1,x,y+1,c);t.drawLine(x-10,last,x,y,c);
      }
      if(i%6==0||i==23){t.fillCircle(x,y,3,c);t.fillCircle(x,y,1,WHITE);}
      last=y;
    }
  }
};
inline void charts(Adafruit_ST7789& t){
  const auto& f=aap_weather::forecast;
  Curve temp(f.temperature,true),rain(f.precipitation,true),wind(f.wind,f.windOK),pressure(f.pressure,f.pressureOK);
  temp.legend(t,56,22,"°C",SUN);rain.legend(t,179,22,tr("% осадки","% rain"),CYAN);
  wind.legend(t,56,124,tr("м/с","m/s"),MINT);pressure.legend(t,179,124,tr("мм","mmHg"),VIOLET);
  for(int j=0;j<2;j++){
    int y=j?146:44;
    for(int i=0;i<64;i++)t.drawFastHLine(2,y+i,236,((i%21)==0)?0x19c9:0x0883);
    for(int i : {0,6,12,18,23})t.drawFastVLine(5+i*10,y,64,0x1926);
  }
  for(int i=0;i<24;i++){
    int x=5+i*10,h=(rain.v[i]*53+99)/100;
    if(h){
      t.fillRect(x-3,107-h,7,h,0x0375);
      t.fillRect(x-3,107-h,7,(h+1)/2,BLUE);
      t.drawFastHLine(x-3,107-h,7,0x87ff);
    }
  }
  temp.draw(t,49,94,SUN);
  wind.draw(t,151,204,MINT);pressure.draw(t,154,201,VIOLET);
  for(int i : {0,6,12,18,23}){
    char b[8];dateText(b,sizeof b,f.hour[i],f.utcOffset,"%H");
    int x=std::max(11,std::min(228,5+i*10));
    metric(t,x,108,b,0xadbc,21,15);metric(t,x,212,b,WHITE,23,19);
  }
}
inline void weather(Adafruit_ST7789& t,bool daily=false){
  const auto& d=aap_weather::data;const auto& f=aap_weather::forecast;
  t.fillScreen(BLACK);
  WeatherText city;const char* p=aap_weather::location.city;
  while(*p&&city.add(weatherGlyph(nextChar(p)),81)){}
  drawWeatherLine(t,city,5,3,CYAN);
  metric(t,159,1,daily?tr("Прогноз 5 дней","5-day forecast"):tr("Прогноз 24 ч","24-hour forecast"),WHITE,111,18);
  if(!d.valid||!(daily?f.dailyOK:f.hourlyOK)){
    center(t,120,100,tr("Ожидание прогноза","Waiting for data"),MUTED,2,2);
    center(t,120,126,tr("Проверь настройки погоды","Check weather settings"),CYAN);return;
  }
  char b[32];
  if(!daily){charts(t);return;}
  metric(t,22,21,tr("Дата","Date"),MUTED,41,15);
  metric(t,92,21,tr("мин","low"),CYAN,34,15);metric(t,130,21,tr("макс","high"),AMBER,36,15);
  metric(t,166,21,tr("осадки","rain"),CYAN,36,15);metric(t,212,21,tr("м/с","m/s"),MINT,44,15);
  for(int i=0;i<5;i++){
    int y=38+i*40;
    t.drawFastHLine(4,y,232,BORDER);
    time_t stamp=time_t(f.day[i])+f.utcOffset;tm local{};
    if(gmtime_r(&stamp,&local)){
      int wd=(local.tm_wday+6)%7;
      metric(t,22,y+2,(english?SHORT_EN:SHORT)[wd],wd>=5?AMBER:i?MUTED:CYAN,41,16);
    }
    dateText(b,sizeof b,f.day[i],f.utcOffset,"%d.%m");
    metric(t,22,y+18,b,i==0?CYAN:WHITE,43,18);
    symbol(t,59,y+19,f.code[i],true);
    snprintf(b,sizeof b,"%+d",int(f.low[i]));metric(t,92,y+8,b,CYAN,36,22);
    snprintf(b,sizeof b,"%+d",int(f.high[i]));metric(t,130,y+8,b,AMBER,36,22);
    snprintf(b,sizeof b,"%d%%",int(f.rain[i]));metric(t,167,y+10,b,WHITE,35,18);
    if(f.dailyWindOK)snprintf(b,sizeof b,"%u",unsigned(f.dailyWind[i]));else strcpy(b,"--");
    metric(t,198,y+9,b,MINT,25,20);
    const int from=f.directionOK&&(!f.dailyWindOK||f.dailyWind[i])?f.direction[i]:-1;
    compass(t,224,y+12,from,9);
    metric(t,224,y+21,windLabel(from),MINT,26,15);
  }
}
// NOAA fractional-year approximation. Altitudes refer to the Sun's centre.
// Calculate only when the sky page redraws, in the forecast city's local time.
constexpr double RAD=0.017453292519943295;
struct SolarDay {
  double noon,base,span;
  SolarDay(const tm& date,double lat,double lon,int offset){
    int year=date.tm_year+1900;
    bool leap=year%4==0&&(year%100!=0||year%400==0);
    double g=360*RAD*date.tm_yday/(leap?366:365);
    double eq=229.18*(0.000075+0.001868*cos(g)-0.032077*sin(g)-0.014615*cos(2*g)-0.040849*sin(2*g));
    double dec=0.006918-0.399912*cos(g)+0.070257*sin(g)-0.006758*cos(2*g)
               +0.000907*sin(2*g)-0.002697*cos(3*g)+0.00148*sin(3*g);
    base=sin(lat*RAD)*sin(dec);span=cos(lat*RAD)*cos(dec);
    noon=720-4*lon-eq+offset/60.;
  }
  int event(double altitude,bool evening)const{
    if(span<1e-8)return -1;
    double x=(sin(altitude*RAD)-base)/span;
    if(x>1||x< -1)return -1;
    return (int(lround(noon+(evening?4:-4)*acos(x)/RAD))+2880)%1440;
  }
};
// Low-order lunar elongation, including the main periodic corrections.
// For the display only, not for predicting eclipse or exact phase times.
inline double lunarAngle(time_t now){
  double d=double(now)/86400.-10957.5;
  double D=(297.8502+12.19074912*d)*RAD;
  double m=(134.9634+13.06499295*d)*RAD;
  double sun=(357.5291+0.98560028*d)*RAD;
  double a=D+RAD*(6.289*sin(m)-1.274*sin(m-2*D)+0.658*sin(2*D)
                   +0.214*sin(2*m)-1.916*sin(sun)-0.110*sin(D));
  a=fmod(a,360*RAD);return a<0?a+360*RAD:a;
}
inline void moonDisk(Adafruit_ST7789& t,int x,int y,double a){
  constexpr int r=23;
  for(int j=-r;j<=r;j++){
    int half=lround(sqrt(double(r*r-j*j)));
    int edge=lround(half*cos(a));
    t.drawFastHLine(x-half,y+j,2*half+1,0x21aa);
    if(edge<half)t.drawFastHLine(x+(a<180*RAD?edge:-half),y+j,half-edge+1,0xffd5);
  }
  t.drawCircle(x,y,r,0x9514);
}
inline void sky(Adafruit_ST7789& t,time_t now){
  const auto& f=aap_weather::forecast;const auto& loc=aap_weather::location;
  t.fillScreen(BLACK);
  if(!f.offsetOK||!aap_weather::data.valid){
    center(t,120,105,tr("Ожидание погоды","Waiting for weather"),CYAN,2,2);return;
  }
  tm local{};time_t wall=now+f.utcOffset;
  if(!gmtime_r(&wall,&local))return;
  char b[40];strftime(b,sizeof b,"%d.%m.%Y",&local);
  metric(t,180,3,b,WHITE,105,18);metric(t,57,3,loc.city,CYAN,109,18);
  double phase=lunarAngle(now);
  const char* const names[]={tr("Новолуние","New moon"),tr("Растущий серп","Waxing crescent"),tr("Первая четверть","First quarter"),tr("Растущая Луна","Waxing gibbous"),tr("Полнолуние","Full moon"),tr("Убывающая Луна","Waning gibbous"),tr("Посл. четверть","Last quarter"),tr("Убывающий серп","Waning crescent")};
  moonDisk(t,37,55,phase);
  metric(t,149,31,names[int(phase/(45*RAD)+0.5)%8],WHITE,111,19);
  snprintf(b,sizeof b,tr("Свет %d%%","Lit %d%%"),int(lround(50*(1-cos(phase)))));
  metric(t,149,52,b,0xff96,111,20);
  t.drawFastHLine(6,84,228,BORDER);
  metric(t,54,87,tr("Солнце","Sun"),SUN,97,17);metric(t,142,87,tr("Утро","AM"),CYAN,56,17);metric(t,206,87,tr("Вечер","PM"),AMBER,62,17);
  SolarDay day(local,loc.lat,loc.lon,f.utcOffset);
  const char* labels[]={tr("Восход / закат","Rise / set"),tr("Гражданские","Civil"),tr("Навигационные","Nautical"),tr("Астрономич.","Astronomical")};
  const double alt[]={-0.833,-6,-12,-18};
  const uint16_t colors[]={SUN,CYAN,0x751f,VIOLET};
  for(int i=0;i<4;i++){
    int y=107+31*i;
    t.drawFastHLine(6,y,228,0x18e5);
    metric(t,55,y+6,labels[i],colors[i],106,17);
    for(int k=0;k<2;k++){
      int minutes=day.event(alt[i],k);
      uint32_t api=k?f.sunset:f.sunrise;
      if(i==0&&api&&(int64_t(api)+f.utcOffset)/86400==int64_t(wall)/86400)
        minutes=((int64_t(api)+f.utcOffset)%86400)/60;
      if(minutes<0)strcpy(b,"--:--");
      else snprintf(b,sizeof b,"%02d:%02d",minutes/60,minutes%60);
      metric(t,k?206:142,y+4,b,minutes<0?MUTED:WHITE,59,21);
    }
  }
}
}
