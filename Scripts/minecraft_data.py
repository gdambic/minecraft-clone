"""
minecraft_data.py
=================

Zajednicki pristup podacima lokalne Minecraft Java instalacije za skripte koje
iz nje citaju blokove, predmete, recepte i teksture.

Dvije su vrste podataka:

1. Datoteke u jaru (blockstates, modeli, tablice plijena, oznake, recepti,
   teksture) - citaju se izravno iz zip arhive.
2. Ono sto u jaru nije u podacima nego u kodu (cvrstoca, zvuk, razina svjetla,
   obris i kolizija po stanju). To se dobije pokretanjem Minecraftovog koda:
   Scripts/minecraft_dump/BlockDump.java ucita registar blokova i ispise ga u
   Intermediate/MinecraftData/registry.json.

Obican Python, bez editora:

    python Scripts/minecraft_data.py            # napravi registry.json ako ga nema
    python Scripts/minecraft_data.py --force    # napravi ga ponovno

Treba JDK (javac) i Java 21 ili novija za pokretanje; trazi ih u JAVA_HOME, u
Minecraft Launcheru i u uobicajenim mapama pod Program Files.
"""

import glob
import json
import os
import re
import subprocess
import sys
import urllib.request
import zipfile

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MINECRAFT_DIR = os.path.join(os.environ.get("APPDATA", ""), ".minecraft")
CACHE_DIR = os.path.join(PROJECT_DIR, "Intermediate", "MinecraftData")
REGISTRY_PATH = os.path.join(CACHE_DIR, "registry.json")
DUMP_SOURCE = os.path.join(PROJECT_DIR, "Scripts", "minecraft_dump", "BlockDump.java")

MIN_JAVA = 21

# Verzija iz koje su napravljeni svi podaci igre. Od 26.1 Minecraft nije obfusciran i nema client_mappings,
# a BlockDump cita klase po Mojangovim mappingsima, pa se ne uzima najnovija instalirana verzija.
MINECRAFT_VERSION = "1.21.11"


def _version_key(name):
    return [int(part) if part.isdigit() else part for part in re.split(r"(\d+)", name)]


def find_version():
    """Instalirana verzija MINECRAFT_VERSION: (ime, putanja jara, putanja json-a), ili None."""
    version = MINECRAFT_VERSION
    jar = os.path.join(MINECRAFT_DIR, "versions", version, version + ".jar")
    meta = os.path.join(MINECRAFT_DIR, "versions", version, version + ".json")
    if os.path.isfile(jar) and os.path.isfile(meta):
        return version, jar, meta
    return None


def open_jar():
    version = find_version()
    if not version:
        sys.exit("Minecraft " + MINECRAFT_VERSION + " nije instaliran u " + MINECRAFT_DIR)
    return zipfile.ZipFile(version[1])


def read_json(jar, path):
    """JSON datoteka iz jara ili None ako je nema."""
    try:
        return json.loads(jar.read(path).decode("utf-8"))
    except KeyError:
        return None


def list_names(jar, folder, suffix=".json"):
    """Imena datoteka (bez nastavka) izravno u mapi jara."""
    prefix = folder.rstrip("/") + "/"
    return sorted(name[len(prefix):-len(suffix)] for name in jar.namelist()
                  if name.startswith(prefix) and name.endswith(suffix) and "/" not in name[len(prefix):])


def read_tag(jar, kind, name, _seen=None):
    """Clanovi oznake (data/minecraft/tags/<kind>/<name>.json), s razrijesenim ugnijezdenim oznakama."""
    seen = _seen if _seen is not None else set()
    if name in seen:
        return []
    seen.add(name)
    data = read_json(jar, "data/minecraft/tags/%s/%s.json" % (kind, name))
    result = []
    for value in (data or {}).get("values", []):
        if isinstance(value, dict):
            value = value["id"]
        if value.startswith("#"):
            result.extend(read_tag(jar, kind, value.split(":")[-1], seen))
        else:
            result.append(value.split(":")[-1])
    return result


# ---------------------------------------------------------------------------
# Registar iz Minecraftovog koda
# ---------------------------------------------------------------------------

def _java_major(java_exe):
    try:
        output = subprocess.run([java_exe, "-version"], capture_output=True, text=True).stderr
    except OSError:
        return 0
    match = re.search(r'version "(\d+)', output)
    return int(match.group(1)) if match else 0


def _java_homes():
    homes = []
    if os.environ.get("JAVA_HOME"):
        homes.append(os.environ["JAVA_HOME"])
    patterns = [
        r"C:\Program Files (x86)\Minecraft Launcher\runtime\*\windows-x64\*",
        r"C:\Program Files\Microsoft\jdk-*",
        r"C:\Program Files\Eclipse Adoptium\jdk-*",
        r"C:\Program Files\Java\jdk-*",
        r"C:\Program Files\Android\openjdk\jdk-*",
    ]
    for pattern in patterns:
        homes.extend(sorted(glob.glob(pattern), key=_version_key, reverse=True))
    return homes


