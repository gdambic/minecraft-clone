"""
import_structure_blocks.py
==========================

Uveze teksture blokova koje trebaju gradevine po nacrtu (Docs/PLAN_Structures.md)
iz klijentskog jara lokalne Minecraft Java instalacije
(`%APPDATA%/.minecraft/versions/<verzija>/<verzija>.jar`, najnovija verzija
koja ima jar):

  1. kocke (vuna): T_<Blok>_Top/_Side/_Bottom u /Game/Blocks/Textures
  2. blokovi s modelom (ploca, gumb, poluga, znak, redstone baklja): jedna
     tekstura T_<Blok> po bloku. Model koji u Minecraftu koristi vise tekstura
     dobiva ih slozene slijeva nadesno u jednu sliku (poluga: cobblestone pa
     lever, 32 x 16); UV u polju "model" u Blocks.json vec racuna s tim pomakom
  3. ikone predmeta T_Item_<Predmet> u /Game/Items/Textures: Minecraftova slika
     predmeta, a za gumb i plocu (koje Minecraft crta kao 3D model) slicica
     izrezana iz teksture bloka
  4. pokrene build_block_materials.py (MI_* po bloku iz Blocks.json) i
     generate_item_sprites.py (ikone kocki)

Zvukove vune (grupa Wool) uvozi Tools > MinecraftClone > Import Block Sounds.

Novi blok za neku gradevinu: enum u BlockType.h, unos u Blocks.json i redak u
jednoj od tablica ispod.

Pokretanje iz editora:   Tools > MinecraftClone > Import Structure Blocks

Pokretanje headless:     UnrealEditor-Cmd.exe MinecraftClone.uproject
                         -run=pythonscript -script="Scripts/import_structure_blocks.py"

Projekt se ne distribuira (ucenje), pa se originalne teksture koriste
direktno; `Saved/` je u .gitignore. Skripta je idempotentna.
"""

import os
import re
import struct
import zipfile
import zlib

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
MINECRAFT_VERSIONS_DIR = os.path.join(os.environ.get("APPDATA", ""), ".minecraft", "versions")
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "MinecraftTextures", "Structures")

BLOCK_TEXTURE_DIR = "/Game/Blocks/Textures"
ITEM_TEXTURE_DIR = "/Game/Items/Textures"

# Kocka -> (bocna tekstura, gornja/donja tekstura) u assets/minecraft/textures/block
CUBES = {
    "GreenWool": ("green_wool", "green_wool"),
    "BlackWool": ("black_wool", "black_wool"),
    "GrayWool": ("gray_wool", "gray_wool"),
}

# Blok s modelom -> teksture u assets/minecraft/textures, slijeva nadesno u T_<Blok>.
# Redoslijed mora odgovarati pomaku UV-a u polju "model" u Blocks.json.
MODEL_TEXTURES = {
    "SmoothStoneSlab": ["block/smooth_stone", "block/smooth_stone_slab_side"],
    "StoneButton": ["block/stone"],
    "Lever": ["block/cobblestone", "block/lever"],
    "OakWallSign": ["entity/signs/oak"],
    "RedstoneTorch": ["block/redstone_torch"],
}

# Predmet -> slika predmeta u assets/minecraft/textures (Minecraftov models/item/*.json "layer0")
ITEM_SPRITES = {
    "Lever": "block/lever",
    "OakSign": "item/oak_sign",
    "RedstoneTorch": "block/redstone_torch",
}

# Predmet -> (tekstura bloka, izrez u1 v1 u2 v2, gornji lijevi kut na ikoni 16 x 16).
# Minecraft ove predmete crta kao 3D model bloka; ovdje je ikona pogled na blok sprijeda.
ITEM_CUTOUTS = {
    "StoneButton": ("block/stone", (5, 6, 11, 10), (5, 6)),
    "SmoothStoneSlab": ("block/smooth_stone_slab_side", (0, 8, 16, 16), (0, 4)),
}

EAL = unreal.EditorAssetLibrary

_failures = []


def _fail(message):
    _failures.append(message)
    unreal.log_error("[Structures] " + message)


def _info(message):
    unreal.log("[Structures] " + message)


