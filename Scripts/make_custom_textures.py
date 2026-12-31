"""
make_custom_textures.py
=======================

Privremene slike za lukove, strijele, kositar i broncu (Docs/PLAN_Bow.md) u
`Resources/Textures/Custom/`. To su obicni PNG-ovi koje korisnik kasnije zamijeni
svojima; skripta NIKAD ne pregazi PNG koji vec postoji, pa se zamijenjene slike ne gube.

Izvor je klijentski jar lokalne Minecraft instalacije:
  - strijela (ikona i tekstura strijele u letu, 32x32) i pero su Minecraftove slike
  - lukovi su Minecraftov luk (mirovanje i tri stanja napinjanja) kojem su pikseli drva
    prebojani u boju materijala; konac i ostali sivi pikseli ostaju
  - kositar i bronca su Minecraftove slike bakra (ruda, deepslate ruda, sirovi bakar,
    poluga) kojima su obojeni pikseli prebojani u boju kositra ili bronce
  - Stargateum (Docs/PLAN_Stargate.md) je Minecraftov isklesani crni kamen kojem je
    svaki piksel prebojan u tamni plavosivi metal

Prebojavanje cuva svjetlinu: najtamniji obojeni piksel slike dobije prvu boju palete,
najsvjetliji zadnju, a ostali boju izmedu njih po svjetlini.

Pokretanje:  python Scripts/make_custom_textures.py
(pokrece ga i Tools > MinecraftClone > Import Custom Textures prije uvoza)
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import minecraft_data  # noqa: E402
import png_util  # noqa: E402

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Resources", "Textures", "Custom")

# Palete od tamnog prema svijetlom
TIN = [(62, 66, 74), (118, 124, 134), (176, 182, 190), (222, 226, 232)]
# Kositar na kamenu: svjetliji od kamena, inace se ruda ne bi vidjela
TIN_ORE = [(96, 102, 114), (186, 194, 204), (236, 240, 246)]
# Stargateum (Docs/PLAN_Stargate.md): tamni plavosivi metal
NAQUADAH = [(24, 28, 38), (52, 60, 76), (92, 104, 124), (150, 164, 186)]
BRONZE = [(70, 42, 16), (128, 80, 32), (182, 124, 54), (222, 170, 92)]
GOLD = [(122, 78, 8), (190, 136, 18), (236, 194, 44), (252, 238, 130)]

# Ime PNG-a -> (slika u jaru, paleta ili None = slika ostaje kakva jest)
SOURCES = {
    "arrow.png": ("item/arrow.png", None),
    "arrow_projectile.png": ("entity/projectiles/arrow.png", None),
    "feather.png": ("item/feather.png", None),
    "tin_ore.png": ("block/copper_ore.png", TIN_ORE),
    "deepslate_tin_ore.png": ("block/deepslate_copper_ore.png", TIN_ORE),
    "raw_tin.png": ("item/raw_copper.png", TIN),
    "tin_ingot.png": ("item/copper_ingot.png", TIN),
    "bronze_ingot.png": ("item/copper_ingot.png", BRONZE),
    "stargateum.png": ("block/chiseled_polished_blackstone.png", NAQUADAH),
}
# Slike kojima se prebojava svaki piksel, i sivi (crni kamen nema obojenih piksela)
RECOLOR_ALL = {"stargateum.png"}
for _material, _palette in (("tin", TIN), ("bronze", BRONZE), ("golden", GOLD)):
    SOURCES["%s_bow.png" % _material] = ("item/bow.png", _palette)
    for _stage in range(3):
        SOURCES["%s_bow_pulling_%d.png" % (_material, _stage)] = ("item/bow_pulling_%d.png" % _stage, _palette)


def is_colored(r, g, b):
    """Obojen piksel (drvo, bakar); sivi pikseli (konac, kamen) imaju gotovo jednake kanale."""
    return max(r, g, b) - min(r, g, b) > 20


def luminance(r, g, b):
    return 0.299 * r + 0.587 * g + 0.114 * b


def palette_color(palette, t):
    position = t * (len(palette) - 1)
    index = min(int(position), len(palette) - 2)
    frac = position - index
    a, b = palette[index], palette[index + 1]
    return tuple(int(round(a[c] + (b[c] - a[c]) * frac)) for c in range(3))


def recolor(rgba, palette, every_pixel=False):
    pixels = [tuple(rgba[i:i + 4]) for i in range(0, len(rgba), 4)]
    is_target = (lambda r, g, b: True) if every_pixel else is_colored
    levels = [luminance(*p[:3]) for p in pixels if p[3] > 0 and is_target(*p[:3])]
    if not levels:
        return rgba
    low, high = min(levels), max(levels)
    out = bytearray()
    for r, g, b, a in pixels:
        if a > 0 and is_target(r, g, b):
            t = (luminance(r, g, b) - low) / (high - low) if high > low else 1.0
            out += bytes(palette_color(palette, t)) + bytes([a])
        else:
            out += bytes([r, g, b, a])
    return bytes(out)


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    jar = minecraft_data.open_jar()
    written = kept = 0
    for name, (source, palette) in sorted(SOURCES.items()):
        target = os.path.join(OUTPUT_DIR, name)
        if os.path.isfile(target):
            kept += 1
            continue
        width, height, rgba = png_util.decode_png(jar.read("assets/minecraft/textures/" + source))
        if palette:
            rgba = recolor(rgba, palette, name in RECOLOR_ALL)
        with open(target, "wb") as handle:
            handle.write(png_util.encode_png(width, height, rgba))
        written += 1
    print("%s: napisano %d slika, postojecih (nisu dirane) %d" % (OUTPUT_DIR, written, kept))


if __name__ == "__main__":
    main()
