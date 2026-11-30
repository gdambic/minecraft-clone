"""
import_block_textures.py
========================

Uveze teksture svih blokova i predmeta koje pise Scripts/build_block_data.py
(Docs/PLAN_AllBlocks.md, odjeljak 5a) iz klijentskog jara lokalne Minecraft
Java instalacije:

  1. kocke: T_<Blok>_Top/_Side/_Bottom u /Game/Blocks/Textures, po popisu u
     Intermediate/MinecraftData/block_textures.json (gornja, bocna i donja
     tekstura iz Minecraftovog modela bloka); blok s modelom ("atlas"): jedna
     tekstura T_<Blok>, Minecraftove teksture slozene slijeva nadesno istim
     redom kojim je build_block_data.py pomaknuo UV
  2. predmeti koji nisu blokovi (boje): T_Item_<Predmet> u /Game/Items/Textures
     iz assets/minecraft/textures/item/<id>.png, po Content/Data/Generated/Items.json;
     predmet bloka s modelom (ploca, gumb, tepih) dobiva izometrijsku ikonu slozenu iz
     elemenata Minecraftovog modela predmeta, istom projekcijom i sjencanjem kao
     ikona kocke u generate_item_sprites.py
  3. pokrene build_block_materials.py (MI_* po bloku, prozirni master za staklo)
     i generate_item_sprites.py (ikone kocki)

Pokretanje iz editora:   Tools > MinecraftClone > Import Block Textures

Pokretanje headless:     UnrealEditor-Cmd.exe MinecraftClone.uproject
                         -run=pythonscript -script="Scripts/import_block_textures.py"

Projekt se ne distribuira (ucenje), pa se originalne teksture koriste
direktno; `Saved/` je u .gitignore. Skripta je idempotentna.
"""

import json
import os
import re
import zipfile

import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
import png_util  # noqa: E402

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
MINECRAFT_VERSIONS_DIR = os.path.join(os.environ.get("APPDATA", ""), ".minecraft", "versions")
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "MinecraftTextures", "Blocks")
TEXTURES_JSON = os.path.join(PROJECT_DIR, "Intermediate", "MinecraftData", "block_textures.json")
ITEMS_JSON = os.path.join(PROJECT_DIR, "Content", "Data", "Generated", "Items.json")
ITEM_TEXTURES_JSON = os.path.join(PROJECT_DIR, "Intermediate", "MinecraftData", "item_textures.json")
UI_TEXTURES_JSON = os.path.join(PROJECT_DIR, "Intermediate", "MinecraftData", "ui_textures.json")
UI_TEXTURE_DIR = "/Game/UI/Signs"

BLOCK_TEXTURE_DIR = "/Game/Blocks/Textures"
ITEM_TEXTURE_DIR = "/Game/Items/Textures"

EAL = unreal.EditorAssetLibrary

# Kao generate_item_sprites.py: platno, brid kocke i Minecraftovo sjencanje ploha
ICON_CANVAS = 256
ICON_EDGE = 100.0
ISO_X = 0.866
SHADES = {"up": 1.00, "south": 0.80, "east": 0.60}