def find_java_tools():
    """(javac, java): bilo koji javac i java verzije MIN_JAVA ili novije."""
    javac = None
    java = None
    for home in _java_homes():
        candidate = os.path.join(home, "bin", "javac.exe")
        if javac is None and os.path.isfile(candidate):
            javac = candidate
        candidate = os.path.join(home, "bin", "java.exe")
        if java is None and os.path.isfile(candidate) and _java_major(candidate) >= MIN_JAVA:
            java = candidate
    return javac, java


def _mappings_path(version, meta_path):
    path = os.path.join(CACHE_DIR, version + "-client.txt")
    if not os.path.isfile(path):
        with open(meta_path, encoding="utf-8") as f:
            url = json.load(f)["downloads"]["client_mappings"]["url"]
        print("Skidam mappings: " + url)
        urllib.request.urlretrieve(url, path)
    return path


def _classpath(jar_path, meta_path):
    with open(meta_path, encoding="utf-8") as f:
        meta = json.load(f)
    entries = [jar_path]
    for library in meta["libraries"]:
        artifact = library.get("downloads", {}).get("artifact")
        if not artifact:
            continue
        path = os.path.join(MINECRAFT_DIR, "libraries", *artifact["path"].split("/"))
        if os.path.isfile(path):
            entries.append(path)
    return entries


def build_registry(force=False):
    """Napravi Intermediate/MinecraftData/registry.json ako ga nema; vrati putanju."""
    version = find_version()
    if not version:
        sys.exit("Minecraft " + MINECRAFT_VERSION + " nije instaliran u " + MINECRAFT_DIR)
    name, jar_path, meta_path = version

    if (not force and os.path.isfile(REGISTRY_PATH)
            and os.path.getmtime(REGISTRY_PATH) > max(os.path.getmtime(jar_path), os.path.getmtime(DUMP_SOURCE))):
        return REGISTRY_PATH

    os.makedirs(CACHE_DIR, exist_ok=True)
    javac, java = find_java_tools()
    if not javac or not java:
        sys.exit("Treba javac i Java %d+ (nadeno: javac=%s, java=%s)" % (MIN_JAVA, javac, java))

    mappings = _mappings_path(name, meta_path)
    class_dir = os.path.join(CACHE_DIR, "classes")
    os.makedirs(class_dir, exist_ok=True)
    subprocess.run([javac, "-encoding", "UTF-8", "-d", class_dir, DUMP_SOURCE], check=True)

    classpath = os.pathsep.join([class_dir] + _classpath(jar_path, meta_path))
    print("Pokrecem Minecraft %s (%s)" % (name, java))
    if subprocess.run([java, "-cp", classpath, "mcdump.BlockDump", mappings, REGISTRY_PATH], cwd=CACHE_DIR).returncode != 0:
        sys.exit("BlockDump nije uspio (greska je iznad)")
    return REGISTRY_PATH


