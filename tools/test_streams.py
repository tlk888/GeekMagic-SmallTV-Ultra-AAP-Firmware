"""Reference-model boundary tests; these do not execute Xtensa code."""
from random import Random
from pathlib import Path
import gzip,re
rng=Random(410)
src=Path(__file__).resolve().parents[1]/"src"
assets=(src/"web_assets.h").read_text()
for key,raw in [("UI",(src/"mobile.js").read_text(encoding="utf8")),("GIF",(src/"gif_browser.h").read_text(encoding="utf8").split('R"AAPJS(')[1].split(')AAPJS"',1)[0]),("WEATHER",(src/"weather_browser.js").read_text(encoding="utf8"))]:
    data=bytes(map(int,assets.split(key+"_GZ[] PROGMEM={")[1].split("};")[0].strip().rstrip(",").split(",")))
    assert gzip.decompress(data)==raw.encode()
    # Simulate partial writes across 536-byte boundaries.
    out=bytearray()
    for i in range(0,len(data),536):
        block=data[i:i+536]
        while block:
            sent=min(len(block),rng.randrange(1,537))
            out.extend(block[:sent])
            block=block[sent:]
    assert out==data
prefix=bytearray(6144)
for _ in range(4):
    values=[rng.randrange(4096) for i in range(4096)]
    for i in rng.sample(range(4096),4096):
        v=values[i]
        prefix[i]=v&255
        shift=(i&1)*4
        k=4096+(i>>1)
        prefix[k]=(prefix[k]&~(15<<shift))|((v>>8)<<shift)
    assert [prefix[i]|(((prefix[4096+(i>>1)]>>((i&1)*4))&15)<<8) for i in range(4096)]==values
for block in [1,2,3,7,253,254,255]:
    data=rng.randbytes(8192)
    raw=int.from_bytes(data,"little")
    cursor=bitpos=bits=acc=0
    while bitpos+12<=len(data)*8:
        width=rng.randrange(3,13)
        while bits<width:
            n=min(3 if bits<=8 else 2,block-cursor%block,1024-cursor%1024,len(data)-cursor)
            assert n
            acc|=int.from_bytes(data[cursor:cursor+n],"little")<<bits
            cursor+=n
            bits+=8*n
        assert acc<2**32
        assert (acc&((1<<width)-1))==((raw>>bitpos)&((1<<width)-1))
        bits-=width
        acc>>=width
        bitpos+=width
s=(src/"main.cpp").read_text(encoding="utf8")
assert "chunkedResponse" not in s and "server.setContentLength(expected)" in s
assert "sent+=n;lastProgress=" in s and "millis()-lastProgress" in s
assert "if(room<=0){++httpNoRoom;return;}" in s
assert "while(pos<used)" not in s and "webPage.pump();" in s
print("Packed dictionary, bit reservoir, partial write models, gzip payloads OK")


# Compare phrase stacks against an independent full-string LZW dictionary,
# including the code-equals-next case and phrases spanning scanlines.
for alphabet in (4,16,256):
    table=[bytes([i]) for i in range(alphabet)]+[None,None]
    prev=None
    parent,suffix={},{}
    stack=bytearray(4096)
    expected=bytearray()
    actual=bytearray()
    for iteration in range(5000):
        k=len(table)
        code=rng.randrange(alphabet)
        if prev is not None and k<4096 and iteration%19==0:
            code=k
        elif k>alphabet+2 and iteration%4:
            code=rng.randrange(alphabet+2,k)
        word=table[code] if code!=k else table[prev]+table[prev][:1]
        expected.extend(word)
        c=code
        top=4096
        if c==k:
            top-=1
            stack[top]=first
            c=prev
        while c>=alphabet:
            top-=1
            stack[top]=suffix[c]
            c=parent[c]
        first=c
        actual.append(c)
        while top<4096:
            if top==4095:
                actual.append(stack[-1])
                top=4096
                continue
            take=min(4096-top,240-len(actual)%240)
            actual.extend(stack[top:top+take])
            top+=take
        if prev is not None and k<4096:
            parent[k]=prev
            suffix[k]=first
            table.append(table[prev]+word[:1])
        prev=code
    assert actual==expected
# Alternate two socket budgets; the stalled client must not block its peer.
payloads=[rng.randbytes(7333),rng.randbytes(4000)]
outputs=[bytearray(),bytearray()]
for cycle in range(300):
    for i in range(2):
        room=0 if i==0 and cycle<100 else rng.randrange(1,537)
        pos=len(outputs[i])
        outputs[i].extend(payloads[i][pos:pos+room])
    if cycle==99:
        assert not outputs[0] and outputs[1]==payloads[1]
assert outputs==payloads
print("Reference LZW phrases and independent socket progress OK")

for minimum in range(2,9):
    width=minimum+1
    mask=(1<<width)-1
    for next_code in range((1<<minimum)+2,4097):
        if next_code>mask and width<12:
            width+=1
            mask=(mask<<1)|1
        assert width==min(12,next_code.bit_length())
        assert mask==(1<<width)-1
assert s.index("if(gifWaiting){")<s.index("if(!gifAvailable())")
assert "player.memoryBlocked" in s and "gifLastLowHeap=player.failedHeap" in s
print("LZW width transitions and GIF recovery source checks OK")

