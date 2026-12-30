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
inline String slotPath(unsigned slot,bool packed){return String("/aap-gif-")+slot+(packed?".aap":".gif");}
inline String path(unsigned slot){
  String old=slotPath(slot,false);
  return LittleFS.exists(old)?old:slotPath(slot,true);
}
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
// AAP1 and AAP2 token grammar is shared by the upload validator and the renderer.
// op 0 = literals, 1 = solid, 2 = copy the preceding row of this rectangle.
struct PackedFrame {
  bool v2=false;
  unsigned bits=0,reservoir=0,availableBits=0;
  unsigned left=0,op=0,value=0,entries=0;
  int x=0,y=0,w=0,h=0,delayMs=0;
  template<class Read> static int le(Read& read){
    int lo=read(),hi=read();return lo<0||hi<0?-1:lo|(hi<<8);
  }
  template<class Read> int begin(Read& read,int width,int height,bool first,uint16_t* pal){
    delayMs=le(read);
    if(!delayMs)return 0;
    if(delayMs<20||delayMs>60000)return -1;
    x=read();y=read();w=read();h=read();
    int n=le(read);
    if(x<0||y<0||w<1||h<1||x+w>width||y+h>height||n<0||n>256)return -1;
    if(first&&(w!=width||h!=height||!n))return -1;
    if(n)entries=unsigned(n);
    for(int i=0;i<n;++i){
      int v=le(read);if(v<0)return -1;
      if(pal)pal[i]=uint16_t(v);
    }
    bits=1;while((1u<<bits)<entries)++bits;
    left=0;return 1;
  }
  template<class Read> bool line(Read& read,int rowNum,uint8_t* row){
    int pos=0;
    while(pos<w){
      if(!left){
        int tag=read();if(tag<0||(!v2&&tag>=192))return false;
        op=unsigned(tag)>>6;
        if(op==3){reservoir=availableBits=0;}
        int n=(tag&63)+1;
        if(n==64)n=le(read);
        if(n<=0||n>(h-rowNum)*w-pos||(op==2&&!rowNum))return false;
        left=unsigned(n);
        if(op==1){value=unsigned(read());if(value>=entries)return false;}
      }
      const unsigned take=std::min(left,unsigned(w-pos));
      if(op==0){
        for(unsigned j=0;j<take;++j){
          unsigned v=unsigned(read());if(v>=entries)return false;
          if(row)row[pos+j]=uint8_t(v);
        }
      }else if(op==3){
        // AAP2 literal indices, low bits first. Tokens may span rows.
        for(unsigned j=0;j<take;++j){
          if(availableBits<bits){
            int b=read();if(b<0)return false;
            reservoir|=unsigned(b)<<availableBits;availableBits+=8;
          }
          unsigned v=reservoir&((1u<<bits)-1);
          reservoir>>=bits;availableBits-=bits;
          if(v>=entries)return false;
          if(row)row[pos+j]=uint8_t(v);
        }
      }else if(op==1&&row)memset(row+pos,value,take);
      // op 2 retains the indices already in row[].
      pos+=int(take);left-=take;
    }
    return true;
  }
};
inline bool validatePacked(File& f){
  uint8_t buf[256];size_t at=0,used=0;
  auto read=[&]()->int{
    if(at==used){int n=f.read(buf,sizeof buf);if(n<=0)return -1;at=0;used=size_t(n);}
    return buf[at++];
  };
  if(read()!='A'||read()!='A'||read()!='P')return false;
  int version=read();if(version!='1'&&version!='2')return false;
  int w=read(),h=read();if(w<1||w>240||h<1||h>240)return false;
  PackedFrame frame;frame.v2=version=='2';
  uint32_t start=millis();
  for(unsigned n=0;n<=400;++n){
    int result=frame.begin(read,w,h,n==0,nullptr);
    if(!result)return n>=2&&at==used&&f.position()==f.size();
    if(result<0||n==400)return false;
    for(int i=0;i<frame.h;++i){
      if(!frame.line(read,i,nullptr))return false;
      if((i&31)==0){yield();if(millis()-start>8000u)return false;}
    }
  }
  return false;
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
    const int n=file.read(buffer,sizeof buffer);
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
  PackedFrame delta;
  bool packed=false;
  bool packedHeader(){
    if(!file.seek(0))return false;
    cursor=available=0;
    if(byte()!='A'||byte()!='A'||byte()!='P')return false;
    int version=byte();if(version!='1'&&version!='2')return false;
    delta.v2=version=='2';
    width=byte();height=byte();
    if(width<1||height<1||width>240||height>240)return false;
    ox=(240-width)/2;oy=(240-height)/2;
    firstFrame=true;inside=false;transparent=-1;interlace=false;
    return true;
  }
  bool packedStart(){
    auto read=[this](){return byte();};
    int result=delta.begin(read,width,height,firstFrame,global);
    if(!result){
      if(firstFrame||!packedHeader())return false;
      result=delta.begin(read,width,height,true,global);
    }
    if(result!=1)return false;
    x=delta.x;y=delta.y;w=delta.w;h=delta.h;delayMs=unsigned(delta.delayMs);
    py=0;pixelCount=0;firstFrame=false;inside=true;return true;
  }
  bool packedLine(){
    auto read=[this](){return byte();};
    if(!delta.line(read,py,row))return false;
    for(int i=0;i<w;++i)scan[i]=global[row[i]];
    return true;
  }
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
    if(newPlayback)t.fillScreen(0);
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
  __attribute__((always_inline)) inline int pixel(){
    Work& dict=*work;
    uint8_t* const end=dict.stack.get()+4096;
    if(stackSize){const int v=end[-int(stackSize)];--stackSize;return v;}
    for(unsigned tries=0;tries<4096;++tries){
      int c=code();if(c<0)return -1;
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
  // Experimental, session-only. The first transfer uses the core driver
  // to establish the correct FIFO length. Never leave HSPI busy on exit.
  static constexpr unsigned BURST_PIXELS=32;
  static constexpr unsigned BURST_LENGTH=BURST_PIXELS*16u-1u;
  static_assert(BURST_LENGTH==511u && BURST_LENGTH<=SPIMMOSI,"RGB565 FIFO length");
  static inline void drainPanel(){while(SPI1CMD & SPIBUSY){}}
  bool overlapRow(Adafruit_ST7789& t,bool& streamWindow){
    if(!streamWindow){
      t.setAddrWindow(ox+x,oy+y+py,w,h-py);
      streamWindow=true;
    }
    const uint32_t started=micros();
    uint32_t decodingTime=0;
    unsigned remaining=unsigned(w);
    bool primed=false;
    while(remaining){
      const unsigned take=std::min(remaining,unsigned(BURST_PIXELS));
      const uint32_t begin=micros();
      const bool valid=decodeRow<true>(take);
      decodingTime+=micros()-begin;
      drainPanel();
      if(!valid)return false;
      if(!primed||take!=BURST_PIXELS){
        aap_spi::writeWire(scan,take);
        primed=((SPI1U1>>SPILMOSI)&SPIMMOSI)==BURST_LENGTH;
      }else{
        volatile uint32_t* fifo=&SPI1W0;
        for(unsigned i=0;i<BURST_PIXELS/2u;++i){
          uint32_t v;
          memcpy(&v,scan+2*i,sizeof v);
          fifo[i]=v;
        }
        __sync_synchronize();
        SPI1CMD|=SPIBUSY;
        frameOverlap=true;
      }
      remaining-=take;
    }
    drainPanel();
    ++py;decodeUs+=decodingTime;drawUs+=micros()-started-decodingTime;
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
  bool dueNow(uint32_t now)const{return inside||int32_t(now-due)>=0;}
  float averageFps()const{
    const uint32_t elapsed=lastFrameDone-statsStart;
    return framesPlayed&&elapsed?1000.0f*framesPlayed/elapsed:0.0f;
  }
  bool active()const{return bool(file);}
  bool wideDictionary()const{return work&&bool(work->wide);}
  bool isV2()const{return delta.v2;}
  bool isPacked()const{return active()&&packed;}
  bool decoding()const{return inside;}
  void stop(){file.close();work.reset();slot=0;inside=false;}
  uint32_t failedHeap=0;
  bool memoryBlocked=false;
  bool overlapEnabled=false,frameOverlap=false,lastOverlap=false;
  bool start(Adafruit_ST7789& t,int s){
    memoryBlocked=false;lastOverlap=false;
    stop();error="";
    heapBefore=ESP.getFreeHeap();blockBefore=ESP.getMaxFreeBlockSize();heapAfter=heapBefore;blockAfter=blockBefore;
    const String filename=path(s);packed=filename.endsWith(".aap");
    file=LittleFS.open(filename,"r");
    if(!file){stop();error="Bad GIF";return false;}
    if(!packed){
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
    if(packed){if(!packedHeader()){stop();error="Bad AAP";return false;}t.fillScreen(0);}
    else if(!restart(t,true)){stop();error="Bad GIF";return false;}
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
    if(!inside){frameOverlap=false;lastExpandAccum=readUs=readCalls=drawUs=decodeUs=0;frameStarted=millis();if(!(packed?packedStart():startFrame(t))){stop();error="Invalid GIF blocks";return false;}}
    if(!inside)return true;
    // Yield to the main loop in bounded slices, not after every row and
    // not after every pixel's millis() call.
    const uint32_t begin=micros();
    bool streamWindow=false;
    t.startWrite();
    do{
      const uint32_t rowStart=micros(),ioBefore=readUs;
      if(overlapEnabled&&!packed&&!interlace&&transparent<0&&w>=96){
        const uint32_t before=decodeUs;
        if(!overlapRow(t,streamWindow)){t.endWrite();stop();error="Invalid GIF pixels";return false;}
        lastExpandAccum+=(decodeUs-before)-(readUs-ioBefore);
      }else{
        if(!(packed ? packedLine() : (transparent<0 ? decodeRow<true>() : decodeRow<false>()))){t.endWrite();stop();error="Invalid GIF pixels";return false;}
        const uint32_t decoded=micros();decodeUs+=decoded-rowStart;
        lastExpandAccum+=(decoded-rowStart)-(readUs-ioBefore);
        drawRow(t,streamWindow);drawUs+=micros()-decoded;
      }
      pixelCount+=uint32_t(w);
      if(pixelCount==uint32_t(w)*h){
        t.endWrite();
        if(!packed&&(pixel()!=-2||!skipBytes(blockLeft)||!skipBlocks())){stop();error="Invalid GIF end";return false;}
        lastOverlap=frameOverlap;lastDrawUs=drawUs;lastDecodeUs=decodeUs;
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