def fuel_values():
    """{id predmeta: tickovi gorenja} iz FuelValues.vanillaBurnTimes (osnovno vrijeme 200).

    Popis goriva je u kodu, ne u podacima: javap ispise bytecode metode, a ovdje se
    izvrsi niz builder.add(predmet ili oznaka, vrijeme) i na kraju builder.remove(oznaka).
    Kasniji add gazi raniji, kao Object2IntMap.put u Minecraftu.
    """
    version = find_version()
    if not version:
        sys.exit("Minecraft " + MINECRAFT_VERSION + " nije instaliran u " + MINECRAFT_DIR)
    name, jar_path, meta_path = version
    javac, _java = find_java_tools()
    javap = os.path.join(os.path.dirname(javac or ""), "javap.exe")
    if not os.path.isfile(javap):
        sys.exit("Treba javap (uz javac): " + javap)

    classes, fields = {}, {}
    current = None
    with open(_mappings_path(name, meta_path), encoding="utf-8") as f:
        for line in f:
            match = re.match(r"^(\S+) -> (\S+):$", line)
            if match:
                current = match.group(2)
                classes[current] = match.group(1)
                continue
            match = re.match(r"^\s+\S+ (\w+) -> (\w+)$", line)
            if match and current:
                fields[(current, match.group(2))] = match.group(1)
    obf = {deobf: o for o, deobf in classes.items()}["net.minecraft.world.level.block.entity.FuelValues"]

    class_dir = os.path.join(CACHE_DIR, "fuel")
    os.makedirs(class_dir, exist_ok=True)
    with zipfile.ZipFile(jar_path) as jar:
        jar.extract(obf + ".class", class_dir)
    listing = subprocess.run([javap, "-c", "-p", "-constants", os.path.join(class_dir, obf + ".class")],
                             capture_output=True, text=True, check=True).stdout.split("\n")

    # Metoda s osnovnim vremenom kao trecim argumentom: vanillaBurnTimes(provider, flags, int)
    start = next(i for i, line in enumerate(listing) if re.search(r"public static %s a\(.*, int\);" % re.escape(obf), line))
    stack, steps = [], []
    for line in listing[start + 1:]:
        if line.startswith("  public") or line.strip() == "}":
            break
        match = re.search(r"getstatic\s+#\d+\s+// Field ([\w$]+)\.(\w+):", line)
        if match:
            owner = classes.get(match.group(1), match.group(1)).split(".")[-1]
            stack.append((owner, fields.get((match.group(1), match.group(2)), match.group(2)).lower()))
            continue
        if "iload_2" in line:
            stack.append(200)
            continue
        match = re.search(r"(?:bipush|sipush)\s+(-?\d+)|iconst_(\d)", line)
        if match:
            stack.append(int(match.group(1) or match.group(2)))
            continue
        for op, fn in (("imul", lambda a, b: a * b), ("idiv", lambda a, b: a // b), ("iadd", lambda a, b: a + b)):
            if re.search(r"\b%s\b" % op, line):
                b, a = stack.pop(), stack.pop()
                stack.append(fn(a, b))
        if "invokevirtual" in line and ("L%s$a;" % obf) in line:
            if ";I)" in line:
                ticks, target = stack.pop(), stack.pop()
                steps.append(("add", target, ticks))
            else:
                steps.append(("remove", stack.pop(), None))

    jar = zipfile.ZipFile(jar_path)
    result = {}
    for action, (owner, field), ticks in steps:
        items = read_tag(jar, "item", field) if owner == "ItemTags" else [field]
        for item in items:
            if action == "add":
                result[item] = ticks
            else:
                result.pop(item, None)
    return result


def dye_text_colors():
    """{ime boje: boja teksta na znaku} iz DyeColor (zadnji broj konstruktora je textColor).

    Konstruktor u statickom inicijalizatoru prima redom ime konstante, redni broj, id, ime,
    boju tekstura, MapColor (getstatic), boju vatrometa i boju teksta; javap ih ispise kao
    konstante prije poziva <init>.
    """
    version = find_version()
    if not version:
        sys.exit("Minecraft " + MINECRAFT_VERSION + " nije instaliran u " + MINECRAFT_DIR)
    name, jar_path, meta_path = version
    javac, _java = find_java_tools()
    javap = os.path.join(os.path.dirname(javac or ""), "javap.exe")
    if not os.path.isfile(javap):
        sys.exit("Treba javap (uz javac): " + javap)
    obf = None
    with open(_mappings_path(name, meta_path), encoding="utf-8") as f:
        for line in f:
            match = re.match(r"^net\.minecraft\.world\.item\.DyeColor -> (\S+):$", line)
            if match:
                obf = match.group(1)
                break
    class_dir = os.path.join(CACHE_DIR, "dyecls")
    os.makedirs(class_dir, exist_ok=True)
    with zipfile.ZipFile(jar_path) as jar:
        jar.extract(obf + ".class", class_dir)
    listing = subprocess.run([javap, "-c", "-p", "-constants", os.path.join(class_dir, obf + ".class")],
                             capture_output=True, text=True, check=True).stdout.split("\n")
    start = next(i for i, line in enumerate(listing) if line.strip() == "static {};")
    result, current, numbers = {}, None, []
    for line in listing[start:]:
        match = re.search(r"// String ([a-z_]+)$", line)
        if match:
            current, numbers = match.group(1), []
            continue
        match = re.search(r"// int (-?\d+)$|(?:bipush|sipush)\s+(-?\d+)|iconst_(\d)", line)
        if match and current:
            numbers.append(int(next(g for g in match.groups() if g is not None)))
            continue
        if current and "invokespecial" in line and "<init>" in line:
            result[current] = numbers[-1]
            current = None
    return result


def load_registry():
    """{"blocks": {id: {...}}, "items": {id: {...}}} - vidi BlockDump.java."""
    with open(build_registry(), encoding="utf-8") as f:
        return json.load(f)


if __name__ == "__main__":
    path = build_registry(force="--force" in sys.argv)
    with open(path, encoding="utf-8") as f:
        registry = json.load(f)
    states = sum(len(block["states"]) for block in registry["blocks"].values())
    print("%s: %d blokova, %d stanja, %d predmeta" % (path, len(registry["blocks"]), states, len(registry["items"])))
