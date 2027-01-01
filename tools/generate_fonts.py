"""Regenerate the project's small grayscale glyph masks, not the OS font files.

Optional developer tool. Firmware builds use the checked-in headers directly.
Requires Pillow and the installed Windows Bahnschrift and Segoe UI Semibold fonts.
Run from the project directory: python tools/generate_fonts.py --verify
"""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
FONT_DIR = Path(r"C:\Windows\Fonts")
S = 4

def raster(text, size, face, axes=None, cell=False):
    f = ImageFont.truetype(str(FONT_DIR / face), size*S)
    if axes:
        f.set_variation_by_axes(axes)
    l,t,r,b = f.getbbox(text)
    if cell:
        l=min(l,0)
        r=max(r,int(round(f.getlength(text))))
        t=0
        b=(size+3)*S
    w=max(1,(r-l+3)//S)
    h=max(1,(b-t+3)//S)
    im=Image.new("L",(w*S,h*S))
    ImageDraw.Draw(im).text((-l,-t),text,font=f,fill=255)
    im=im.resize((w,h),Image.Resampling.LANCZOS)
    bits=[]
    for y in range(h):
        for x in range(0,w,2):
            a=round(im.getpixel((x,y))*15/255)
            b=round(im.getpixel((x+1,y))*15/255) if x+1<w else 0
            bits.append((a<<4)|b)
    return w,h,bits

def dial_header():
    out=["#pragma once","// Four-bit alpha masks, rendered from Bahnschrift. No font file is embedded.","struct SmoothGlyph { uint8_t width,height; const uint8_t* bits; };"]
    groups=[
        ("DIAL_HOUR",["I","II","III","IV","V","VI","VII","VIII","IX","X","XI","XII"],15,500,85),
        ("DIAL_DAY",["ПОНЕДЕЛЬНИК","ВТОРНИК","СРЕДА","ЧЕТВЕРГ","ПЯТНИЦА","СУББОТА","ВОСКРЕСЕНЬЕ"],15,500,83),
        ("DIAL_EN",["MONDAY","TUESDAY","WEDNESDAY","THURSDAY","FRIDAY","SATURDAY","SUNDAY"],15,500,83),
        ("DIAL_DIGIT",list("0123456789:"),28,420,90),
    ]
    for group,words,size,weight,width in groups:
        entries=[]
        for i,word in enumerate(words):
            w,h,bits=raster(word,size,"bahnschrift.ttf",[weight,width])
            name=group+"_"+str(i)
            out.append("static const uint8_t "+name+"[] PROGMEM={"+",".join(map(str,bits))+"};")
            entries.append("{"+str(w)+","+str(h)+","+name+"}")
        out.append("static const SmoothGlyph "+group+"[]={"+",".join(entries)+"};")
    return "\n".join(out)+"\n"

def weather_header():
    codes=list(range(32,127))+list(range(0x410,0x450))+[0x401,0x451,0xb0]+list(range(0xc0,0x100))
    out=["#pragma once","// Fixed raster glyphs from Segoe UI Semibold, four-bit grayscale coverage.","struct WeatherGlyph { uint16_t code; uint8_t width,height; const uint8_t* bits; };"]
    entries=[]
    for i,c in enumerate(sorted(set(codes))):
        w,h,bits=raster(chr(c),13,"seguisb.ttf",cell=True)
        name="WEATHER_G_"+str(i)
        out.append("static const uint8_t "+name+"[] PROGMEM={"+",".join(map(str,bits))+"};")
        entries.append("{"+str(c)+","+str(w)+","+str(h)+","+name+"}")
    out.append("static const WeatherGlyph WEATHER_GLYPHS[]={"+",".join(entries)+"};")
    return "\n".join(out)+"\n"

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify",action="store_true",help="compare only; do not overwrite")
    args=parser.parse_args()
    for name,value in [("smooth_dial.h",dial_header()),("weather_glyphs.h",weather_header())]:
        p=ROOT/"src"/name
        if args.verify:
            if p.read_text(encoding="ascii")!=value:
                raise SystemExit(f"Glyph header differs: {p}. Keep existing file until reviewed.")
            print(f"Verified {p.name}")
        else:
            p.write_text(value,encoding="ascii")
            print(f"Generated {p.name}")

if __name__=="__main__":
    main()
