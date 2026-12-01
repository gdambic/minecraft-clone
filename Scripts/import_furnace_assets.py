"""
import_furnace_assets.py
========================

Uveze sve sto peci treba (Docs/PLAN_Furnace.md) iz lokalne Minecraft Java
instalacije:

  1. teksture bloka iz klijentskog jara u /Game/Blocks/Textures:
     T_Furnace_Top i _Bottom (furnace_top), _Side (furnace_side),
     _Front (furnace_front) i _FrontLit (furnace_front_on)
  2. slicicu drvenog ugljena u /Game/Items/Textures kao T_Item_Charcoal
  3. slicice prozora peci u /Game/UI/Furnace: plamicak (lit_progress) i strelicu
     (burn_progress) te njihove prazne obrise izrezane iz gui/container/furnace.png.
     Minecraftove slicice imaju sivu pozadinu prozora (198,198,198); ona se
     pretvara u prozirno jer nas prozor nije siv.
     Uz njih slicice prozora rezaca kamena u /Game/UI/Stonecutter (dio 7c plana svih
     blokova): gumb recepta (obican, odabran, pod misem) i klizac (aktivan, ugasen),
     cijele i bez izmjene boje jer su same gumbi
  4. pet zvukova pucketanja vatre (block.furnace.fire_crackle) iz Minecraftovog
     spremista asseta (`.minecraft/assets`) u /Game/Audio/Blocks/Furnace
  5. pokrene build_block_materials.py (M_VoxelBlock_Front i MI_Furnace) i
     generate_item_sprites.py (ikona peci)

Pokretanje iz editora:   Tools > MinecraftClone > Import Furnace

Pokretanje headless:     UnrealEditor-Cmd.exe MinecraftClone.uproject
                         -run=pythonscript -script="Scripts/import_furnace_assets.py"
                         -AllowCommandletRendering

Projekt se ne distribuira (ucenje), pa se originalni asseti koriste direktno;
`Saved/` je u .gitignore. Skripta je idempotentna.
"""

import json
import os
import re
import shutil
import struct
import zipfile
import zlib

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
MINECRAFT_DIR = os.path.join(os.environ.get("APPDATA", ""), ".minecraft")
MINECRAFT_VERSIONS_DIR = os.path.join(MINECRAFT_DIR, "versions")
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "MinecraftTextures", "Furnace")
SOUND_OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "MinecraftSounds", "block", "furnace")

TEXTURES = "assets/minecraft/textures/"

# (unos u jaru, mapa, ime asseta)
PLAIN_TEXTURES = (
    ("block/furnace_top.png", "/Game/Blocks/Textures", "T_Furnace_Top"),
    ("block/furnace_top.png", "/Game/Blocks/Textures", "T_Furnace_Bottom"),
    ("block/furnace_side.png", "/Game/Blocks/Textures", "T_Furnace_Side"),
    ("block/furnace_front.png", "/Game/Blocks/Textures", "T_Furnace_Front"),
    ("block/furnace_front_on.png", "/Game/Blocks/Textures", "T_Furnace_FrontLit"),
    ("item/charcoal.png", "/Game/Items/Textures", "T_Item_Charcoal"),
)

# Slicice prozora: (ime asseta, unos u jaru, izrez x, y, sirina, visina ili None za cijelu sliku).
# Polozaji izreza su oni na kojima AbstractFurnaceScreen crta plamicak (56,36) i strelicu (79,34).
UI_DIR = "/Game/UI/Furnace"
UI_TEXTURES = (
    ("T_FurnaceFlame", "gui/sprites/container/furnace/lit_progress.png", None),
    ("T_FurnaceArrow", "gui/sprites/container/furnace/burn_progress.png", None),
    ("T_FurnaceFlameEmpty", "gui/container/furnace.png", (56, 36, 14, 14)),
    ("T_FurnaceArrowEmpty", "gui/container/furnace.png", (79, 34, 24, 16)),
)
GUI_BACKGROUND = (198, 198, 198)