def compose_model_icon(model, atlas_image):
    """
    Izometrijska ikona modela (RGBA bajtovi ICON_CANVAS x ICON_CANVAS). Vidljive su
    gornja, juzna (lijevo) i istocna (desno) ploha svakog elementa; blizi piksel
    pobjeduje (dubina x + y + z). Vrh (16, 16, 16) je u sredini platna, kao F u
    ikoni kocke. Zakret elementa i lica se ne crta.
    """
    atlas_width, atlas_height, atlas = atlas_image
    scale = ICON_EDGE / 16.0
    center = ICON_CANVAS / 2.0

    def project(x, y, z):
        return (center + (x - z) * ISO_X * scale,
                center - ((16 - z) + (16 - x)) * 0.5 * scale + (16 - y) * scale)

    canvas = bytearray(ICON_CANVAS * ICON_CANVAS * 4)
    depth = [-1e9] * (ICON_CANVAS * ICON_CANVAS)
    # Cetverokuti entitetskog modela (skrinja, "quads"): dva trokuta s UV-om po vrhu. Vidljiva su lica
    # okrenuta prema promatracu (normala prema +x, +y, +z), sjencana po glavnoj osi normale.
    for quad in model.get("quads", []):
        normal = quad["normal"]
        if normal[0] + normal[1] + normal[2] <= 1e-4:
            continue
        axis = max(range(3), key=lambda i: abs(normal[i]))
        shade = SHADES[("east", "up", "south")[axis]]
        points = [(project(v[0], v[1], v[2]), v) for v in quad["vertices"]]
        for (p0, v0), (p1, v1), (p2, v2) in ((points[0], points[1], points[2]), (points[0], points[2], points[3])):
            det = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0])
            if abs(det) < 1e-6:
                continue
            xs, ys = (p0[0], p1[0], p2[0]), (p0[1], p1[1], p2[1])
            for py in range(max(0, int(min(ys)) - 1), min(ICON_CANVAS - 1, int(max(ys)) + 1) + 1):
                for px in range(max(0, int(min(xs)) - 1), min(ICON_CANVAS - 1, int(max(xs)) + 1) + 1):
                    dx, dy = px + 0.5 - p0[0], py + 0.5 - p0[1]
                    b1 = (dx * (p2[1] - p0[1]) - dy * (p2[0] - p0[0])) / det
                    b2 = (dy * (p1[0] - p0[0]) - dx * (p1[1] - p0[1])) / det
                    b0 = 1.0 - b1 - b2
                    if b0 < 0.0 or b1 < 0.0 or b2 < 0.0:
                        continue
                    d = sum(b0 * v0[i] + b1 * v1[i] + b2 * v2[i] for i in range(3))
                    index = py * ICON_CANVAS + px
                    if d < depth[index]:
                        continue
                    u = min(atlas_width - 1, max(0, int(b0 * v0[3] + b1 * v1[3] + b2 * v2[3])))
                    v = min(atlas_height - 1, max(0, int(b0 * v0[4] + b1 * v1[4] + b2 * v2[4])))
                    texel = atlas[(v * atlas_width + u) * 4:(v * atlas_width + u) * 4 + 4]
                    if texel[3] < 128:
                        continue
                    depth[index] = d
                    canvas[index * 4:index * 4 + 4] = bytes((int(texel[0] * shade), int(texel[1] * shade),
                                                             int(texel[2] * shade), 255))
    for element in model.get("elements", []):
        (fx, fy, fz), (tx, ty, tz) = element["from"], element["to"]
        for face in ("up", "south", "east"):
            data = element["faces"].get(face)
            if data is None:
                continue
            # Ploha kao ishodiste i dva brida u prostoru modela; a i b su 0..1 duz bridova
            if face == "up":
                origin, edge_a, edge_b = (fx, ty, fz), (tx - fx, 0, 0), (0, 0, tz - fz)
            elif face == "south":
                origin, edge_a, edge_b = (fx, ty, tz), (tx - fx, 0, 0), (0, -(ty - fy), 0)
            else:
                origin, edge_a, edge_b = (tx, ty, tz), (0, 0, -(tz - fz)), (0, -(ty - fy), 0)
            o = project(*origin)
            pa = project(origin[0] + edge_a[0], origin[1] + edge_a[1], origin[2] + edge_a[2])
            pb = project(origin[0] + edge_b[0], origin[1] + edge_b[1], origin[2] + edge_b[2])
            e1 = (pa[0] - o[0], pa[1] - o[1])
            e2 = (pb[0] - o[0], pb[1] - o[1])
            det = e1[0] * e2[1] - e1[1] * e2[0]
            if abs(det) < 1e-6:
                continue
            u1, v1, u2, v2 = data["uv"]
            xs = [o[0], pa[0], pb[0], pa[0] + e2[0]]
            ys = [o[1], pa[1], pb[1], pa[1] + e2[1]]
            for py in range(max(0, int(min(ys)) - 1), min(ICON_CANVAS - 1, int(max(ys)) + 1) + 1):
                for px in range(max(0, int(min(xs)) - 1), min(ICON_CANVAS - 1, int(max(xs)) + 1) + 1):
                    dx, dy = px + 0.5 - o[0], py + 0.5 - o[1]
                    a = (e2[1] * dx - e2[0] * dy) / det
                    b = (-e1[1] * dx + e1[0] * dy) / det
                    if not (0.0 <= a < 1.0 and 0.0 <= b < 1.0):
                        continue
                    point = [origin[i] + a * edge_a[i] + b * edge_b[i] for i in range(3)]
                    d = point[0] + point[1] + point[2]
                    index = py * ICON_CANVAS + px
                    if d < depth[index]:
                        continue
                    u = min(atlas_width - 1, max(0, int(u1 + a * (u2 - u1))))
                    v = min(atlas_height - 1, max(0, int(v1 + b * (v2 - v1))))
                    texel = atlas[(v * atlas_width + u) * 4:(v * atlas_width + u) * 4 + 4]
                    if texel[3] < 128:
                        continue
                    depth[index] = d
                    shade = SHADES[face]
                    canvas[index * 4:index * 4 + 4] = bytes((int(texel[0] * shade), int(texel[1] * shade),
                                                             int(texel[2] * shade), 255))
    return bytes(canvas)

