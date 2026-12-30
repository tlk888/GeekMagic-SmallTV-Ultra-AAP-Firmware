#pragma once
#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include "fast_display.h"
#include <math.h>
#include <algorithm>
#include <memory>
#include <new>
#include <time.h>
#include "smooth_dial.h"
#include "weather_glyphs.h"

namespace aap_face {
constexpr uint16_t BLACK=0x0000, WHITE=0xffff, PAPER=0xef5d, RED=0xf904,
  CYAN=0x35df, GREEN=0x07e0, MUTED=0x8410, BORDER=0x4208,
  WEEK=0x2948, WEEK_EMPTY=0x0020, ELAPSED=0x10c3, WEEKEND=0x1000, WEEKEND_ELAPSED=0x30a1, AMBER=0xfda0;
// Compact, original pixel alphabet. Each row is a five-bit mask.
static const uint8_t cyr[32][7] PROGMEM={
 {14,17,17,31,17,17,17}, {31,16,16,30,17,17,30},
 {30,17,17,30,17,17,30}, {31,16,16,16,16,16,16},
 {6,10,10,10,10,31,17}, {31,16,16,30,16,16,31},
 {21,21,14,4,14,21,21}, {14,17,1,6,1,17,14},
 {17,17,19,21,25,17,17}, {10,4,17,19,21,25,17},
 {17,18,20,24,20,18,17}, {7,9,9,9,9,9,17},
 {17,27,21,21,17,17,17}, {17,17,17,31,17,17,17},
 {14,17,17,17,17,17,14}, {31,17,17,17,17,17,17},
 {30,17,17,30,16,16,16}, {14,17,16,16,16,17,14},
 {31,4,4,4,4,4,4}, {17,17,17,15,1,17,14},
 {4,14,21,21,14,4,4}, {17,17,10,4,10,17,17},
 {17,17,17,17,17,31,1}, {17,17,17,15,1,1,1},
 {21,21,21,21,21,21,31}, {21,21,21,21,21,31,1},
 {24,8,8,14,9,9,14}, {17,17,17,29,21,21,29},
 {16,16,16,30,17,17,30}, {14,17,1,7,1,17,14},
 {18,21,21,29,21,21,18}, {15,17,17,15,5,9,17}
};
static const uint8_t lower[32][7] PROGMEM={
 {0,0,14,1,15,17,15},{3,12,16,30,17,17,14},
 {0,0,30,17,30,17,30},{0,0,31,16,16,16,16},
 {0,0,6,10,10,31,17},{0,0,14,17,31,16,14},
 {0,0,21,14,4,14,21},{0,0,30,1,6,1,30},
 {0,0,17,19,21,25,17},{10,4,17,19,21,25,17},
 {0,0,17,18,28,18,17},{0,0,7,9,9,9,17},
 {0,0,17,27,21,17,17},{0,0,17,17,31,17,17},
 {0,0,14,17,17,17,14},{0,0,31,17,17,17,17},
 {0,0,30,17,30,16,16},{0,0,14,17,16,17,14},
 {0,0,31,4,4,4,4},{0,0,17,17,15,1,14},
 {0,4,14,21,14,4,4},{0,0,17,10,4,10,17},
 {0,0,17,17,17,31,1},{0,0,17,17,15,1,1},
 {0,0,21,21,21,21,31},{0,0,21,21,21,31,1},
 {0,0,24,8,14,9,14},{0,0,17,17,29,21,29},
 {0,0,16,16,30,17,30},{0,0,14,1,7,1,14},
 {0,0,18,21,29,21,18},{0,0,15,17,15,5,9}
};
static const uint8_t cyrYo[7] PROGMEM={10,0,31,16,30,16,31};
static const uint8_t lowerYo[7] PROGMEM={10,0,14,17,31,16,14};
inline uint16_t nextChar(const char*& p){
  uint8_t a=*p++;
  if(a<128) return a;
  if((a&0xe0)==0xc0 && *p) return ((a&31)<<6)|(uint8_t(*p++)&63);
  return '?';
}
inline int width(const char* p,int sx=1){
  int n=0; while(*p){nextChar(p);++n;} return n*6*sx;
}
inline void label(Adafruit_GFX& g,int x,int y,const char* p,uint16_t color,int sx=1,int sy=1){
  while(*p){
    uint16_t c=nextChar(p);
    if(c<128) g.drawChar(x,y,c,color,color,sx,sy);
    else {
      const uint8_t* glyph=nullptr;
      if(c>=0x410&&c<=0x42f) glyph=cyr[c-0x410];
      else if(c>=0x430&&c<=0x44f) glyph=lower[c-0x430];
      else if(c==0x401) glyph=cyrYo; else if(c==0x451) glyph=lowerYo;
      if(glyph) for(int r=0;r<7;++r){
        uint8_t row=pgm_read_byte(glyph+r);
        for(int k=0;k<5;++k) if(row&(16>>k)) g.fillRect(x+k*sx,y+r*sy,sx,sy,color);
      }
    }
    x+=6*sx;
  }
}
inline void center(Adafruit_GFX& g,int x,int y,const char* s,uint16_t c,int sx=1,int sy=1){
  label(g,x-width(s,sx)/2,y,s,c,sx,sy);
}
static const char* const MONTHS[]={"января","февраля","марта","апреля","мая","июня","июля","августа","сентября","октября","ноября","декабря"};
static const char* const SHORT[]={"ПН","ВТ","СР","ЧТ","ПТ","СБ","ВС"};
static const char* const LONG[]={"ПОНЕДЕЛЬНИК","ВТОРНИК","СРЕДА","ЧЕТВЕРГ","ПЯТНИЦА","СУББОТА","ВОСКРЕСЕНЬЕ"};
struct GlyphPlacement { const SmoothGlyph* glyph; int16_t x,y; };
inline GlyphPlacement place(const SmoothGlyph& g,int x,int y){
  return {&g,int16_t(x-g.width/2),int16_t(y-g.height/2)};
}
inline uint16_t ink(uint8_t alpha){
  // Blend black type over the paper colour in RGB565.
  const unsigned a=15-alpha;
  return (((PAPER>>11)*a/15)<<11)|((((PAPER>>5)&63)*a/15)<<5)|((PAPER&31)*a/15);
}
inline const WeatherGlyph& weatherGlyph(uint16_t code){
  for(const auto& g:WEATHER_GLYPHS)if(g.code==code)return g;
  return WEATHER_GLYPHS['?'-32];
}
inline uint16_t glow(uint8_t alpha,uint16_t color){
  return ((((color>>11)&31)*alpha/15)<<11)|((((color>>5)&63)*alpha/15)<<5)|((color&31)*alpha/15);
}
struct WeatherText {
  const WeatherGlyph* glyph[24]{};uint8_t count=0;int width=0;
  bool add(const WeatherGlyph& g,int limit){
    if(count==24||width+g.width>limit)return false;
    glyph[count++]=&g;width+=g.width;return true;
  }
};
inline void drawWeatherLine(Adafruit_ST7789& t,const WeatherText& line,int x,int y,uint16_t color){
  if(line.width<=0||line.width>81)return;
  uint16_t scan[81];
  aap_spi::NativeStream stream;
  t.startWrite();t.setAddrWindow(x,y,line.width,16);
  for(int row=0;row<16;++row){
    int pos=0;
    for(int i=0;i<line.count;++i){
      const auto& g=*line.glyph[i];int stride=(g.width+1)/2;
      for(int k=0;k<g.width;++k){
        uint8_t v=row<g.height?pgm_read_byte(g.bits+row*stride+k/2):0;
        scan[pos++]=glow(k&1?v&15:v>>4,color);
      }
    }
    stream.append(scan,line.width);
  }
  stream.finish();t.endWrite();
}
inline void weatherText(Adafruit_ST7789& t,int x,int y,const char* text,uint16_t color,int limit=57){
  WeatherText line;while(*text){if(!line.add(weatherGlyph(nextChar(text)),limit))break;}
  drawWeatherLine(t,line,x,y,color);
}
// Three arcs represent RSSI, with a dot for very weak reception.
inline int signalLevel(int rssi){
  if(rssi>=0||rssi<-120)return 0;
  if(rssi>=-65)return 3;
  if(rssi>=-75)return 2;
  if(rssi>=-85)return 1;
  return 0;
}
inline int daysInMonth(const tm& t){
  const int count[]={31,28,31,30,31,30,31,31,30,31,30,31};
  int y=t.tm_year+1900;
  return count[t.tm_mon]+(t.tm_mon==1 && y%4==0 && (y%100!=0 || y%400==0));
}
inline void diamond(Adafruit_GFX& g,float angle,int length,int tail,int half){
  constexpr int cx=74,cy=67;
  float s=sinf(angle),c=cosf(angle);
  int tx=cx+lroundf(s*length),ty=cy-lroundf(c*length);
  int bx=cx-lroundf(s*tail),by=cy+lroundf(c*tail);
  int lx=cx+lroundf(c*half),ly=cy+lroundf(s*half);
  int rx=cx-lroundf(c*half),ry=cy-lroundf(s*half);
  g.fillTriangle(tx,ty,lx,ly,rx,ry,1); g.fillTriangle(bx,by,lx,ly,rx,ry,1);
}
struct Weather { bool valid=false; int temp=0, low=0, high=0, code=-1, humidity=-1; float wind=-1; bool day=true; uint32_t updated=0, revision=0; };
class CalendarFace {
  // The calendar and GIF player never render together. Return the two
  // monochrome canvases (~5.3 KiB plus object overhead) to the heap off-clock.
  std::unique_ptr<GFXcanvas1> dialCanvas, redCanvas;
  int lastSecond=-1,lastDay=-1,lastYear=-1,lastMinute=-1,lastIcon=-1,lastFaceMinute=-1,lastFaceHour=-1,lastSignal=-1;
  String lastIP;
  uint32_t lastWeather=UINT32_MAX;
  uint32_t dialPixels=0;
  void heading(Adafruit_ST7789& t,const tm& d,const String& ip){
    t.fillRect(0,0,225,25,BLACK);
    char date[48]; snprintf(date,sizeof date,"%d %s %d",d.tm_mday,MONTHS[d.tm_mon],d.tm_year+1900);
    // Keep both a full Russian date and a readable tiny IP without overlap.
    label(t,9,7,date,WHITE,1,2);
    label(t,215-width(ip.c_str()),11,ip.c_str(),GREEN);
  }
  void wifi(Adafruit_ST7789& t,int state,int level){
    t.fillRect(218,5,21,20,BLACK);
    uint16_t active=state==1?CYAN:0x1949;
    constexpr uint16_t inactive=0x0842;
    for(int i=0;i<3;++i){
      int r=4+i*3;uint16_t color=i<level?active:inactive;
      for(int deg=-48;deg<=48;deg+=5){
        float a=deg*0.017453293f;
        t.drawPixel(228+lroundf(sinf(a)*r),20-lroundf(cosf(a)*r),color);
      }
    }
    t.fillCircle(228,20,1,active);
  }
  void week(Adafruit_ST7789& t,const tm& d){
    int today=(d.tm_wday+6)%7, seconds=d.tm_hour*3600+d.tm_min*60+d.tm_sec;
    for(int i=0;i<7;++i){
      int x=9+i*32;
      uint16_t base=i>=5?WEEKEND:WEEK_EMPTY, filled=i>=5?WEEKEND_ELAPSED:ELAPSED;
      t.fillRect(x,28,30,28,base);
      int elapsed=i<today?28:i==today?seconds*28/86400:0;
      if(elapsed) t.fillRect(x+1,29,elapsed,26,filled);
      if(i<5)t.drawRect(x,28,30,28,0x2104);
      center(t,x+15,33,SHORT[i],i>=5?AMBER:WHITE);
      tm date=d; date.tm_mday+=i-today; date.tm_hour=12; date.tm_isdst=-1;
      mktime(&date);
      char n[12]; snprintf(n,sizeof n,"%d",date.tm_mday);
      center(t,x+15,43,n,i>=5?AMBER:WHITE);
      t.fillRect(x,58,30,3,i==today?RED:BLACK);
    }
  }
  void month(Adafruit_ST7789& t,const tm& d){
    int n=daysInMonth(d);
    t.fillRect(9,219,222,13,BLACK);
    for(int i=0;i<n;++i){
      int x=9+i*222/n,w=9+(i+1)*222/n-x-1;
      int wd=(d.tm_wday-d.tm_mday+i+36)%7;
      bool weekend=wd==0||wd==6;
      uint16_t color=i+1==d.tm_mday?RED:i+1<d.tm_mday?(weekend?0xc386:0x8c92):(weekend?0x51c4:WEEK);
      t.fillRect(x,219,w,13,color);
      if(weekend&&i+1==d.tm_mday)t.fillRect(x,230,w,2,AMBER);
    }
    char s[32]; snprintf(s,sizeof s,"%d / %d",d.tm_mday,n);
    static const uint8_t tiny[11][5]={{7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},{7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7},{1,1,2,4,4}};
    int w=strlen(s)*4-1, x=120-w/2;
    t.fillRect(x-1,222,w+2,7,BLACK);
    for(const char* p=s;*p;++p,x+=4){
      int glyph=*p>='0'&&*p<='9'?*p-'0':*p=='/'?10:-1;
      if(glyph>=0)for(int y=0;y<5;++y)for(int k=0;k<3;++k)
        if(tiny[glyph][y]&(4>>k))t.drawPixel(x+k,223+y,WHITE);
    }
  }
  void weather(Adafruit_ST7789& t,const Weather& w,const char* city){
    t.fillRect(0,64,81,141,BLACK);
    // Anti-aliased city name; wrap at a glyph boundary if needed.
    WeatherText first,second;
    bool wrap=false;const char* p=city;
    while(*p){const auto& g=weatherGlyph(nextChar(p));
      if(!wrap&&!first.add(g,76))wrap=true;
      else if(!wrap)continue;
      if(!second.add(g,76))break;
    }
    drawWeatherLine(t,first,40-first.width/2,64,WHITE);
    if(second.count)drawWeatherLine(t,second,40-second.width/2,77,WHITE);
    if(w.valid){
      if(!second.count&&w.code<=2){
        if(w.day){
          t.fillCircle(39,99,8,AMBER);
          for(int i=0;i<8;++i){float a=i*0.78539816f;
            t.drawLine(39+lroundf(cosf(a)*11),99+lroundf(sinf(a)*11),
                       39+lroundf(cosf(a)*14),99+lroundf(sinf(a)*14),AMBER);}
        }else{t.fillCircle(39,99,10,WHITE);t.fillCircle(44,94,9,BLACK);}
      }
      if(!second.count&&w.code>=2){
        uint16_t cloud=0xbdf7;
        t.fillCircle(29,101,6,cloud);t.fillCircle(39,96,9,cloud);
        t.fillCircle(48,100,7,cloud);t.fillRoundRect(25,101,29,8,4,cloud);
        if(w.code>=51){
          for(int i=0;i<3;++i){int x=29+i*10;
            if(w.code>=71&&w.code<=77){t.drawFastHLine(x-2,112,5,WHITE);t.drawFastVLine(x,110,5,WHITE);}
            else t.drawLine(x,110,x-3,115,CYAN);
          }
          if(w.code>=95)t.fillTriangle(40,105,35,117,45,110,AMBER);
        }
      }
      char temp[16];
      snprintf(temp,sizeof temp,"%d",w.temp);
      int sx=width(temp,3)+8>72?2:3;
      int x=39-(width(temp,sx)+8)/2;
      label(t,x,119,temp,WHITE,sx,3);
      t.drawCircle(x+width(temp,sx)+3,122,3,WHITE);
    }else{
      if(!second.count)center(t,39,95,"--",MUTED,2,2);
      center(t,39,119,"--",WHITE,3,3);
    }
    // Four compact pictograms: low, high, relative humidity and wind.
    for(int i=0;i<2;++i){
      int y=146+i*16;uint16_t color=i?0xfa85:CYAN;
      t.drawRoundRect(7,y,5,9,2,color);t.fillCircle(9,y+10,3,color);
      t.drawFastVLine(9,y+2,8,color);
      t.drawLine(18,y+3,18,y+10,color);
      if(i){t.drawLine(15,y+6,18,y+3,color);t.drawLine(18,y+3,21,y+6,color);}
      else{t.drawLine(15,y+7,18,y+10,color);t.drawLine(18,y+10,21,y+7,color);}
    }
    t.fillTriangle(8,185,19,185,13,177,CYAN);t.fillCircle(13,185,5,CYAN);
    t.drawFastHLine(7,194,13,CYAN);t.drawFastHLine(5,198,16,CYAN);t.drawFastHLine(8,202,9,CYAN);
    t.drawPixel(20,193,CYAN);t.drawPixel(21,195,CYAN);t.drawPixel(21,199,CYAN);
    char lo[16]="--",hi[16]="--",humidity[16]="--",wind[24]="--";
    if(w.valid){
      snprintf(lo,sizeof lo,"%d°",w.low);snprintf(hi,sizeof hi,"%d°",w.high);
      if(w.humidity>=0)snprintf(humidity,sizeof humidity,"%d%%",w.humidity);
      if(w.wind>=10)snprintf(wind,sizeof wind,"%.0f м/с",w.wind);
      else if(w.wind>=0)snprintf(wind,sizeof wind,"%.1f м/с",w.wind);
    }
    weatherText(t,26,142,lo,WHITE,53);weatherText(t,26,158,hi,WHITE,53);
    weatherText(t,26,174,humidity,WHITE,53);weatherText(t,26,190,wind,WHITE,53);
  }
  void face(Adafruit_ST7789& t,const tm& d,bool full){
    GFXcanvas1& dial=*dialCanvas;
    GFXcanvas1& red=*redCanvas;
    red.fillScreen(0);
    if(full){
      dial.fillScreen(1);
      dial.fillRoundRect(0,0,149,139,14,0);
      dial.drawRoundRect(2,2,145,135,12,1);
      dial.drawRoundRect(3,3,143,133,11,1);
    }
    GlyphPlacement glyphs[18];int glyphCount=0;
    // Bold hour markers, no minute divisions.
    for(int i=0;i<12;++i){
      float a=i*0.5235987756f;
      float s=sinf(a),c=cosf(a);
      float r=fminf(67.0f/fmaxf(fabsf(s),0.001f),61.0f/fmaxf(fabsf(c),0.001f));
      int x=74+lroundf(r*s),y=67-lroundf(r*c);
      if(full)dial.fillRect(x-1,y-1,3,3,1);
      int nx=74+lroundf((r-12)*s),ny=67-lroundf((r-12)*c);
      glyphs[glyphCount++]=place(DIAL_HOUR[i==0?11:i-1],nx,ny);
    }
    glyphs[glyphCount++]=place(DIAL_DAY[(d.tm_wday+6)%7],74,36);
    char hhmm[6];strftime(hhmm,sizeof hhmm,"%H:%M",&d);
    int total=0;for(int i=0;i<5;++i)total+=DIAL_DIGIT[hhmm[i]==':'?10:hhmm[i]-'0'].width+2;
    int bx=74-(total-2)/2;
    for(int i=0;i<5;++i){
      const auto& g=DIAL_DIGIT[hhmm[i]==':'?10:hhmm[i]-'0'];
      glyphs[glyphCount++]=place(g,bx+g.width/2,95);bx+=g.width+2;
    }
    if(full){
      diamond(dial,(d.tm_hour%12+d.tm_min/60.0f)*0.5235987756f,31,8,5);
      diamond(dial,d.tm_min*0.1047197551f,51,10,4);
      dial.fillCircle(74,67,4,1);
    }
    float a=d.tm_sec*0.1047197551f;
    red.drawLine(74-lroundf(sinf(a)*10),67+lroundf(cosf(a)*10),
                 74+lroundf(sinf(a)*51),67-lroundf(cosf(a)*51),1);
    red.fillCircle(74,67,2,1);
    uint16_t scan[149];
    const uint8_t* b=dial.getBuffer(); const uint8_t* r=red.getBuffer();
    int x0=0,y0=0,x1=148,y1=138;
    if(!full){
      x0=x1=74;y0=y1=67;
      const int seconds[]={lastSecond,d.tm_sec};
      for(int sec:seconds){
        float a=sec*0.1047197551f;
        const int lens[]={-10,51};
        for(int len:lens){
          int x=74+lroundf(sinf(a)*len),y=67-lroundf(cosf(a)*len);
          x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);
        }
      }
      x0=std::max(0,x0-3);x1=std::min(148,x1+3);y0=std::max(0,y0-3);y1=std::min(138,y1+3);
    }
    const int w=x1-x0+1,h=y1-y0+1;
    dialPixels+=uint32_t(w)*h;
    aap_spi::NativeStream stream;
    t.startWrite();t.setAddrWindow(82+x0,66+y0,w,h);
    for(int y=y0;y<=y1;++y){
      for(int x=x0;x<=x1;++x){
        int pos=y*19+x/8; uint8_t bit=0x80>>(x&7);
        scan[x]=(r[pos]&bit)?RED:(b[pos]&bit)?BLACK:PAPER;
      }
      // Composite font coverage over paper, but leave hands and second hand on top.
      for(int i=0;i<glyphCount;++i){
        const auto& p=glyphs[i];const auto& g=*p.glyph;int gy=y-p.y;
        if(gy<0||gy>=g.height)continue;
        int stride=(g.width+1)/2;
        for(int gx=0;gx<g.width;++gx){
          int x=p.x+gx;if(x<x0||x>x1||scan[x]!=PAPER)continue;
          uint8_t v=pgm_read_byte(g.bits+gy*stride+gx/2);
          uint8_t a=gx&1?v&15:v>>4;
          if(a)scan[x]=ink(a);
        }
      }
      stream.append(scan+x0,w);
    }
    stream.finish();t.endWrite();
  }
public:
  uint32_t pixelsSent() const{return dialPixels;}
  bool ready() const{return dialCanvas&&redCanvas&&dialCanvas->getBuffer()&&redCanvas->getBuffer();}
  bool ensure(){
    if(ready())return true;
    release();
    dialCanvas.reset(new(std::nothrow) GFXcanvas1(149,139));
    if(dialCanvas&&dialCanvas->getBuffer())redCanvas.reset(new(std::nothrow) GFXcanvas1(149,139));
    if(!ready()){release();return false;}
    reset();return true;
  }
  void release(){
    if(!dialCanvas&&!redCanvas)return;
    redCanvas.reset();dialCanvas.reset();reset();
  }
  void reset(){lastSecond=lastDay=lastYear=lastMinute=lastIcon=lastFaceMinute=lastFaceHour=lastSignal=-1;lastIP="";lastWeather=UINT32_MAX;}
  void render(Adafruit_ST7789& t,const tm& d,const String& ip,uint32_t now,uint32_t traffic,bool seen,const Weather& w,const char* city,int rssi){
    if(lastDay<0)t.fillScreen(BLACK);
    if(lastWeather!=w.revision){weather(t,w,city);lastWeather=w.revision;}
    bool dayChanged=lastDay!=d.tm_yday||lastYear!=d.tm_year;
    if(dayChanged||lastIP!=ip){heading(t,d,ip);lastIP=ip;lastIcon=-1;}
    if(dayChanged||lastMinute!=d.tm_min){week(t,d);lastMinute=d.tm_min;}
    if(dayChanged)month(t,d);
    int icon=seen && now-traffic<900?((now-traffic)/120)%2:1;
    int signal=signalLevel(rssi);
    if(icon!=lastIcon||signal!=lastSignal){wifi(t,icon,signal);lastIcon=icon;lastSignal=signal;}
    bool full=dayChanged||lastSecond<0||lastFaceMinute!=d.tm_min||lastFaceHour!=d.tm_hour;
    if(full||lastSecond!=d.tm_sec){
      face(t,d,full);lastSecond=d.tm_sec;lastFaceMinute=d.tm_min;lastFaceHour=d.tm_hour;
    }
    lastDay=d.tm_yday;lastYear=d.tm_year;
  }
};
}