# Slicice prozora rezaca kamena (StonecutterScreen): (ime asseta, unos u jaru)
STONECUTTER_UI_DIR = "/Game/UI/Stonecutter"
STONECUTTER_UI_TEXTURES = (
    ("T_StonecutterRecipe", "gui/sprites/container/stonecutter/recipe.png"),
    ("T_StonecutterRecipeSelected", "gui/sprites/container/stonecutter/recipe_selected.png"),
    ("T_StonecutterRecipeHighlighted", "gui/sprites/container/stonecutter/recipe_highlighted.png"),
    ("T_StonecutterScroller", "gui/sprites/container/stonecutter/scroller.png"),
    ("T_StonecutterScrollerDisabled", "gui/sprites/container/stonecutter/scroller_disabled.png"),
)

SOUND_DIR = "/Game/Audio/Blocks/Furnace"
SOUND_COUNT = 5

EAL = unreal.EditorAssetLibrary

_failures = []


def _fail(message):
    _failures.append(message)
    unreal.log_error("[Furnace] " + message)


def _info(message):
    unreal.log("[Furnace] " + message)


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
    """Vrati (sirina, visina, RGBA bajtovi) za PNG bez preplitanja: siva, RGB, paleta (1-8 bita), siva+alfa, RGBA."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("nije PNG")
    position = 8
    width = height = depth = color_type = 0
    palette = b""
    transparency = b""
    compressed = b""
    while position < len(data):
        length, kind = struct.unpack(">I4s", data[position:position + 8])
        body = data[position + 8:position + 8 + length]
        position += 12 + length
        if kind == b"IHDR":
            width, height, depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if interlace != 0 or (depth != 8 and color_type not in (0, 3)) or depth > 8:
                raise ValueError("nepodrzan PNG (dubina {0}, tip {1})".format(depth, color_type))
        elif kind == b"PLTE":
            palette = body
        elif kind == b"tRNS":
            transparency = body
        elif kind == b"IDAT":
            compressed += body

    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color_type]
    stride = (width * channels * depth + 7) // 8
    step = max(1, channels * depth // 8)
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

    rgba = bytearray()
    for line in rows:
        for x in range(width):
            if color_type in (0, 3):
                bit = x * depth
                value = (line[bit >> 3] >> (8 - depth - (bit & 7))) & ((1 << depth) - 1)
                if color_type == 3:
                    alpha = transparency[value] if value < len(transparency) else 255
                    rgba += palette[value * 3:value * 3 + 3] + bytes((alpha,))
                else:
                    grey = value * 255 // ((1 << depth) - 1)
                    rgba += bytes((grey, grey, grey, 255))
            elif color_type == 2:
                rgba += bytes(line[x * 3:x * 3 + 3]) + b"\xff"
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


def crop_and_key(image, region):
    """Izrezi region (ili cijelu sliku) i sivu pozadinu prozora pretvori u prozirno."""
    width, height, rgba = image
    x0, y0, w, h = region if region is not None else (0, 0, width, height)
    out = bytearray()
    for y in range(y0, y0 + h):
        for x in range(x0, x0 + w):
            pixel = rgba[(y * width + x) * 4:(y * width + x) * 4 + 4]
            out += b"\x00\x00\x00\x00" if tuple(pixel[:3]) == GUI_BACKGROUND else pixel
    return w, h, bytes(out)


def import_task(source, destination_path, destination_name):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", destination_path)
    task.set_editor_property("destination_name", destination_name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    return task


def import_textures(jar):
    tasks = []
    expected = []
    for entry, directory, name in PLAIN_TEXTURES:
        try:
            data = jar.read(TEXTURES + entry)
        except KeyError:
            _fail("u jaru nema " + TEXTURES + entry)
            continue
        target = os.path.join(OUTPUT_DIR, name + ".png")
        with open(target, "wb") as handle:
            handle.write(data)
        tasks.append(import_task(target, directory, name))
        expected.append("{0}/{1}".format(directory, name))

    ui_paths = []
    for name, entry, region in UI_TEXTURES:
        try:
            image = decode_png(jar.read(TEXTURES + entry))
        except (KeyError, ValueError) as error:
            _fail("{0}: {1}".format(entry, error))
            continue
        target = os.path.join(OUTPUT_DIR, name + ".png")
        with open(target, "wb") as handle:
            handle.write(encode_png(*crop_and_key(image, region)))
        tasks.append(import_task(target, UI_DIR, name))
        expected.append("{0}/{1}".format(UI_DIR, name))
        ui_paths.append("{0}/{1}".format(UI_DIR, name))

    for name, entry in STONECUTTER_UI_TEXTURES:
        try:
            data = jar.read(TEXTURES + entry)
        except KeyError:
            _fail("u jaru nema " + TEXTURES + entry)
            continue
        target = os.path.join(OUTPUT_DIR, name + ".png")
        with open(target, "wb") as handle:
            handle.write(data)
        tasks.append(import_task(target, STONECUTTER_UI_DIR, name))
        expected.append("{0}/{1}".format(STONECUTTER_UI_DIR, name))
        ui_paths.append("{0}/{1}".format(STONECUTTER_UI_DIR, name))

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for path in expected:
        if not EAL.does_asset_exist(path):
            _fail("uvoz nije uspio: {0}".format(path))

    # Slicice prozora i predmeta: ostri pikseli, bez mipova. Teksture bloka sredjuje build_block_materials.py.
    for path in ui_paths + ["/Game/Items/Textures/T_Item_Charcoal"]:
        texture = EAL.load_asset(path) if EAL.does_asset_exist(path) else None
        if texture is None:
            continue
        texture.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        texture.set_editor_property("srgb", True)
        texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        EAL.save_loaded_asset(texture, only_if_is_dirty=False)
    _info("teksture: uvezeno {0} od {1}".format(
        len([path for path in expected if EAL.does_asset_exist(path)]), len(expected)))


def import_sounds():
    """Zvukovi nisu u jaru nego u spremistu pod hashom; ime -> hash je u assets/indexes/<najnoviji>.json."""
    index_dir = os.path.join(MINECRAFT_DIR, "assets", "indexes")
    if not os.path.isdir(index_dir):
        _fail("nema {0}".format(index_dir))
        return
    indexes = sorted((name for name in os.listdir(index_dir) if name.endswith(".json")), key=_version_key)
    if not indexes:
        _fail("nema asset indexa u {0}".format(index_dir))
        return
    with open(os.path.join(index_dir, indexes[-1]), "r", encoding="utf-8") as handle:
        objects = json.load(handle)["objects"]

    os.makedirs(SOUND_OUTPUT_DIR, exist_ok=True)
    tasks = []
    expected = []
    for number in range(1, SOUND_COUNT + 1):
        key = "minecraft/sounds/block/furnace/fire_crackle{0}.ogg".format(number)
        if key not in objects:
            _fail("u asset indexu nema " + key)
            continue
        digest = objects[key]["hash"]
        source = os.path.join(MINECRAFT_DIR, "assets", "objects", digest[:2], digest)
        if not os.path.isfile(source):
            _fail("nema datoteke {0}".format(source))
            continue
        target = os.path.join(SOUND_OUTPUT_DIR, "fire_crackle{0}.ogg".format(number))
        shutil.copyfile(source, target)
        name = "Fire_Crackle{0}".format(number)
        tasks.append(import_task(target, SOUND_DIR, name))
        expected.append("{0}/{1}".format(SOUND_DIR, name))

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for path in expected:
        if not EAL.does_asset_exist(path):
            _fail("uvoz zvuka nije uspio: {0}".format(path))
    _info("zvukovi: uvezeno {0} od {1}".format(
        len([path for path in expected if EAL.does_asset_exist(path)]), SOUND_COUNT))


def main():
    jar_path = find_client_jar()
    if jar_path is None:
        _fail("nema Minecraft jara u {0}".format(MINECRAFT_VERSIONS_DIR))
        return
    _info("jar: {0}".format(jar_path))
    os.makedirs(OUTPUT_DIR, exist_ok=True)

    with zipfile.ZipFile(jar_path) as jar:
        import_textures(jar)
    import_sounds()

    # M_VoxelBlock_Front i MI_Furnace, pa ikona peci
    scripts_dir = os.path.join(PROJECT_DIR, "Scripts")
    for script in ("build_block_materials.py", "generate_item_sprites.py"):
        with open(os.path.join(scripts_dir, script), "r", encoding="utf-8") as handle:
            exec(compile(handle.read(), script, "exec"), {"__name__": "__main__"})

    if _failures:
        for message in _failures:
            unreal.log_error("[Furnace] NEUSPJEH: " + message)
    else:
        _info("=== gotovo bez gresaka ===")


main()