# Model core priming, FIFO copy, draining before tails and transaction end.
for width in range(96,241):
    pixels=bytes(rng.randrange(256) for _ in range(width*2))
    for register in (255,511):
        sent=bytearray()
        pending=b""
        primed=False
        for start in range(0,len(pixels),64):
            block=pixels[start:start+64]
            sent.extend(pending)
            pending=b""
            if not primed or len(block)<64:
                sent.extend(block)
                primed=register==511
            else:
                pending=block[:(register+1)//8]
        sent.extend(pending)
        assert sent==pixels
print("SPI model: widths 96..240 including odd tails and length fallback OK")

# A transaction can end after any group. Neither the final short group nor
# the tail at a RAMWR boundary may leak into the next window.
for width in [1,3,16,31,32,33,81,96,97,128,149,160,216,239,240]:
    for height in [1,2,3,4,5,7,16,239,240]:
        srcbytes=bytes((i%251 for i in range(width*height*2)))
        for group in [1,4,16]:
            consumed=0
            sent=bytearray()
            for y in range(0,height,group):
                n=width*min(height-y,group)*2
                for pos in range(0,n,64):
                    block=srcbytes[consumed+pos:consumed+min(n,pos+64)]
                    assert len(block)%2==0 and 0<len(block)<=64
                    sent.extend(block)
                consumed+=n
            assert sent==srcbytes
print("Grouped GIF rows and native text/dial window boundaries OK")

# Compare the mixed short-path / stack decoder with a full-string oracle.
# Reuse dictionary memory across clears and force phrase splits at 32 pixels.
hits=set()
for bits in range(2,9):
    alpha=1<<bits
    endcode=alpha+1
    parents=[0]*4096
    tails=[0]*4096
    for run in range(3):
        table=[bytes([i]) for i in range(alpha)]+[None,None]
        previous=None
        actual=bytearray()
        expected=bytearray()
        for step in range(4700):
            k=len(table)
            raw=rng.randrange(alpha)
            if step and k<4096 and (step<45 or step%31==0):
                raw=k
            elif step>1 and step%4:
                raw=rng.randrange(endcode+1,k)
            expected_word=table[raw] if raw<k else table[previous]+table[previous][:1]
            room=32-len(actual)%32
            if endcode<raw<k and room>=3 and endcode<parents[raw]<raw and parents[parents[raw]]>=alpha:
                child=parents[raw]
                head=parents[child]
                carry=[tails[raw],tails[child]]
                while head>=alpha:
                    assert endcode<head<child and len(carry)<4095
                    carry.append(tails[head])
                    child=head
                    head=parents[child]
                decoded=bytearray([head])
                space=room-1
                while carry:
                    for _ in range(min(space,len(carry))):
                        decoded.append(carry.pop())
                    space=32
                assert decoded==expected_word
                hits.add(('single',len(decoded)>room))
            longword=None
            if endcode<raw<k and room>=4 and endcode<parents[raw]<raw:
                child=parents[raw]
                head=parents[child]
                extra=0
                for n in range(4,min(6,room)+1):
                    if not endcode<head<child:break
                    extra=(extra<<8)|tails[head]
                    child=head
                    head=parents[child]
                    if head<alpha:
                        longword=bytes([head])+extra.to_bytes(n-3,'little')+bytes([tails[parents[raw]],tails[raw]])
                        hits.add(('extended',n))
                        break
            if raw<alpha:
                word=bytes([raw])
            elif raw<k and room>=2 and parents[raw]<alpha:
                word=bytes([parents[raw],tails[raw]])
            elif raw<k and room>=3 and endcode<parents[raw]<raw and parents[parents[raw]]<alpha:
                mid=parents[raw]
                word=bytes([parents[mid],tails[mid],tails[raw]])
            elif longword is not None:
                word=longword
            else:
                hits.add("fallback")
                stack=[]
                c=raw
                if c==k:
                    c=previous
                    stack.append(first)
                while c>=alpha:
                    assert endcode<c<k
                    stack.append(tails[c])
                    c=parents[c]
                word=bytes([c]+stack[::-1])
            assert word==expected_word
            hits.add(len(word))
            first=word[0]
            if previous is not None and k<4096:
                parents[k]=previous
                tails[k]=first
                table.append(table[previous]+expected_word[:1])
            previous=raw
            actual.extend(word)
            expected.extend(expected_word)
        assert actual==expected
assert {1,2,3,32,"fallback"}<=hits
print("LZW model: 98,700 phrases including resets, special codes, 32-pixel splits and full dictionaries OK")

assert all(('extended',n) in hits for n in (4,5,6))
# Retain a body through partial writes. TCP copies each accepted byte.
for size in (1,535,536,537,2320,16384):
    expected=bytes(rng.randrange(256) for _ in range(size))
    body=expected
    queued=bytearray()
    for room in [0,1,7,0,535,536]*50:
        if len(queued)==size:
            assert body is None
            break
        assert body is not None
        chunk=body[len(queued):len(queued)+min(room,536)]
        queued.extend(chunk[:rng.randint(0,len(chunk))])
        if len(queued)==size:
            body=None
    assert queued==expected and body is None
print("Extended phrases and HTTP buffer lifetime model OK")

assert {("single",True),("single",False)}<=hits
