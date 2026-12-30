#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>
#include "fast_display.h"
#include <memory>
#include <new>

namespace aap_gif {
constexpr uint8_t SLOTS=16;
constexpr uint32_t MAX_FILE=800u*1024u, RESERVE=32768;
inline String path(unsigned slot){return String("/aap-gif-")+slot+".gif";}
inline bool exists(unsigned slot){return slot>=1&&slot<=SLOTS&&LittleFS.exists(path(slot));}
inline int nextSlot(unsigned after){for(unsigned n=0;n<SLOTS;++n){unsigned s=(after+n)%SLOTS+1;if(exists(s))return s;}return 0;}
inline int read16(File& f){int a=f.read(),b=f.read();return a<0||b<0?-1:a|(b<<8);}
inline bool skip(File& f,unsigned n){return n<=f.size()-f.position()&&f.seek(f.position()+n);}
inline bool blocks(File& f){for(;;){int n=f.read();if(n<0)return false;if(!n)return true;if(!skip(f,n))return false;yield();}}
inline bool header(File& f,int& w,int& h,int& packed,int& bg){
  char sig[6];if(f.read(reinterpret_cast<uint8_t*>(sig),6)!=6||(memcmp(sig,"GIF87a",6)&&memcmp(sig,"GIF89a",6)))return false;
  w=read16(f);h=read16(f);packed=f.read();bg=f.read();
  return w>0&&w<=240&&h>0&&h<=240&&packed>=0&&bg>=0&&f.read()>=0;
}
// Validate the complete block structure before accepting an upload. Actual LZW
// data are also bounds-checked while decoding. Disposal 3 needs screen readback
// or a second framebuffer; reject it rather than render a corrupt animation.
inline bool validate(File& f){
  int w,h,p,b;if(!header(f,w,h,p,b))return false;
  if((p&128)&&!skip(f,3u*(2u<<(p&7))))return false;
  unsigned frames=0;uint32_t started=millis();
  for(;;){
    if(millis()-started>8000u)return false;
    int type=f.read();if(type==0x3b)return frames>=2;
    if(type==0x21){int ext=f.read();if(ext<0)return false;
      if(ext==0xf9){if(f.read()!=4)return false;int flags=f.read();if(flags<0||((flags>>2)&7)>2||!skip(f,3)||f.read()!=0)return false;}
      else if(ext==0x01||!blocks(f))return false;
    }else if(type==0x2c){
      int x=read16(f),y=read16(f),fw=read16(f),fh=read16(f),flags=f.read();
      if(x<0||y<0||fw<=0||fh<=0||x+fw>w||y+fh>h||flags<0)return false;
      if(flags&128){if(!skip(f,3u*(2u<<(flags&7))))return false;}else if(!(p&128))return false;
      int bits=f.read();if(bits<2||bits>8||!blocks(f))return false;
      if(++frames>10000)return false;
    }else return false;
    yield();
  }
}
class Player {
  struct Work {
    static constexpr uint32_t BYTES=6144u+4096u+4096u;
    std::unique_ptr<uint8_t[]> prefix,suffix,stack;
    std::unique_ptr<uint16_t[]> wide;
    bool allocate(bool useWide){
      if(useWide)wide.reset(new(std::nothrow) uint16_t[4096]);
      if(!wide){
        prefix.reset(new(std::nothrow) uint8_t[6144]());
        if(!prefix)return false;
      }
      suffix.reset(new(std::nothrow) uint8_t[4096]);
      if(!suffix)return false;
      stack.reset(new(std::nothrow) uint8_t[4096]);
      return bool(stack);
    }
    // Low bytes are directly indexed. Two upper nibbles share a byte.
    // 4096 * 12 bits, no extra dictionary memory.
    __attribute__((always_inline)) inline unsigned parent(unsigned i)const{
      unsigned shift=(i&1u)*4u;
      return prefix[i]|(((unsigned(prefix[4096+(i>>1)])>>shift)&15u)<<8);
    }
    __attribute__((always_inline)) inline void setParent(unsigned i,unsigned v){
      if(wide){wide[i]=uint16_t(v);return;}
      prefix[i]=uint8_t(v);
      uint8_t& high=prefix[4096+(i>>1)];
      unsigned shift=(i&1u)*4u;
      high=uint8_t((high&~(15u<<shift))|((v>>8)<<shift));
    }
  };
  std::unique_ptr<Work> work;
  File file;
  uint16_t global[256]{},local[256]{};
  // ESP8266 SPI.writeBytes reads its source in 32-bit words. Align and
  // pad the line buffer so odd-length pixel runs are safe too.
  alignas(4) uint16_t scan[242]{};
  uint8_t row[240];
  alignas(4) uint8_t buffer[1024];
  unsigned frameExtended=0;
  uint32_t lastPromotionCheck=0;
  size_t cursor=0,available=0;
  unsigned globalCount=0,colors=0;
  uint16_t* palette=nullptr;
  int width=0,height=0,ox=0,oy=0,x=0,y=0,w=0,h=0,py=0,pass=0;
  int prevX=0,prevY=0,prevW=0,prevH=0,prevDispose=0;
  int dispose=0,transparent=-1;uint16_t background=0;
  bool interlace=false,inside=false,firstFrame=true;
  unsigned delayMs=100,blockLeft=0,minBits=0,codeBits=0,clearCode=0,endCode=0,nextCode=0,stackSize=0,bitCount=0;
  uint32_t bitBuffer=0,due=0,pixelCount=0;
  uint32_t lastHeapCheck=0;
  uint32_t frameStarted=0,lastFrameDone=0;
  int previous=-1,first=0;
  uint32_t readUs=0,readCalls=0,lastExpandAccum=0;
  bool refill(){
    const uint32_t start=micros();
    const int n=file.read(buffer,readCapacity());
    readUs+=micros()-start;++readCalls;
    cursor=0;available=n>0?size_t(n):0;
    return available!=0;
  }
  inline int byte(){
    if(cursor==available&&!refill())return -1;
    return buffer[cursor++];
  }
  int word(){int a=byte(),b=byte();return a<0||b<0?-1:a|(b<<8);}
  bool skipBytes(unsigned n){
    while(n){
      if(cursor==available&&!refill())return false;
      const unsigned take=std::min(n,unsigned(available-cursor));
      cursor+=take;n-=take;
    }
    return true;
  }
  bool skipBlocks(){for(;;){int n=byte();if(n<0)return false;if(!n)return true;if(!skipBytes(n))return false;yield();}}
  bool readPalette(uint16_t* p,unsigned n){for(unsigned i=0;i<n;++i){int r=byte(),g=byte(),b=byte();if(r<0||g<0||b<0)return false;p[i]=__builtin_bswap16(uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3)));}return true;}
  bool restart(Adafruit_ST7789& t,bool newPlayback=false){
    if(!file.seek(0))return false;
    cursor=available=0;
    char sig[6];for(char& c:sig){int v=byte();if(v<0)return false;c=char(v);}
    if(memcmp(sig,"GIF87a",6)&&memcmp(sig,"GIF89a",6))return false;
    width=word();height=word();int p=byte(),bg=byte();
    if(width<1||width>240||height<1||height>240||p<0||bg<0||byte()<0)return false;
    globalCount=p&128?2u<<(p&7):0;
    if(!readPalette(global,globalCount))return false;
    background=bg<(int)globalCount?__builtin_bswap16(global[bg]):0;ox=(240-width)/2;oy=(240-height)/2;
    prevDispose=0;dispose=0;transparent=-1;inside=false;firstFrame=true;delayMs=100;
    // Outside the GIF canvas is cleared on entry only. The first frame
    // decides whether the canvas itself actually needs a background fill.
    // Keep the previous frame visible. startFrame clears the canvas for
    // partial or transparent first images. Only erase exposed margins here.
    if(newPlayback){
      if(oy)t.fillRect(0,0,240,oy,0);
      if(oy+height<240)t.fillRect(0,oy+height,240,240-oy-height,0);
      if(ox)t.fillRect(0,oy,ox,height,0);
      if(ox+width<240)t.fillRect(ox+width,oy,240-ox-width,height,0);
    }
    return true;
  }
  unsigned codeMask=0;
  void resetCodes(){codeBits=minBits+1;codeMask=(1u<<codeBits)-1;nextCode=endCode+1;previous=-1;}
  __attribute__((always_inline)) inline int code(){
    while(bitCount<codeBits){
      if(!blockLeft){int n=byte();if(n<=0)return -1;blockLeft=n;}
      // Never cross a GIF sub-block or a file buffer boundary. Leave
      // enough headroom for all incoming bits, including 12-bit codes.
      if(bitCount<=8&&blockLeft>=3&&available-cursor>=3){
        const uint8_t* src=buffer+cursor;
        const uint32_t bits=src[0]|(uint32_t(src[1])<<8)|(uint32_t(src[2])<<16);
        cursor+=3;blockLeft-=3;bitBuffer|=bits<<bitCount;bitCount+=24;
      }else if(blockLeft>=2&&available-cursor>=2){
        const uint32_t pair=buffer[cursor]|(uint32_t(buffer[cursor+1])<<8);
        cursor+=2;blockLeft-=2;bitBuffer|=pair<<bitCount;bitCount+=16;
      }else{
        int b=byte();if(b<0)return -1;--blockLeft;bitBuffer|=uint32_t(b)<<bitCount;bitCount+=8;
      }
    }
    int c=bitBuffer&codeMask;bitBuffer>>=codeBits;bitCount-=codeBits;return c;
  }
  // Every dictionary entry is built exclusively from validated literals.
  // Expand backwards from the end of the stack, then consume forwards.
  // The unconsumed suffix survives across scanline boundaries.
  // A prefetched code belongs to the current dictionary and is consumed once.
  __attribute__((always_inline)) inline int pixel(int pending=-3){
    Work& dict=*work;
    uint8_t* const end=dict.stack.get()+4096;
    if(stackSize){const int v=end[-int(stackSize)];--stackSize;return v;}
    for(unsigned tries=0;tries<4096;++tries){
      int c=pending==-3?code():pending;
      pending=-3;
      if(c<0)return -1;
      if(c==int(clearCode)){resetCodes();continue;}
      if(c==int(endCode))return -2;
      if(c>int(nextCode)||c>=4096)return -1;
      const int in=c;
      if(c>=int(clearCode)){
        uint8_t* const limit=dict.stack.get()+1;
        const uint8_t* const tails=dict.suffix.get();
        uint8_t* out=end;
        if(c==int(nextCode)){
          if(previous<0)return -1;
          *--out=uint8_t(first);c=previous;
        }
        // Each stored parent predates its child in this dictionary.
        // Keep the depth guard even when reading corrupt input.
        const uint16_t* const parents=dict.wide.get();
        while(c>=int(clearCode)){
          if(c<=int(endCode)||c>=int(nextCode)||out==limit)return -1;
          *--out=tails[c];c=parents?parents[c]:dict.parent(c);
        }
        stackSize=unsigned(end-out);
      }
      if(unsigned(c)>=colors)return -1;
      first=c;
      if(previous>=0&&nextCode<4096){
        dict.setParent(nextCode,previous);dict.suffix[nextCode]=uint8_t(c);++nextCode;
        if(nextCode>codeMask&&codeBits<12){++codeBits;codeMask=(codeMask<<1)|1u;}
      }
      previous=in;return c;
    }
    return -1;
  }
  template<bool direct> __attribute__((optimize("O3"))) bool decodeRow(unsigned requested=0){
    unsigned pos=0;
    const unsigned count=requested?requested:unsigned(w);
    const uint8_t* const end=work->stack.get()+4096;
    const uint16_t* const lut=palette;
    while(pos<count){
      if(!stackSize){
        const int p=pixel();
        if(p<0)return false;
        if(direct)scan[pos]=lut[p];else row[pos]=uint8_t(p);
        ++pos;
        if(!stackSize)continue;
      }
      // Frequent two-symbol phrases need just one pending byte.
      if(stackSize==1 && pos<count){
        const uint8_t v=end[-1];
        if(direct)scan[pos]=lut[v];else row[pos]=v;
        ++pos;stackSize=0;continue;
      }
      const unsigned take=std::min(stackSize,count-pos);
      const uint8_t* src=end-stackSize;
      if(direct){
        unsigned i=0;
        for(;i+1<take;i+=2){
          scan[pos+i]=lut[src[i]];
          scan[pos+i+1]=lut[src[i+1]];
        }
        if(i<take)scan[pos+i]=lut[src[i]];
      }else{
        for(unsigned i=0;i<take;++i)row[pos+i]=src[i];
      }
      stackSize-=take;pos+=take;
    }
    return true;
  }
  // Opaque wide-dictionary path. Keep the 0.4.24 decoder for all
  // control codes, KwKwK, long phrases and phrases split across bursts.
  template<bool extended> __attribute__((optimize("O3"))) bool decodeShort(unsigned count){
    const uint16_t* const lut=palette;
    uint16_t* const parents=work->wide.get();
    uint8_t* const tails=work->suffix.get();
    uint8_t* const end=work->stack.get()+4096;
    unsigned pos=0;
    while(pos<count){
      if(stackSize){
        const unsigned take=std::min(stackSize,count-pos);
        const uint8_t* src=end-stackSize;
        for(unsigned j=0;j<take;++j)scan[pos+j]=lut[src[j]];
        pos+=take;stackSize-=take;
        continue;
      }
      const int raw=code();
      if(raw<0)return false;
      const unsigned in=unsigned(raw);
      unsigned head=in,len=1,mid=0,extra=0;
      if(in>=clearCode){
        len=0;
        if(in>endCode&&in<nextCode&&count-pos>=2){
          const unsigned parent=parents[in];
          // Parents strictly predate their children. Entries are populated
          // only from previously validated literals and phrases.
          if(parent<clearCode){head=parent;len=2;}
          else if(parent>endCode&&parent<in&&count-pos>=3){
            head=parents[parent];
            if(head<clearCode){mid=parent;len=3;}
            else if(extended&&singlePass){
              // Already visited in and parent. Continue from their ancestor
              // once, carrying remaining suffix bytes across SPI bursts.
              uint8_t* out=end;
              *--out=tails[in];*--out=tails[parent];
              unsigned child=parent;
              do{
                if(head<=endCode||head>=child||out==end-4095)return false;
                *--out=tails[head];child=head;head=parents[child];
              }while(head>=clearCode);
              stackSize=unsigned(end-out);
              len=1; // emit the literal now, drain suffix before next code
              ++frameExtended;
            }
            else if(extended&&count-pos>=4){
              // Cache up to three additional suffixes in one register.
              // Do not touch the output until the full phrase fits.
              unsigned child=parent;
              for(unsigned n=4;n<=6&&n<=count-pos;++n){
                if(head<=endCode||head>=child)break;
                extra=(extra<<8)|tails[head];
                child=head;head=parents[child];
                if(head<clearCode){mid=parent;len=n;break;}
              }
            }
          }
        }
        if(!len){
          const int value=pixel(raw);
          if(value<0)return false;
          scan[pos++]=lut[value];
          continue;
        }
      }
      if(head>=colors)return false;
      scan[pos++]=lut[head];
      if(extended&&len>=4){
        ++frameExtended;
        scan[pos++]=lut[extra&255u];
        if(len>=5)scan[pos++]=lut[(extra>>8)&255u];
        if(len==6)scan[pos++]=lut[extra>>16];
      }
      if(len>=3)scan[pos++]=lut[tails[mid]];
      if(len>=2)scan[pos++]=lut[tails[in]];
      first=int(head);
      if(previous>=0&&nextCode<4096){
        parents[nextCode]=uint16_t(previous);
        tails[nextCode]=uint8_t(head);
        ++nextCode;
        if(nextCode>codeMask&&codeBits<12){++codeBits;codeMask=(codeMask<<1)|1u;}
      }
      previous=raw;
    }
    return true;
  }
  bool startFrame(Adafruit_ST7789& t){
    // Process a bounded number of extension blocks before yielding to the web.
    for(unsigned n=0;n<16;++n){
      int type=byte();
      if(type==0x3b){if(!restart(t))return false;continue;}
      if(type==0x21){int ext=byte();if(ext<0)return false;
        if(ext==0xf9){if(byte()!=4)return false;int flags=byte(),d=word(),tr=byte();
          if(flags<0||d<0||tr<0||byte()!=0)return false;
          dispose=(flags>>2)&7;if(dispose>2)return false;transparent=flags&1?tr:-1;
          delayMs=d?constrain(unsigned(d)*10u,20u,60000u):100u;
        }else if(ext==0x01||!skipBlocks())return false;
        continue;
      }
      if(type!=0x2c)return false;
      x=word();y=word();w=word();h=word();int flags=byte();
      if(x<0||y<0||w<1||h<1||x+w>width||y+h>height||flags<0)return false;
      const bool opaque=transparent<0;
      if(firstFrame){
        if(!opaque)background=0;
        if(!opaque||x!=0||y!=0||w!=width||h!=height)t.fillRect(ox,oy,width,height,background);
      }
      firstFrame=false;
      // Skip a redundant clear if an opaque next frame covers the entire
      // disposal rectangle (common in full-frame browser-generated GIFs).
      if(prevDispose==2&&!(opaque&&x<=prevX&&y<=prevY&&x+w>=prevX+prevW&&y+h>=prevY+prevH))
        t.fillRect(ox+prevX,oy+prevY,prevW,prevH,background);
      palette=global;colors=globalCount;
      if(flags&128){colors=2u<<(flags&7);if(!readPalette(local,colors))return false;palette=local;}
      if(!colors)return false;
      int bits=byte();if(bits<2||bits>8)return false;
      minBits=bits;clearCode=1u<<minBits;endCode=clearCode+1;resetCodes();
      stackSize=bitCount=blockLeft=0;bitBuffer=0;py=pass=0;pixelCount=0;interlace=flags&64;inside=true;return true;
    }
    return true;
  }
  // Opaque GIF rows only. The first transfer uses the core driver
  // to establish the correct FIFO length. Never leave HSPI busy on exit.
  bool overlapRows(Adafruit_ST7789& t,bool& streamWindow,unsigned rows){
    if(!streamWindow){
      t.setAddrWindow(ox+x,oy+y+py,w,h-py);
      streamWindow=true;
    }
    const uint32_t started=micros();
    uint32_t decodingTime=0;
    unsigned remaining=unsigned(w)*rows;
    aap_spi::WireStream bus;
    const bool direct=shortLzw&&wideDictionary();
    while(remaining){
      const unsigned take=std::min(remaining,unsigned(aap_spi::BURST_PIXELS));
      const uint32_t begin=micros();
      const bool valid=direct?(extendedLzw?decodeShort<true>(take):decodeShort<false>(take)):decodeRow<true>(take);
      if(direct)frameShort=true;
      decodingTime+=micros()-begin;
      if(!valid){bus.drain();return false;}
      if(fastFifo?bus.send<true>(scan,take):bus.send(scan,take))frameOverlap=true;
      remaining-=take;
    }
    bus.drain();
    py+=int(rows);decodeUs+=decodingTime;drawUs+=micros()-started-decodingTime;
    return true;
  }
  void drawRow(Adafruit_ST7789& t,bool& streamWindow){
    // setAddrWindow leaves DC in data mode. The TFT is on hardware HSPI
    // (the 3-pin Adafruit constructor). Bulk FIFO writes avoid the generic
    // Adafruit 16-bit SPI transfer loop on every pixel.
    // A transparency flag alone does not require separate windows per row.
    if(transparent<0 || !memchr(row,transparent,w)){
      if(!streamWindow)t.setAddrWindow(ox+x,oy+y+py,w,interlace?1:h-py);
      streamWindow=!interlace;
      if(transparent>=0)for(int i=0;i<w;++i)scan[i]=palette[row[i]];
      aap_spi::writeWire(scan,w);
    }else{
      streamWindow=false;
      int i=0;
      while(i<w){
        while(i<w&&row[i]==transparent)++i;
        int start=i;
        while(i<w&&row[i]!=transparent){scan[i-start]=palette[row[i]];++i;}
        if(i>start){t.setAddrWindow(ox+x+start,oy+y+py,i-start,1);aap_spi::writeWire(scan,i-start);}
      }
    }
    if(!interlace)++py;
    else {static const int starts[]={0,4,2,1},steps[]={8,8,4,2};py+=steps[pass];while(py>=h&&pass<3)py=starts[++pass];}
  }
