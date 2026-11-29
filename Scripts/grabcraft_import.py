"""
grabcraft_import.py
===================

Pretvori nacrt gradevine sa stranice grabcraft.com u nas nacrt
`Content/Data/Structures/<ime>.json` (Docs/PLAN_Structures.md), koji u igri
slaze komanda `voxel.build <ime>`.

Pokretanje (obicni Python, bez editora):

    python Scripts/grabcraft_import.py https://www.grabcraft.com/minecraft/green-atv

Stranica nacrt ne crta iz slika nego iz JSON-a koji sama dohvaca po broju
gradevine: `assets.grabcraft.com/files/products/3dmodel/<broj>.json`. U njemu je
svaki blok posebno: sloj (y), x, z i ime sa stanjem u slobodnom tekstu
("Stone Button (Facing East, Inactive)"). Osi su Minecraftove (x = istok,
y = gore, z = jug), pa je nas X = x, Y = z, Z = y.

Imena se prevode tablicom RULES. Ime koje tablica ne poznaje je greska: skripta
ispise sva nepoznata imena i ne zapise nista. Tada treba dodati blok u igru
(BlockType.h, Blocks.json, import_structure_blocks.py) i redak u RULES.
"""

import json
import os
import re
import sys
import urllib.request

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLOCKS_JSON = os.path.join(PROJECT_DIR, "Content", "Data", "Blocks.json")
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Content", "Data", "Structures")

MODEL_URL = "https://assets.grabcraft.com/files/products/3dmodel/{0}.json"
USER_AGENT = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 Chrome/130 Safari/537.36"

FACING = r"(North|South|East|West)"

# (uzorak imena na Grabcraftu, nas blok, stanje). \1 u stanju je prva grupa uzorka, malim slovima.
# Grabcraft koristi imena iz vremena prije Minecrafta 1.13: "Stone Slab" je danasnji
# smooth_stone_slab, a "Wall Sign" hrastov zidni znak. Smjer u imenu je smjer u
# koji blok gleda, dakle od bloka na kojem visi (provjereno na Green ATV-u: gumb
# "Facing East" stoji istocno od vune koja ga nosi).
RULES = [
    (r"Stone Slab", "SmoothStoneSlab", "type=bottom"),
    (r"Stone Slab \(Upper\)", "SmoothStoneSlab", "type=top"),
    (r"Stone Button \(Facing " + FACING + r", Inactive\)", "StoneButton", r"face=wall,facing=\1"),
    (r"Lever \(On Block Side Facing " + FACING + r", Not Active\)", "Lever", r"face=wall,facing=\1"),
    (r"Wall Sign, " + FACING, "OakWallSign", r"facing=\1"),
    (r"Redstone Torch \(on\) \(Facing " + FACING + r"\)", "RedstoneWallTorch", r"facing=\1"),
]


def fetch(url):
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(request, timeout=30) as response:
        return response.read().decode("utf-8")


def load_blocks():
    """Nas blok -> svojstva stanja ({ime: [vrijednosti]}) iz Blocks.json."""
    with open(BLOCKS_JSON, "r", encoding="utf-8") as handle:
        return {entry["blockType"]: entry.get("properties", {}) for entry in json.load(handle)}


def translate(name, blocks):
    """Ime s Grabcrafta -> (blok, stanje) ili None ako ga ne poznajemo."""
    for pattern, block, state in RULES:
        match = re.fullmatch(pattern, name, flags=re.IGNORECASE)
        if match:
            return block, match.expand(state).lower()

    # Ime bez stanja koje je, bez razmaka, upravo ime naseg bloka ("Green Wool" -> GreenWool)
    plain = name.replace(" ", "")
    if plain in blocks and not blocks[plain]:
        return plain, ""
    return None


