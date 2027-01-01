#!/usr/bin/env python3
"""TVVSM 版別確認アイコン生成 (v0.64.18〜)

使い方: python3 make_verify_icon.py 1.0.0 [出力PNG]
- seed = FNV-1a 32bit("TVVSM-v<version>")
- palette = seed % 8 / shape = (seed>>3) % 4 (0円 1ひし形 2三角 3六角形)
- dots = 1 + (seed>>5) % 5 / stripe = (seed>>8) % 3 (0なし 1斜線 2下バー)
次版ではこのスクリプトでPNGを作り、出力されるC++定数を
Source/Main.cpp の kVerify* 定数へ差し替える。アプリ右上表示と
配布案内PNGが同じ見た目になる。
"""
import sys
from PIL import Image, ImageDraw

PALETTES = [  # (背景, 図形, ドット)
    ((14,23,40),(56,198,238),(255,255,255)),
    ((36,22,30),(255,158,199),(255,255,255)),
    ((20,35,26),(168,224,99),(255,255,255)),
    ((42,30,63),(255,167,38),(255,255,255)),
    ((15,43,43),(45,212,191),(255,255,255)),
    ((43,33,25),(255,159,67),(255,255,255)),
    ((30,42,30),(61,220,142),(255,255,255)),
    ((46,26,46),(160,125,255),(255,255,255)),
]

def params(version):
    h = 2166136261
    for b in f"TVVSM-v{version}".encode():
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h, h % 8, (h >> 3) % 4, 1 + (h >> 5) % 5, (h >> 8) % 3

def draw(version, size=512):
    seed, pal, shape, dots, stripe = params(version)
    bg, fg, dot = PALETTES[pal]
    img = Image.new("RGBA", (size, size), (0,0,0,0))
    d = ImageDraw.Draw(img)
    s = size
    d.rounded_rectangle([0,0,s-1,s-1], radius=s*0.18, fill=bg+(255,))
    cx = cy = s/2; r = s*0.30
    if shape == 0:
        d.ellipse([cx-r,cy-r,cx+r,cy+r], fill=fg+(255,))
    elif shape == 1:
        d.polygon([(cx,cy-r),(cx+r,cy),(cx,cy+r),(cx-r,cy)], fill=fg+(255,))
    elif shape == 2:
        d.polygon([(cx,cy-r),(cx+r,cy+r*0.8),(cx-r,cy+r*0.8)], fill=fg+(255,))
    else:
        import math
        pts=[(cx+r*math.cos(math.radians(60*i-90)), cy+r*math.sin(math.radians(60*i-90))) for i in range(6)]
        d.polygon(pts, fill=fg+(255,))
    # ドット: 中央に横並び
    dr = s*0.045; gap = s*0.13
    x0 = cx - gap*(dots-1)/2
    for i in range(dots):
        x = x0 + gap*i
        d.ellipse([x-dr,cy-dr,x+dr,cy+dr], fill=dot+(255,))
    if stripe == 1:
        d.line([s*0.12,s*0.88,s*0.88,s*0.12], fill=dot+(255,), width=int(s*0.05))
    elif stripe == 2:
        d.rectangle([s*0.18,s*0.82,s*0.82,s*0.88], fill=dot+(255,))
    return img, (seed,pal,shape,dots,stripe)

if __name__ == "__main__":
    version = sys.argv[1] if len(sys.argv)>1 else "1.0.0"
    out = sys.argv[2] if len(sys.argv)>2 else f"verify-v{version}.png"
    img,(seed,pal,shape,dots,stripe) = draw(version)
    img.save(out)
    bg,fg,dot = PALETTES[pal]
    def hx(c): return "0xff%02x%02x%02x" % c
    print(f"saved {out} seed=0x{seed:08x} palette={pal} shape={shape} dots={dots} stripe={stripe}")
    print(f"// C++: kVerifyBg={hx(bg)} kVerifyFg={hx(fg)} kVerifyDot={hx(dot)} "
          f"kVerifyShape={shape} kVerifyDots={dots} kVerifyStripe={stripe}")