_failures = []


def _fail(message):
    _failures.append(message)
    unreal.log_error("[BlockTextures] " + message)


def _info(message):
    unreal.log("[BlockTextures] " + message)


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


def snake(name):
    """"LightBlueDye" -> "light_blue_dye" """
    return re.sub(r"(?<!^)(?=[A-Z])", "_", name).lower()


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
    if not os.path.isfile(TEXTURES_JSON):
        _fail("nema {0} - prvo python Scripts/build_block_data.py step3".format(TEXTURES_JSON))
        return
    with open(TEXTURES_JSON, encoding="utf-8") as handle:
        cubes = json.load(handle)
    with open(ITEMS_JSON, encoding="utf-8") as handle:
        sprites = [entry["itemType"] for entry in json.load(handle) if entry.get("display", {}).get("type") == "sprite"]
    # Predmet bloka s modelom dobiva ikonu iz modela, ne iz teksture predmeta
    model_icons = {faces["item"]: block for block, faces in cubes.items() if faces.get("icon")}
    sprites = [item for item in sprites if item not in model_icons]
    os.makedirs(OUTPUT_DIR, exist_ok=True)

    tasks = []
    expected = []
    with zipfile.ZipFile(jar_path) as jar:
        def add(entry, directory, name):
            try:
                data = jar.read("assets/minecraft/textures/{0}.png".format(entry))
            except KeyError:
                _fail("u jaru nema assets/minecraft/textures/{0}.png".format(entry))
                return
            path = os.path.join(OUTPUT_DIR, name + ".png")
            with open(path, "wb") as handle:
                handle.write(data)
            tasks.append(import_task(path, directory, name))
            expected.append("{0}/{1}".format(directory, name))

        def add_tinted(entry, tint, directory, name):
            """Tekstura pomnozena bojom (items/<id>.json "tints": trava boji ikonu bojom iz colormap/grass.png)."""
            try:
                width, height, rgba = png_util.decode_png(jar.read("assets/minecraft/textures/{0}.png".format(entry)))
            except (KeyError, ValueError) as error:
                _fail("{0}: {1}".format(entry, error))
                return
            color = [int(tint[i:i + 2], 16) for i in (0, 2, 4)]
            pixels = bytearray(rgba)
            for index in range(0, len(pixels), 4):
                for channel in range(3):
                    pixels[index + channel] = pixels[index + channel] * color[channel] // 255
            path = os.path.join(OUTPUT_DIR, name + ".png")
            with open(path, "wb") as handle:
                handle.write(png_util.encode_png(width, height, bytes(pixels)))
            tasks.append(import_task(path, directory, name))
            expected.append("{0}/{1}".format(directory, name))

        def add_atlas(entries, directory, name, icon=None, icon_name=None):
            images = []
            for entry in entries:
                try:
                    width, height, rgba = png_util.decode_png(jar.read("assets/minecraft/textures/{0}.png".format(entry)))
                except (KeyError, ValueError) as error:
                    _fail("{0}: {1}".format(entry, error))
                    return
                # Animirana tekstura je stupac slicica: uzima se prva. Tekstura entiteta (znak, 64 x 32)
                # je sira nego visa i ostaje cijela
                height = min(height, width)
                images.append((width, height, rgba[:width * height * 4]))
            joined = png_util.join_horizontally(images)
            path = os.path.join(OUTPUT_DIR, name + ".png")
            with open(path, "wb") as handle:
                handle.write(png_util.encode_png(*joined))
            tasks.append(import_task(path, directory, name))
            expected.append("{0}/{1}".format(directory, name))
            if icon:
                icon_path = os.path.join(OUTPUT_DIR, icon_name + ".png")
                with open(icon_path, "wb") as handle:
                    handle.write(png_util.encode_png(ICON_CANVAS, ICON_CANVAS, compose_model_icon(icon, joined)))
                tasks.append(import_task(icon_path, ITEM_TEXTURE_DIR, icon_name))
                expected.append("{0}/{1}".format(ITEM_TEXTURE_DIR, icon_name))

        for block, faces in sorted(cubes.items()):
            if "atlas" in faces:
                add_atlas(faces["atlas"], BLOCK_TEXTURE_DIR, "T_" + block, faces.get("icon"), "T_Item_" + faces.get("item", block))
                continue
            for face, key in (("Top", "top"), ("Side", "side"), ("Bottom", "bottom")):
                add("block/" + faces[key], BLOCK_TEXTURE_DIR, "T_{0}_{1}".format(block, face))
            # Kocka s prednjom stranicom (izrezbarena bundeva): M_VoxelBlock_Front trazi i upaljenu
            # inacicu (pec), a blok koji ne gori ima istu
            if "front" in faces:
                for face in ("Front", "FrontLit"):
                    add("block/" + faces["front"], BLOCK_TEXTURE_DIR, "T_{0}_{1}".format(block, face))
        # Tekstura iz Minecraftovog modela predmeta (staklena ploca crta teksturu bloka)
        item_textures = {}
        if os.path.isfile(ITEM_TEXTURES_JSON):
            with open(ITEM_TEXTURES_JSON, encoding="utf-8") as handle:
                item_textures = json.load(handle)
        for item in sorted(sprites):
            source = item_textures.get(item, "item/" + snake(item))
            if isinstance(source, dict):
                add_tinted(source["texture"], source["tint"], ITEM_TEXTURE_DIR, "T_Item_" + item)
            else:
                add(source, ITEM_TEXTURE_DIR, "T_Item_" + item)

        # Prozor i tekst znaka (build_block_data.py): atlas fonta je Minecraftove slike fonta jedna
        # ispod druge, istim redom kojim je Font.json pomaknuo slova
        ui_textures = {}
        if os.path.isfile(UI_TEXTURES_JSON):
            with open(UI_TEXTURES_JSON, encoding="utf-8") as handle:
                ui_textures = json.load(handle)
        for name, source in sorted(ui_textures.items()):
            if isinstance(source, str):
                add(source, UI_TEXTURE_DIR, name)
                continue
            sheets = source["stack"]
            width = max(sheet["width"] for sheet in sheets)
            height = sum(sheet["height"] for sheet in sheets)
            rgba = bytearray(width * height * 4)
            for sheet in sheets:
                sheet_w, sheet_h, pixels = png_util.decode_png(jar.read("assets/minecraft/textures/{0}.png".format(sheet["texture"])))
                for y in range(sheet_h):
                    start = ((sheet["y"] + y) * width) * 4
                    rgba[start:start + sheet_w * 4] = pixels[y * sheet_w * 4:(y + 1) * sheet_w * 4]
            path = os.path.join(OUTPUT_DIR, name + ".png")
            with open(path, "wb") as handle:
                handle.write(png_util.encode_png(width, height, bytes(rgba)))
            tasks.append(import_task(path, UI_TEXTURE_DIR, name))
            expected.append("{0}/{1}".format(UI_TEXTURE_DIR, name))

    _info("uvozim {0} tekstura".format(len(tasks)))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    imported = [path for path in expected if EAL.does_asset_exist(path)]
    for path in expected:
        if path not in imported:
            _fail("uvoz nije uspio: {0}".format(path))
    _info("uvezeno {0} od {1} tekstura".format(len(imported), len(expected)))

    # Slike sucelja: pikseli bez zamucenja i bez mipmapa, kao Minecraftov GUI
    for path in imported:
        if not path.startswith(UI_TEXTURE_DIR + "/"):
            continue
        texture = EAL.load_asset(path)
        texture.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
        texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        EAL.save_loaded_asset(texture, only_if_is_dirty=False)

    # Pixel-art postavke tekstura i MI_* po bloku, pa ikone kocki
    scripts_dir = os.path.join(PROJECT_DIR, "Scripts")
    for script in ("build_block_materials.py", "generate_item_sprites.py"):
        with open(os.path.join(scripts_dir, script), "r", encoding="utf-8") as handle:
            exec(compile(handle.read(), script, "exec"), {"__name__": "__main__"})

    if _failures:
        for message in _failures:
            unreal.log_error("[BlockTextures] NEUSPJEH: " + message)
    else:
        _info("=== gotovo bez gresaka ===")


main()