def check_state(block, state, blocks):
    """Greska ako blok nema svojstvo ili vrijednost iz stanja; inace None."""
    if block not in blocks:
        return "blok {0} nije u Blocks.json".format(block)
    for part in filter(None, state.split(",")):
        key, _, value = part.partition("=")
        if value not in blocks[block].get(key, []):
            return "blok {0} nema stanje {1}".format(block, part)
    return None


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    page_url = sys.argv[1].split("#")[0].rstrip("/")
    slug = sys.argv[2] if len(sys.argv) > 2 else page_url.rsplit("/", 1)[-1]

    page = fetch(page_url)
    match = re.search(r"files/products/3dmodel/(\d+)\.json", page)
    if not match:
        print("GRESKA: na stranici nema poveznice na 3dmodel JSON - stranica nije gradevina ili se promijenila")
        return 1
    product = match.group(1)
    title = re.search(r"<title>\s*(.*?)\s*</title>", page, flags=re.DOTALL)
    display_name = re.split(r"\s+[-|]\s+", title.group(1))[0].strip() if title else slug

    model = json.loads(fetch(MODEL_URL.format(product)))
    # Drugi oblik koji stranica poznaje: blokovi su pod "render_object"
    if isinstance(model.get("render_object"), dict):
        model = model["render_object"]

    blocks = load_blocks()
    cells = []
    unknown = {}
    for layer in model.values():
        for column in layer.values():
            for cell in column.values():
                name = cell["name"].strip()
                translated = translate(name, blocks)
                error = check_state(*translated, blocks) if translated else "nema pravila u RULES"
                if error:
                    unknown.setdefault(name, [0, error])[0] += 1
                    continue
                cells.append((int(cell["x"]), int(cell["z"]), int(cell["y"]), translated))

    print("{0} (Grabcraft broj {1}): {2} blokova".format(display_name, product, len(cells) + sum(v[0] for v in unknown.values())))
    if unknown:
        print("GRESKA: nepoznati blokovi - nacrt nije zapisan:")
        for name, (count, error) in sorted(unknown.items()):
            print("  {0:4d} x {1}  ({2})".format(count, name, error))
        return 1
    if not cells:
        print("GRESKA: nacrt nema nijedan blok")
        return 1

    min_x = min(cell[0] for cell in cells)
    min_y = min(cell[1] for cell in cells)
    min_z = min(cell[2] for cell in cells)
    size = [max(cell[0] for cell in cells) - min_x + 1,
            max(cell[1] for cell in cells) - min_y + 1,
            max(cell[2] for cell in cells) - min_z + 1]

    palette = []
    layers = [[] for _ in range(size[2])]
    counts = {}
    for x, y, z, entry in sorted(cells, key=lambda cell: (cell[2], cell[1], cell[0])):
        if entry not in palette:
            palette.append(entry)
        layers[z - min_z].append([x - min_x, y - min_y, palette.index(entry)])
        counts[entry] = counts.get(entry, 0) + 1

    # Rucno slozen JSON: jedan redak po unosu palete i najvise osam blokova po retku sloja
    lines = ["{",
             '  "name": {0},'.format(json.dumps(display_name)),
             '  "source": {0},'.format(json.dumps(page_url)),
             '  "size": {0},'.format(json.dumps(size)),
             '  "palette": [']
    palette_lines = []
    for block, state in palette:
        entry = {"block": block}
        if state:
            entry["state"] = state
        palette_lines.append("    " + json.dumps(entry))
    lines.append(",\n".join(palette_lines))
    lines.append("  ],")
    lines.append('  "layers": [')
    layer_lines = []
    for layer in layers:
        rows = [", ".join(json.dumps(cell) for cell in layer[start:start + 8]) for start in range(0, len(layer), 8)]
        layer_lines.append("    [\n      " + ",\n      ".join(rows) + "\n    ]" if rows else "    []")
    lines.append(",\n".join(layer_lines))
    lines.append("  ]")
    lines.append("}")

    os.makedirs(OUTPUT_DIR, exist_ok=True)
    path = os.path.join(OUTPUT_DIR, slug + ".json")
    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        handle.write("\n".join(lines) + "\n")

    print("velicina {0} x {1} x {2} (X x Y x visina), slojeva {3}".format(size[0], size[1], size[2], len(layers)))
    for index, layer in enumerate(layers, start=1):
        print("  sloj {0}: {1} blokova".format(index, len(layer)))
    for (block, state), count in sorted(counts.items(), key=lambda item: -item[1]):
        print("  {0:4d} x {1}{2}".format(count, block, " [" + state + "]" if state else ""))
    print("zapisano: {0}".format(path))
    print("u igri: voxel.build {0}".format(slug))
    return 0


if __name__ == "__main__":
    sys.exit(main())
