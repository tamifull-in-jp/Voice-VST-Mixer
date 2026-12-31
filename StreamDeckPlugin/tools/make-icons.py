#!/usr/bin/env python3
"""Generate Stream Deck plugin icons from the TVVSM app icon.

Source: ../../Assets/icon.png (1024x1024). Output: the sdPlugin imgs/
folder. Sizes follow Elgato's manifest conventions (paths in
manifest.json omit the extension; "@2x" files are the retina variants):

  plugin-icon    256 / 512    category-icon  28 / 56
  action-icon     20 / 40     key-off|key-on 72 / 144

key-off is a darkened, desaturated variant and key-on adds a bright
border. At runtime the plugin overrides key images with dynamic SVGs
(button colour + state); these PNGs are the pre-connect fallback.
Requires Pillow (build-time only; the plugin itself has no deps).
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageEnhance

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT.parent / "Assets" / "icon.png"
OUT = ROOT / "jp.tamifull.tvvsm.sdPlugin" / "imgs"


def save(img: Image.Image, name: str, size: int) -> None:
    resized = img.resize((size, size), Image.LANCZOS)
    resized.save(OUT / f"{name}.png")
    print(f"  {name}.png {size}x{size}")


def save_pair(img: Image.Image, name: str, size: int) -> None:
    save(img, name, size)
    save(img, f"{name}@2x", size * 2)


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    icon = Image.open(SOURCE).convert("RGBA")
    print(f"source: {SOURCE} {icon.size}")

    save_pair(icon, "plugin-icon", 256)
    save_pair(icon, "category-icon", 28)
    save_pair(icon, "action-icon", 20)

    # OFF: darker + less saturated so ON clearly stands out.
    off = ImageEnhance.Color(icon).enhance(0.45)
    off = ImageEnhance.Brightness(off).enhance(0.5)
    save_pair(off, "key-off", 72)

    # ON: full brightness with a bright rounded border.
    on = icon.copy()
    draw = ImageDraw.Draw(on)
    w, h = on.size
    draw.rounded_rectangle(
        [w * 0.02, h * 0.02, w * 0.98, h * 0.98],
        radius=w * 0.16,
        outline=(120, 220, 255, 255),
        width=max(8, w // 40),
    )
    save_pair(on, "key-on", 72)


if __name__ == "__main__":
    main()