public:
  // Keep RAM for TCP, web diagnostics, and the filesystem. Heavy requests
  // release the decoder before parsing; never simply remove the RAM guard.
  static constexpr uint32_t HEAP_RESERVE=10240u, BLOCK_RESERVE=3072u;
  const char* error="";
  int slot=0;
  uint32_t heapBefore=0,blockBefore=0,heapAfter=0,blockAfter=0;
  uint32_t framesPlayed=0,lateFrames=0,lastDecodeMs=0,lastPeriodMs=0,lastTargetMs=0,lastFramePixels=0;
  uint32_t lastReadUs=0,lastReadCalls=0,lastExpandUs=0;
  uint32_t drawUs=0,decodeUs=0,lastDrawUs=0,lastDecodeUs=0,statsStart=0;
  uint32_t lastFrameDoneMs()const{return lastFrameDone;}
  bool dueNow(uint32_t now)const{return inside||int32_t(now-due)>=0;}
  float averageFps()const{
    const uint32_t elapsed=lastFrameDone-statsStart;
    return framesPlayed&&elapsed?1000.0f*framesPlayed/elapsed:0.0f;
  }
  bool active()const{return bool(file);}
  bool wideDictionary()const{return work&&bool(work->wide);}
  uint32_t promotions=0;
  // Every image descriptor initializes a fresh LZW table. Swap only
  // between images and keep the compact table on allocation failure.
  void preferWide(uint32_t now){
    if(!active()||!work||inside||work->wide||!shortLzw||now-lastPromotionCheck<3000u)return;
    lastPromotionCheck=now;
    // Keep at least 5 KiB during the swap and >11 KiB afterwards.
    if(ESP.getFreeHeap()<13600u||ESP.getMaxFreeBlockSize()<8256u)return;
    std::unique_ptr<uint16_t[]> next(new(std::nothrow) uint16_t[4096]);
    if(!next||ESP.getFreeHeap()<HEAP_RESERVE+1024u-6144u||
       ESP.getMaxFreeBlockSize()<BLOCK_RESERVE)return;
    work->wide=std::move(next);
    work->prefix.reset();
    ++promotions;
  }
  bool decoding()const{return inside;}
  void stop(){file.close();work.reset();cursor=available=0;slot=0;inside=false;}
  uint32_t failedHeap=0;
  bool memoryBlocked=false;
  static constexpr bool extendedLzw=true;
  static constexpr bool singlePass=true,fastFifo=true;
  unsigned lastExtended=0;
  unsigned readCapacity()const{return sizeof buffer;}
  static constexpr bool shortLzw=true;
  bool frameShort=false,lastShort=false;
  static constexpr bool groupRows=true;
  bool frameOverlap=false,lastOverlap=false;
  bool start(Adafruit_ST7789& t,int s){
    lastPromotionCheck=millis();memoryBlocked=false;lastExtended=0;lastOverlap=false;lastShort=false;
    // Only an uninterrupted album switch may own an existing workspace.
    // The next image resets all LZW indices before reading any codes.
    if(active()&&!inside&&work){
      file.close();cursor=available=0;slot=0;
    }else stop();
    error="";
    heapBefore=ESP.getFreeHeap();blockBefore=ESP.getMaxFreeBlockSize();heapAfter=heapBefore;blockAfter=blockBefore;
    const String filename=path(s);
    file=LittleFS.open(filename,"r");
    if(!file){stop();error="Bad GIF";return false;}
    if(!work){
      // Split the LZW dictionary into 6/4/4 KiB blocks rather than require
      // one contiguous 14 KiB block (often impossible after web requests).
      if(ESP.getFreeHeap()<Work::BYTES+HEAP_RESERVE+256u||ESP.getMaxFreeBlockSize()<6144u){
        memoryBlocked=true;stop();error="Not enough RAM";return false;
      }
      work.reset(new(std::nothrow) Work{});
      const bool fast=ESP.getFreeHeap()>=Work::BYTES+HEAP_RESERVE+5120u&&ESP.getMaxFreeBlockSize()>=8192u;
      bool ok=work&&work->allocate(fast);
      if(work&&work->wide&&(!ok||ESP.getFreeHeap()<HEAP_RESERVE+1024u||ESP.getMaxFreeBlockSize()<BLOCK_RESERVE)){
        work.reset();work.reset(new(std::nothrow) Work{});
        ok=work&&work->allocate(false);
      }
      if(!ok){memoryBlocked=true;stop();error="Not enough RAM";return false;}
    }
    heapAfter=ESP.getFreeHeap();blockAfter=ESP.getMaxFreeBlockSize();
    if(heapAfter<HEAP_RESERVE||blockAfter<BLOCK_RESERVE){memoryBlocked=true;stop();error="GIF memory reserve";return false;}
    if(!restart(t,true)){stop();error="Bad GIF";return false;}
    framesPlayed=lateFrames=lastDecodeMs=lastPeriodMs=lastTargetMs=lastFramePixels=lastFrameDone=0;
    slot=s;due=millis();statsStart=due;lastReadUs=lastReadCalls=lastExpandUs=lastDrawUs=lastDecodeUs=0;lastHeapCheck=due;return true;
  }
  bool tick(Adafruit_ST7789& t){
    if(!file)return false;
    if(millis()-lastHeapCheck>=1000u){
      lastHeapCheck=millis();
      const uint32_t freeNow=ESP.getFreeHeap();
      if(freeNow<8192u){
        failedHeap=freeNow;memoryBlocked=true;stop();error="GIF memory reserve";return false;
      }
    }
    if(!inside&&int32_t(millis()-due)<0)return true;
    if(!inside){frameExtended=0;frameShort=false;frameOverlap=false;lastExpandAccum=readUs=readCalls=drawUs=decodeUs=0;frameStarted=millis();if(!startFrame(t)){stop();error="Invalid GIF blocks";return false;}}
    if(!inside)return true;
    // Yield to the main loop in bounded slices, not after every row and
    // not after every pixel's millis() call.
    const uint32_t begin=micros();
    bool streamWindow=false;
    t.startWrite();
    do{
      const uint32_t rowStart=micros(),ioBefore=readUs;
      unsigned rows=1;
      if(aap_spi::overlapEnabled&&!interlace&&transparent<0&&w>=96){
        const uint32_t before=decodeUs;
        // Non-interlaced opaque pixels form one continuous RAMWR stream.
        // Four 240-pixel rows fit exactly 30 FIFO transfers. No extra RAM.
        if(groupRows)rows=std::min(4u,unsigned(h-py));
        if(!overlapRows(t,streamWindow,rows)){t.endWrite();stop();error="Invalid GIF pixels";return false;}
        lastExpandAccum+=(decodeUs-before)-(readUs-ioBefore);
      }else{
        if(!((transparent<0 ? decodeRow<true>() : decodeRow<false>()))){t.endWrite();stop();error="Invalid GIF pixels";return false;}
        const uint32_t decoded=micros();decodeUs+=decoded-rowStart;
        lastExpandAccum+=(decoded-rowStart)-(readUs-ioBefore);
        drawRow(t,streamWindow);drawUs+=micros()-decoded;
      }
      pixelCount+=uint32_t(w)*rows;
      if(pixelCount==uint32_t(w)*h){
        t.endWrite();
        if((pixel()!=-2||!skipBytes(blockLeft)||!skipBlocks())){stop();error="Invalid GIF end";return false;}
        lastExtended=frameExtended;lastShort=frameShort;lastOverlap=frameOverlap;lastDrawUs=drawUs;lastDecodeUs=decodeUs;
        lastReadUs=readUs;lastReadCalls=readCalls;lastExpandUs=lastExpandAccum;
        prevX=x;prevY=y;prevW=w;prevH=h;prevDispose=dispose;
        const uint32_t done=millis();lastDecodeMs=done-frameStarted;lastTargetMs=delayMs;lastFramePixels=pixelCount;
        if(framesPlayed)lastPeriodMs=done-lastFrameDone;
        lastFrameDone=done;++framesPlayed;
        if(lastDecodeMs>delayMs)++lateFrames;
        // The frame delay is the intended start-to-start interval. Don't
        // add a second full delay on top of the time spent decoding/drawing.
        due=frameStarted+delayMs;
        dispose=0;transparent=-1;delayMs=100;inside=false;return true;
      }
    }while(micros()-begin<9000u);
    t.endWrite();
    return true;
  }
};
}