def _version_key(name):
    return [int(part) if part.isdigit() else part for part in re.split(r"(\d+)", name)]


def find_client_jar():
    if not os.path.isdir(MINECRAFT_VERSIONS_DIR):
        return None
    for version in sorted(os.listdir(MINECRAFT_VERSIONS_DIR), key=_version_key, reverse=True):
        jar = os.path.join(MINECRAFT_VERSIONS_DIR, version, version + ".jar")
        if os.path.isfile(jar):
            return jar
    return None


def decode_png(data):
    """Vrati (sirina, visina, RGBA bajtovi) za PNG bez preplitanja: siva, RGB, paleta, s alfom ili bez."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("nije PNG")
    position = 8
    width = height = depth = color_type = 0
    compressed = b""
    palette = b""
    transparency = b""
    while position < len(data):
        length, kind = struct.unpack(">I4s", data[position:position + 8])
        body = data[position + 8:position + 8 + length]
        position += 12 + length
        if kind == b"IHDR":
            width, height, depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if interlace != 0 or depth not in (1, 2, 4, 8) or color_type not in (0, 2, 3, 4, 6):
                raise ValueError("nepodrzan PNG (dubina {0}, tip {1})".format(depth, color_type))
        elif kind == b"PLTE":
            palette = body
        elif kind == b"tRNS":
            transparency = body
        elif kind == b"IDAT":
            compressed += body

    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color_type]
    bits_per_pixel = channels * depth
    stride = (width * bits_per_pixel + 7) // 8
    step = max(1, bits_per_pixel // 8)

    raw = zlib.decompress(compressed)
    rows = []
    previous = bytearray(stride)
    offset = 0
    for _ in range(height):
        filter_type = raw[offset]
        line = bytearray(raw[offset + 1:offset + 1 + stride])
        offset += 1 + stride
        for index in range(stride):
            left = line[index - step] if index >= step else 0
            up = previous[index]
            up_left = previous[index - step] if index >= step else 0
            if filter_type == 1:
                line[index] = (line[index] + left) & 255
            elif filter_type == 2:
                line[index] = (line[index] + up) & 255
            elif filter_type == 3:
                line[index] = (line[index] + ((left + up) >> 1)) & 255
            elif filter_type == 4:
                estimate = left + up - up_left
                distances = (abs(estimate - left), abs(estimate - up), abs(estimate - up_left))
                nearest = (left, up, up_left)[distances.index(min(distances))]
                line[index] = (line[index] + nearest) & 255
        rows.append(line)
        previous = line

    def sample(line, x):
        """Uzorak x u retku za dubine manje od 8 bitova (siva ili paleta)."""
        shift = 8 - depth - (x * depth) % 8
        return (line[(x * depth) // 8] >> shift) & ((1 << depth) - 1)

    rgba = bytearray()
    for line in rows:
        for x in range(width):
            if color_type == 3:
                index = sample(line, x) if depth < 8 else line[x]
                alpha = transparency[index] if index < len(transparency) else 255
                rgba += palette[index * 3:index * 3 + 3] + bytes((alpha,))
            elif color_type == 0:
                value = sample(line, x) if depth < 8 else line[x]
                gray = value * 255 // ((1 << depth) - 1)
                alpha = 0 if len(transparency) >= 2 and value == struct.unpack(">H", transparency[:2])[0] else 255
                rgba += bytes((gray, gray, gray, alpha))
            elif color_type == 2:
                pixel = bytes(line[x * 3:x * 3 + 3])
                alpha = 0 if len(transparency) >= 6 and pixel == bytes(transparency[1:6:2]) else 255
                rgba += pixel + bytes((alpha,))
            elif color_type == 4:
                rgba += bytes((line[x * 2], line[x * 2], line[x * 2], line[x * 2 + 1]))
            else:
                rgba += bytes(line[x * 4:x * 4 + 4])
    return width, height, bytes(rgba)


def encode_png(width, height, rgba):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    raw = b"".join(b"\x00" + rgba[y * width * 4:(y + 1) * width * 4] for y in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def read_texture(jar, entry):
    """Dekodiraj assets/minecraft/textures/<entry>.png; vrati (sirina, visina, RGBA) ili None."""
    try:
        data = jar.read("assets/minecraft/textures/{0}.png".format(entry))
    except KeyError:
        _fail("u jaru nema assets/minecraft/textures/{0}.png".format(entry))
        return None
    try:
        return decode_png(data)
    except ValueError as error:
        _fail("{0}.png: {1}".format(entry, error))
        return None


def write_png(name, width, height, rgba):
    path = os.path.join(OUTPUT_DIR, name + ".png")
    with open(path, "wb") as handle:
        handle.write(encode_png(width, height, rgba))
    return path


def join_horizontally(images):
    """Slozi slike iste visine slijeva nadesno u jednu."""
    height = images[0][1]
    width = sum(image[0] for image in images)
    rgba = bytearray()
    for y in range(height):
        for image_width, _, pixels in images:
            rgba += pixels[y * image_width * 4:(y + 1) * image_width * 4]
    return width, height, bytes(rgba)


def cut_out(image, box, target):
    """Ikona 16 x 16: izrez box iz slike na mjestu target, ostalo prozirno."""
    width, _, pixels = image
    u1, v1, u2, v2 = box
    icon = bytearray(16 * 16 * 4)
    for y in range(v1, v2):
        for x in range(u1, u2):
            destination = ((target[1] + y - v1) * 16 + target[0] + x - u1) * 4
            icon[destination:destination + 4] = pixels[(y * width + x) * 4:(y * width + x) * 4 + 4]
    return 16, 16, bytes(icon)


def import_task(source, destination_path, destination_name):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", destination_path)
    task.set_editor_property("destination_name", destination_name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    return task


def main():
    jar_path = find_client_jar()
    if jar_path is None:
        _fail("nema Minecraft jara u {0}".format(MINECRAFT_VERSIONS_DIR))
        return
    _info("jar: {0}".format(jar_path))
    os.makedirs(OUTPUT_DIR, exist_ok=True)

    tasks = []
    expected = []

    def add(image, directory, name):
        if image is None:
            return
        tasks.append(import_task(write_png(name, *image), directory, name))
        expected.append("{0}/{1}".format(directory, name))

    with zipfile.ZipFile(jar_path) as jar:
        for block, (side, top) in sorted(CUBES.items()):
            side_image = read_texture(jar, "block/" + side)
            top_image = read_texture(jar, "block/" + top)
            for face, image in (("Top", top_image), ("Side", side_image), ("Bottom", top_image)):
                add(image, BLOCK_TEXTURE_DIR, "T_{0}_{1}".format(block, face))

        for block, entries in sorted(MODEL_TEXTURES.items()):
            images = [read_texture(jar, entry) for entry in entries]
            if any(image is None for image in images):
                continue
            if len(set(image[1] for image in images)) != 1:
                _fail("{0}: teksture nisu iste visine".format(block))
                continue
            add(join_horizontally(images), BLOCK_TEXTURE_DIR, "T_" + block)

        for item, entry in sorted(ITEM_SPRITES.items()):
            add(read_texture(jar, entry), ITEM_TEXTURE_DIR, "T_Item_" + item)

        for item, (entry, box, target) in sorted(ITEM_CUTOUTS.items()):
            image = read_texture(jar, entry)
            if image is not None:
                add(cut_out(image, box, target), ITEM_TEXTURE_DIR, "T_Item_" + item)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    imported = [path for path in expected if EAL.does_asset_exist(path)]
    for path in expected:
        if path not in imported:
            _fail("uvoz nije uspio: {0}".format(path))
    _info("uvezeno {0} od {1} tekstura".format(len(imported), len(expected)))

    # Pixel-art postavke tekstura i MI_* po bloku, pa ikone kocki
    scripts_dir = os.path.join(PROJECT_DIR, "Scripts")
    for script in ("build_block_materials.py", "generate_item_sprites.py"):
        with open(os.path.join(scripts_dir, script), "r", encoding="utf-8") as handle:
            exec(compile(handle.read(), script, "exec"), {"__name__": "__main__"})

    if _failures:
        for message in _failures:
            unreal.log_error("[Structures] NEUSPJEH: " + message)
    else:
        _info("=== gotovo bez gresaka ===")


main()
