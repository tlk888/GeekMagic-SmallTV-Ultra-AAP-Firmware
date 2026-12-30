#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_ST7789.h>
#include <algorithm>

namespace aap_spi {
// Board-specific HSPI helpers. The ST7789 expects high byte first; the
// ESP8266 core's writeBytes() reads its source as aligned uint32_t words.
// Call only inside a display transaction, with RAMWR already selected.
inline void writeWire(const uint16_t* alignedWire,size_t pixels){
  if(pixels)SPI.writeBytes(reinterpret_cast<const uint8_t*>(alignedWire),uint32_t(pixels)*2u);
}
// One RAMWR window per stream. Prime with the core driver before overlap.
static constexpr bool overlapEnabled=true;
  constexpr unsigned BURST_PIXELS=32;
  constexpr unsigned BURST_LENGTH=BURST_PIXELS*16u-1u;
  static_assert(BURST_LENGTH==511u && BURST_LENGTH<=SPIMMOSI,"RGB565 FIFO length");
class WireStream {
  bool primed=false;
public:
  static inline void drain(){while(SPI1CMD & SPIBUSY){}}
  template<bool unroll=false> inline bool send(const uint16_t* data,unsigned count){

    drain();
    if(!overlapEnabled||!primed||count!=BURST_PIXELS){
      writeWire(data,count);
      primed=count==BURST_PIXELS&&((SPI1U1>>SPILMOSI)&SPIMMOSI)==BURST_LENGTH;
      return false;
    }
    volatile uint32_t* fifo=&SPI1W0;
    if(unroll){
      // GIF and display stream buffers are 4-byte aligned. Use 32-bit loads
      // without aliasing RGB565 data. Never use on an unaligned buffer.
      static_assert(BURST_PIXELS==32,"Unrolled FIFO width");
      const auto* src=static_cast<const uint8_t*>(__builtin_assume_aligned(data,4));
      uint32_t word;
      __builtin_memcpy(&word,src+0,4);fifo[0]=word;
      __builtin_memcpy(&word,src+4,4);fifo[1]=word;
      __builtin_memcpy(&word,src+8,4);fifo[2]=word;
      __builtin_memcpy(&word,src+12,4);fifo[3]=word;
      __builtin_memcpy(&word,src+16,4);fifo[4]=word;
      __builtin_memcpy(&word,src+20,4);fifo[5]=word;
      __builtin_memcpy(&word,src+24,4);fifo[6]=word;
      __builtin_memcpy(&word,src+28,4);fifo[7]=word;
      __builtin_memcpy(&word,src+32,4);fifo[8]=word;
      __builtin_memcpy(&word,src+36,4);fifo[9]=word;
      __builtin_memcpy(&word,src+40,4);fifo[10]=word;
      __builtin_memcpy(&word,src+44,4);fifo[11]=word;
      __builtin_memcpy(&word,src+48,4);fifo[12]=word;
      __builtin_memcpy(&word,src+52,4);fifo[13]=word;
      __builtin_memcpy(&word,src+56,4);fifo[14]=word;
      __builtin_memcpy(&word,src+60,4);fifo[15]=word;
    }else for(unsigned i=0;i<BURST_PIXELS/2u;++i){
      uint32_t v;
      memcpy(&v,data+2*i,sizeof v);
      fifo[i]=v;
    }
    __sync_synchronize();
    SPI1CMD|=SPIBUSY;
    return true;
  }
};
class NativeStream {
  WireStream bus;
  alignas(4) uint16_t wire[BURST_PIXELS]{};
  unsigned used=0;
public:
  void append(const uint16_t* native,unsigned count){
    while(count){
      const unsigned take=std::min(count,BURST_PIXELS-used);
      for(unsigned i=0;i<take;++i)wire[used+i]=__builtin_bswap16(native[i]);
      used+=take;native+=take;count-=take;
      if(used==BURST_PIXELS){bus.send<true>(wire,used);used=0;}
    }
  }
  void finish(){
    if(used){bus.send(wire,used);used=0;}
    bus.drain();
  }
};
inline void writeSolid(uint16_t color,uint32_t pixels){
  alignas(4) uint16_t wire[BURST_PIXELS];
  const uint16_t swapped=__builtin_bswap16(color);
  const uint32_t initialized=(std::min(pixels,uint32_t(BURST_PIXELS))+1u)&~1u;
  for(uint32_t i=0;i<initialized;++i)wire[i]=swapped;
  if(pixels<=BURST_PIXELS){writeWire(wire,pixels);return;}
  WireStream bus;
  while(pixels>=BURST_PIXELS){
    bus.send<true>(wire,BURST_PIXELS);
    pixels-=BURST_PIXELS;
  }
  bus.drain();
  if(pixels)writeWire(wire,pixels);
}

// Keep Adafruit's initialization/rotation/commands and pixel primitives.
// Accelerate the virtual rectangle and line APIs used by all screens.
// All clipping takes place before converting coordinates to uint16_t.
class FastST7789 : public Adafruit_ST7789 {
  bool clippedRect(int16_t x,int16_t y,int16_t w,int16_t h,uint16_t color){
    int32_t left=x,top=y,ww=w,hh=h;
    if(!ww||!hh)return false;
    if(ww<0){left+=ww+1;ww=-ww;}
    if(hh<0){top+=hh+1;hh=-hh;}
    const int32_t right=std::min(left+ww,int32_t(width()));
    const int32_t bottom=std::min(top+hh,int32_t(height()));
    left=std::max(left,int32_t(0));top=std::max(top,int32_t(0));
    if(right<=left||bottom<=top)return false;
    const uint16_t rw=right-left,rh=bottom-top;
    setAddrWindow(left,top,rw,rh);
    const uint32_t count=uint32_t(rw)*rh;
    if(count<=4u)writeColor(color,count);
    else writeSolid(color,count);
    return true;
  }
public:
  FastST7789(int8_t cs,int8_t dc,int8_t rst):Adafruit_ST7789(cs,dc,rst){}
  void writeFillRect(int16_t x,int16_t y,int16_t w,int16_t h,uint16_t c) override{clippedRect(x,y,w,h,c);}
  void writeFastHLine(int16_t x,int16_t y,int16_t w,uint16_t c) override{clippedRect(x,y,w,1,c);}
  void writeFastVLine(int16_t x,int16_t y,int16_t h,uint16_t c) override{clippedRect(x,y,1,h,c);}
  void fillRect(int16_t x,int16_t y,int16_t w,int16_t h,uint16_t c) override{
    startWrite();clippedRect(x,y,w,h,c);endWrite();
  }
  void drawFastHLine(int16_t x,int16_t y,int16_t w,uint16_t c) override{fillRect(x,y,w,1,c);}
  void drawFastVLine(int16_t x,int16_t y,int16_t h,uint16_t c) override{fillRect(x,y,1,h,c);}
  void fillScreen(uint16_t c) override{fillRect(0,0,width(),height(),c);}
};
}
