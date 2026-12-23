"""dropin-build: build Big Red Launcher (PATCH.DLL and the launcher) into work/build/dropin/.

PATCH.DLL is the fix: it stands in for the game's TIMER.DLL (the same exports) and patches
the game in memory. The launcher makes WINRACEP.EXE, its own copy of the player's
WINRACE.EXE, with its section headers corrected (win_headers.py) and its import of
timer.dll changed to PATCH.DLL (the same length), so the game loads ours and the game's
own TIMER.DLL stays as it is; and, when cnc-ddraw is there (shipped as CNCDD.DLL), its
import of DDRAW.dll changed to CNCDD.DLL, so Wine and Proton can't put their own
DirectDraw in its place (winracep() below; src/launcher/winfix.c does the same).
1. Checks work/game/WINRACE.EXE is the v2.25 file from the game manifest.
2. Checks every patch site and protected range in data/dropin-patches.json against it
   (each site's original bytes; each range by SHA-256, recording values the first time),
   and each content patch against the player's own game files; writes exe.h with the
   checksums of WINRACEP.EXE (with and without cnc-ddraw), and of WINRACE.EXE as
   installed and header-corrected in place (as launchers before 2026-11-15 did): the DLL
   accepts all four; and the sites made into code (dropin_sites.py: fixes.h, sites.h,
   trampolines.asm, patch-listing.txt). The Data tab's fixes to the game's level files,
   data/dropin-data.json and src/dropin/epson-vehicles.json (the Epson CD's distant vehicles),
   checked against the player's archives the same way, made into datafix.h (dropin_data.py).
   Makes the settings' reader and the launcher's lists and rows from
   data/dropin-settings.json (dropin_settings.py: settings.h, settings_ui.h), checking
   src/dropin/BRRFIX.INI lists every setting with its default.
   Writes splashw.h from src/dropin/BRS2.RAW-wide.png: the widescreen version of the start-up
   splash (BRS2.RAW) made for Big Red Launcher, read here without Pillow.
   Writes padmaps.h from SDL's controller database (SDL_GameControllerDB, pinned below,
   downloaded into tools/third-party/ and checked by SHA-256): the Windows pads Windows reads
   itself, by USB vendor and product, and which button, hat or axis is each of A, B, Back,
   Start, the triggers, the shoulders and the D-pad (controller.c).
3. Compiles src/dropin/ with Open Watcom v2 (the pinned snapshot in tools/open-watcom/,
   see docs/KNOWLEDGE.md, Tools; its Linux programs in binl64/, or on macOS armo64/ or
   bino64/, which the snapshot also holds) for Windows 95 and later: 486 instructions, its own C
   runtime linked in, so the DLL needs only Windows system DLLs (not msvcrt.dll).
4. Builds the launcher from src/launcher/ with the same compiler: the header corrector
   (winfix.c), and the "Patch the DOS version" button, which compiles in the DOS patcher
   (src/brrpatch/brrpatch.c) with the DOS patch's steps from brrpatch-build's brrdata.h,
   made here from data/dos-patches.json and work/game/RACING.EXE (so run dos-build first
   if it changed that file). brrpatch.c and winfix.c use standard C file functions (for
   DOS and for tests on any machine); here they get Windows' own instead
   (src/launcher/winfile.h, forced in), because Open Watcom's fread would bring the
   runtime's console code into a Windows program (a size and tidiness choice: the four
   console functions it imports are in data/win95-api.json's Windows 95 list).
5. Checks both programs: imports from Windows system DLLs only, every function in
   data/win95-api.json (Windows 95's; dropin-compat --dlls checks against real ones),
   and PE headers marked for Windows 4.0; and the DLL has exactly the original
   TIMER.DLL's exports and ordinals. Copies BRRFIX.INI and ddraw.ini beside them.
   WINRACEP.EXE itself is game content: only the launcher makes it, from the player's file.
   Then tidies the three programs' headers (pe_tidy.py: the usual section names and header
   fields, a checksum; code and data untouched), as antivirus heuristics weigh odd headers.
6. Builds PATCHNT.DLL from src/dropin/nt/, the Modern renderer's companion for the Windows NT
   family (Windows 2000 onwards, Wine, Proton), which PATCH.DLL loads at run time only there:
   with MinGW-w64's i686 GCC (i686-w64-mingw32-gcc: from PATH, for example Homebrew's
   mingw-w64 or a Linux distribution's package, or else inside the brr-dev distrobox), -O2,
   SSE2, no C runtime, libgcc linked in statically. Checks it: PE i386, imports from Windows
   system DLLs only, exactly its exports. It isn't meant for Windows 95 (dropin-compat skips
   it). --no-nt leaves it out (PATCH.DLL then does that work on the game's thread).
Example:
    python3 brr.py dropin-build
    python3 brr.py dropin-build --no-nt
"""

import contextlib
import hashlib
import io
import json
import os
import platform
import re
import shutil
import struct
import subprocess
import textwrap
import urllib.request
import zlib

import dropin_data
import dropin_settings
import dropin_sites
import pe_tidy
from common import DATA, ROOT, WORK
from pathlib import Path
from prepkit import rel

HELP = "build Big Red Launcher (PATCH.DLL and the launcher) into work/build/dropin/"

SOURCE = ROOT / "src" / "dropin"
OUT = WORK / "build" / "dropin"
PATCHES = DATA / "dropin-patches.json"
DATA_FIXES = DATA / "dropin-data.json"
EPSON_FIX = SOURCE / "epson-vehicles.json"  # one more Data fix: the Epson CD's distant vehicles (epson-lods)
SETTINGS = DATA / "dropin-settings.json"
WIN95_API = DATA / "win95-api.json"
MANIFEST = DATA / "game-manifest.json"
GAME = WORK / "game"
# The widescreen start-up splash made for Big Red Launcher: 320x180 (square pixels) or W x 200 (the
# menus' pixel shape), BRS2.RAW's palette; BRR_SPLASH_WIDE (tests) reads another file instead
SPLASH_WIDE = Path(os.environ.get("BRR_SPLASH_WIDE") or ROOT / "src" / "dropin" / "BRS2.RAW-wide.png")
SYSTEM_DLLS = {"kernel32.dll", "user32.dll", "gdi32.dll", "winmm.dll", "advapi32.dll"}
C_FILES = ["main.c", "clock.c", "patch.c", "interp.c", "camera.c", "debug.c", "angles.c", "display.c",
           "music.c", "decoders.c", "sha256.c", "tracks.c", "controller.c", "keys.c", "render.c", "distance.c",
           "sky.c", "shade.c", "palanim.c", "hud.c", "persp.c", "horizon.c", "sound.c", "menunav.c", "navwin.c",
           "splash.c", "pause.c", "features.c", "hooks.c", "gamesyms.c", "datafix.c", "threads.c",
           "frametime.c", "menu3d.c", "tunnels.c", "fog.c", "nearclip.c", "flatobj.c", "finish.c",
           "loops.c", "light.c", "shadow.c", "weld.c", "hudart.c", "profile.c"]
# Third-party code compiled in: pinned, downloaded at build time, checked by SHA-256, never committed
THIRD_PARTY = ROOT / "tools" / "third-party"
DECODERS = [
    ("dr_flac-flac-0.13.4", "dr_flac.h",
     "https://raw.githubusercontent.com/mackron/dr_libs/flac-0.13.4/dr_flac.h",
     "b8078eeb5d523502eb7964508cd7ec8450bc79d383bec90aa17fd9e2fefd9c24"),
    ("stb_vorbis-4e9b368", "stb_vorbis.c",
     "https://raw.githubusercontent.com/nothings/stb/4e9b368bfc071e97206ea5c6adba68dd0cbf8897/stb_vorbis.c",
     "4c7cb2ff1f7011e9d67950446b7eb9ca044f2e464d76bfbb0b84dd2e23e65636"),
]
# SDL's controller database (zlib licence; THIRD-PARTY.txt): which button is which on pads
# without XInput, made into padmaps.h. Pinned like the decoders; to move to a newer commit,
# change the commit and the SHA-256 (python3 brr.py dropin-build says the new file's)
CONTROLLER_DB = ("SDL_GameControllerDB-01af257", "gamecontrollerdb.txt",
                 "https://raw.githubusercontent.com/mdqinc/SDL_GameControllerDB/"
                 "01af257a606ebec9b932f274129c383873bbda67/gamecontrollerdb.txt",
                 "70215ee73f266b91e863fe42bd798bd5a1cee471932748c6660d9c9b97b96c7c")
# their code isn't ours to tidy: compiled with warnings off
QUIET_FILES = {"decoders.c"}
ASM_FILES = ["thunks.asm"]
# The original TIMER.DLL's exports: (ordinal, name, our symbol)
# PATCH.DLL's exports: the original TIMER.DLL's four, which WINRACE.EXE imports by name, after
# one that does nothing, first, for rundll32 and the like, which try a DLL's first export (the
# timer's count, a variable, was first, and crashed them)
NO_OP_EXPORT = (1, "BrrNoOp", "_brr_no_op@16")
EXPORTS = [NO_OP_EXPORT, (2, "_TIMER_Count", "_brr_timer_count"), (3, "_TIMER_Handler@20", "_brr_TIMER_Handler"),
           (4, "TIMER_Init_", "_brr_TIMER_Init"), (5, "TIMER_Shutdown_", "_brr_TIMER_Shutdown")]
# -ecc: C calling convention by default (the thunks call our C that way); -4 -fp3: 486
# instructions and inline 387 maths; -zp8 -ei: structure layout and enums as MSVC/GCC do them
CFLAGS = ["-q", "-bt=nt", "-bd", "-za99", "-ecc", "-4", "-fp3", "-zp8", "-ei", "-s", "-ox",
          "-w4", "-we"]
WATCOM = ROOT / "tools" / "open-watcom" / "2026-11-01"
# PATCHNT.DLL (step 6): MinGW-w64 GCC for i686, with no C runtime: it imports KERNEL32.DLL only,
# and gets any helper routines GCC calls from libgcc, linked in (the GCC Runtime Library Exception)
NT_SOURCE = SOURCE / "nt"
NT_DLL = "PATCHNT.DLL"
NT_FILES = ["patchnt.c"]
NT_COMPILER = "i686-w64-mingw32-gcc"
NT_CFLAGS = ["-std=c11", "-O2", "-march=i686", "-mtune=generic", "-msse2", "-mfpmath=sse",
             "-mincoming-stack-boundary=2",  # callers (Open Watcom code, Windows) keep only 4-byte alignment
             "-ffreestanding", "-fno-stack-protector", "-fno-asynchronous-unwind-tables",
             "-fno-tree-loop-distribute-patterns",  # no memset or memcpy calls made up by the compiler
             "-Wall", "-Wextra", "-Werror"]
NT_LDFLAGS = ["-shared", "-nostdlib", "-static-libgcc", "-s", "-Wl,-e,_patchnt_entry@12",
              "-Wl,--subsystem,windows:5.0", "-Wl,--major-os-version,5", "-Wl,--minor-os-version,0",
              "-Wl,--no-insert-timestamp", "-Wl,--dynamicbase", "-Wl,--nxcompat"]
NT_LIBRARIES = ["-lkernel32", "-lgcc"]
NT_EXPORTS = ["patchnt_begin", "patchnt_join", "patchnt_processors", "patchnt_run", "patchnt_start", "patchnt_version"]
WATCOM_RELEASE = "https://github.com/open-watcom/open-watcom-v2/releases/tag/2026-11-01-Build"


class BuildError(Exception):
    pass


# ---- a minimal PE reader (sections, exports, imports) ----
class PE:
    def __init__(self, data):
        self.data = data
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        if data[pe:pe + 4] != b"PE\0\0":
            raise BuildError("not a PE file")
        sections, opt_size = struct.unpack_from("<H12xH", data, pe + 6)
        opt = pe + 24
        self.image_base = struct.unpack_from("<I", data, opt + 28)[0]
        self.dirs = [struct.unpack_from("<II", data, opt + 96 + 8 * i) for i in range(16)]
        self.sections = []
        for i in range(sections):
            s = opt + opt_size + 40 * i
            vsize, va, rsize, raw = struct.unpack_from("<IIII", data, s + 8)
            self.sections.append((va, max(vsize, rsize), raw, rsize))

    def offset(self, rva):
        for va, size, raw, rsize in self.sections:
            if va <= rva < va + size:
                if rva - va >= rsize:
                    raise BuildError(f"RVA 0x{rva:X} is in uninitialised data")
                return raw + rva - va
        raise BuildError(f"RVA 0x{rva:X} is not in any section")

    def read(self, address, size):
        start = self.offset(address - self.image_base)
        return self.data[start:start + size]

    def cstring(self, rva):
        start = self.offset(rva)
        return self.data[start:self.data.index(b"\0", start)].decode("latin-1")

    def exports(self):
        rva, size = self.dirs[0]
        if not size:
            return []
        d = self.offset(rva)
        base, nfunc, nnames, funcs, names, ords = struct.unpack_from("<16xIIIIII", self.data, d)
        named = {}
        for i in range(nnames):
            name = self.cstring(struct.unpack_from("<I", self.data, self.offset(names) + 4 * i)[0])
            named[struct.unpack_from("<H", self.data, self.offset(ords) + 2 * i)[0]] = name
        return sorted((base + i, named.get(i, "")) for i in range(nfunc))

    def header(self):
        """(machine, OS version, subsystem, subsystem version) from the PE headers."""
        pe = struct.unpack_from("<I", self.data, 0x3C)[0]
        machine = struct.unpack_from("<H", self.data, pe + 4)[0]
        opt = pe + 24
        os_major, os_minor = struct.unpack_from("<HH", self.data, opt + 40)
        sub_major, sub_minor = struct.unpack_from("<HH", self.data, opt + 48)
        subsystem = struct.unpack_from("<H", self.data, opt + 68)[0]
        return machine, (os_major, os_minor), subsystem, (sub_major, sub_minor)

    def imported_functions(self):
        """{dll: [function names, or #ordinal]} from the import table."""
        rva, size = self.dirs[1]
        found, d = {}, self.offset(rva) if size else None
        while d is not None:
            lookup, _t, _f, name_rva, thunk = struct.unpack_from("<IIIII", self.data, d)
            if not name_rva:
                break
            names, entry = [], self.offset(lookup or thunk)
            while True:
                value = struct.unpack_from("<I", self.data, entry)[0]
                if not value:
                    break
                names.append(f"#{value & 0xFFFF}" if value & 0x80000000
                             else self.cstring(value + 2))
                entry += 4
            found[self.cstring(name_rva)] = names
            d += 20
        return found

    def import_name_offsets(self):
        """{dll name: file offset of the name} from the import table."""
        rva, size = self.dirs[1]
        found, d = {}, self.offset(rva) if size else None
        while d is not None:
            name_rva = struct.unpack_from("<I", self.data, d + 12)[0]
            if not name_rva:
                break
            found[self.cstring(name_rva)] = self.offset(name_rva)
            d += 20
        return found

    def imports(self):
        rva, size = self.dirs[1]
        found, d = [], self.offset(rva) if size else None
        while d is not None:
            name_rva = struct.unpack_from("<I", self.data, d + 12)[0]
            if not name_rva:
                break
            found.append(self.cstring(name_rva))
            d += 20
        return found


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def corrected_sha256():
    """The v2.25 WINRACE.EXE's SHA-256 with its section headers corrected in place, as
    launchers before 2026-11-15 left it (still recognised)."""
    import win_headers
    return sha256(win_headers.corrected((GAME / "WINRACE.EXE").read_bytes())[0])


# WINRACEP.EXE's import renames: (the game's import name, ours), each the same length
TIMER_IMPORT = (b"timer.dll", b"PATCH.DLL")
DDRAW_IMPORT = (b"DDRAW.dll", b"CNCDD.DLL")
CNC_DDRAW_DLL = DDRAW_IMPORT[1].decode()


def import_offset(data, name):
    """The file offset of an import's DLL name in the game, checked to be exactly that name."""
    offsets = {n.lower(): at for n, at in PE(data).import_name_offsets().items()}
    at = offsets.get(name.decode().lower())
    if at is None or data[at:at + len(name) + 1] != name + b"\0":
        raise BuildError(f"WINRACE.EXE doesn't import {name.decode()} under exactly that name")
    return at


def winracep(data, cnc_ddraw=True):
    """WINRACEP.EXE from a WINRACE.EXE: section headers corrected, timer.dll imported as
    PATCH.DLL and, with cnc-ddraw, DDRAW.dll as CNCDD.DLL. The launcher's winfix.c does the
    same for the v2.25 file."""
    import win_headers
    fixed = bytearray(win_headers.corrected(data)[0])
    for old, new in (TIMER_IMPORT, DDRAW_IMPORT) if cnc_ddraw else (TIMER_IMPORT,):
        at = import_offset(data, old)
        fixed[at:at + len(new)] = new
    return bytes(fixed)


def winracep_sha256(cnc_ddraw=True):
    return sha256(winracep((GAME / "WINRACE.EXE").read_bytes(), cnc_ddraw))


def game_file():
    """A reader of the game's archived files for checking content patches, (archive, name) ->
    bytes or None; None where the archive reader isn't (the public repository)."""
    try:
        import wap
    except ImportError:
        return None

    def read(archive, name):
        path = next(GAME.rglob(archive), None)
        if path is None:
            return None
        for entry, method, size, packed in wap.entries(path.read_bytes()):
            if entry.upper() == name.upper():
                return wap.unpack(method, size, packed)
        return None
    return read


def check_sites(exe):
    """Check (or record) each site's original bytes and each protected range's SHA-256; return
    the patches document."""
    doc = json.loads(PATCHES.read_text())
    try:
        recorded = dropin_sites.check(doc, exe.read, game_file())
    except dropin_sites.SiteError as error:
        raise BuildError(str(error))
    if recorded:
        PATCHES.write_text(json.dumps(doc, indent=1, ensure_ascii=False) + "\n")
        print(f"  recorded {recorded} value(s) in {rel(PATCHES)}")
    return doc


def write_header(doc, exe_sha, exe_size):
    """exe.h: the checksums the DLL accepts and the protected ranges; then the sites (dropin_sites)."""
    lines = ["/* Generated by python3 brr.py dropin-build from data/dropin-patches.json and the game. */",
             "/* fix: the one patch group allowed to patch the range (its \"patched_by\"), or -1 */",
             "struct range_info { const char *name; uint32_t address, size; const char *sha256; int fix; };",
             f'#define EXPECTED_EXE_SHA256 "{exe_sha}"',
             f'#define EXPECTED_EXE_CORRECTED_SHA256 "{corrected_sha256()}"',
             f'#define EXPECTED_WINRACEP_SHA256 "{winracep_sha256()}"',
             f'#define EXPECTED_WINRACEP_PLAIN_SHA256 "{winracep_sha256(False)}"',
             f'#define CNC_DDRAW_DLL "{CNC_DDRAW_DLL}"',
             f"#define EXPECTED_EXE_SIZE {exe_size}u",
             "static const struct range_info PROTECTED[] = {"]
    for r in doc["protected"]:
        fix = f'FIX_{r["patched_by"]}' if "patched_by" in r else "-1"
        lines.append(f'    {{"{r["name"]}", {r["address"]}u, {r["size"]}u, "{r["sha256"]}", {fix}}},')
    lines.append("};")
    (OUT / "exe.h").write_text("\n".join(lines) + "\n")
    (OUT / "sites.h").unlink(missing_ok=True)
    env = watcom_env()

    def run_wasm(asm, obj):
        run_tool([str(watcom_bin() / "wasm"), "-q", "-4", f"-fo={obj}", str(asm)], env, f"assembling {asm.name}")
    try:
        count, parts, checked = dropin_sites.write(doc, OUT, dropin_sites.game_names(SOURCE / "gamesyms.h"), run_wasm)
    except dropin_sites.SiteError as error:
        raise BuildError(str(error))
    rules = set(re.findall(r"case FIX_(\w+):", (SOURCE / "features.c").read_text()))
    groups = {site["fix"] for site in doc["sites"]} | {entry["fix"] for entry in doc.get("content", [])}
    if groups - rules or rules - groups:
        raise BuildError("src/dropin/features.c's rules and data/dropin-patches.json's groups differ: "
                         + ", ".join(sorted(groups ^ rules)))
    write_data_fixes()
    print(f"  {count} patch sites made into code ({parts} pieces of assembly assembled); "
          + (f"{checked} trampolines checked with objdump; listing in {rel(OUT / 'patch-listing.txt')}"
             if checked is not None else "no objdump here: trampolines unchecked, no listing"))


def write_data_fixes():
    """datafix.h from data/dropin-data.json (the launcher's Data tab) and src/dropin/epson-vehicles.json,
    each file checked against the player's archives where they're here."""
    doc = json.loads(DATA_FIXES.read_text())
    doc["fixes"].append(json.loads(EPSON_FIX.read_text()))
    try:
        checked = dropin_data.check(doc, game_file())
        fixes, files, edits = dropin_data.write(doc, OUT)
    except dropin_data.DataError as error:
        raise BuildError(str(error))
    print(f"  {fixes} data fixes ({files} files, {edits} edits) from {rel(DATA_FIXES)} and {rel(EPSON_FIX)}"
          + (f"; {checked} files checked against the game's archives" if checked else ""))


HUD_ART = SOURCE / "hudart.json"
HUD_ART_KINDS = {"aa": 0, "solid": 1, "blocks": 2}


def hud_art_header(path=None):
    """hudart.h from src/dropin/hudart.json (python3 brr.py hud-art): the new HUD art's outlines,
    as tables for hudart.c. Also the preview's (scripts/hud_art.py)."""
    import json
    doc = json.loads(HUD_ART.read_text())
    points, rings, blocks, layers, sprites, maps = [], [], [], [], [], []

    def item(a, key):
        first = len(layers)
        for layer in a["layers"]:
            colours = layer["colours"] if "colours" in layer else [layer.get("colour", 0), 0, 0, 0]
            if layer["kind"] == "blocks":
                start = len(blocks)
                for x, y, w, h, c in layer["blocks"]:
                    while w > 0:  # widths to 255
                        blocks.append((x, y, min(w, 255), h, c))
                        x, w = x + 255, w - 255
                layers.append((2, colours, 0, start, len(blocks) - start))
            else:
                start = len(rings)
                for r in layer["rings"]:
                    rings.append((len(points) // 2, len(r) // 2))
                    points.extend(r)
                layers.append((HUD_ART_KINDS[layer["kind"]], colours, layer.get("width", 0), start, len(rings) - start))
        return (key, a["w"], a["h"], first, len(layers) - first)

    for index, a in doc["sprites"].items():
        sprites.append(item(a, int(index)))
    for m in doc["maps"]:
        maps.append(item(m, int(m["key"], 16)))
    if any(not -32768 <= v < 32768 for v in points):
        raise BuildError(f"{rel(HUD_ART)}: a coordinate out of range")

    def table(kind, name, rows, per_line=8):
        out = [f"static const {kind} {name}[] = {{"]
        for i in range(0, len(rows), per_line):
            out.append("    " + " ".join(rows[i:i + per_line]))
        out.append("};")
        return out

    lines = [f"/* Generated by dropin_build.py from {HUD_ART.name} (python3 brr.py hud-art): the new HUD art (hudart.c). */"]
    lines += table("int16_t", "art_points", [f"{v}," for v in points], 24)
    lines += table("struct art_ring", "art_rings", [f"{{{a},{b}}}," for a, b in rings])
    lines += table("struct art_block", "art_blocks", [f"{{{x},{y},{w},{h},{c}}}," for x, y, w, h, c in blocks] or ["{0,0,0,0,0},"])
    lines += table("struct art_layer", "art_layers",
                   [f"{{{k},{{{c[0]},{c[1]},{c[2]},{c[3]}}},{wd},{f},{n}}}," for k, c, wd, f, n in layers], 4)
    lines += table("struct art_item", "art_sprites", [f"{{{k}u,{w},{h},{f},{n}}}," for k, w, h, f, n in sprites], 4)
    lines += table("struct art_item", "art_maps", [f"{{0x{k:08X}u,{w},{h},{f},{n}}}," for k, w, h, f, n in maps], 4)
    (path or OUT / "hudart.h").write_text("\n".join(lines) + "\n")
    return len(sprites), len(maps), len(points) // 2


def write_settings():
    """settings.h and settings_ui.h from data/dropin-settings.json, which BRRFIX.INI must match."""
    try:
        total, read, rows = dropin_settings.write(SETTINGS, OUT, (SOURCE / "BRRFIX.INI").read_text(),
                                                  (LAUNCHER_SOURCE / "resource.h").read_text())
    except dropin_settings.SettingsError as error:
        raise BuildError(str(error))
    print(f"  {total} settings in {rel(SETTINGS)}: {read} read from its table by PATCH.DLL, {rows} "
          f"launcher rows; {rel(SOURCE / 'BRRFIX.INI')} lists each with its default")


def png_indexed(path):
    """An 8-bit palette PNG, not interlaced: (width, height, palette bytes, rows of pixels)."""
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise BuildError(f"{rel(path)} isn't a PNG")
    pos, header, palette, idat = 8, None, b"", []
    while pos + 8 <= len(data):
        size, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + size]
        pos += 12 + size
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = body
        elif kind == b"IDAT":
            idat.append(body)
        elif kind == b"IEND":
            break
    if not header or header[2] != 8 or header[3] != 3 or header[6] != 0:
        raise BuildError(f"{rel(path)} must be an 8-bit palette PNG, not interlaced")
    width, height = header[0], header[1]
    raw = zlib.decompress(b"".join(idat))
    rows, prior = [], bytearray(width)
    for y in range(height):
        line = raw[y * (width + 1):(y + 1) * (width + 1)]
        kind, row = line[0], bytearray(line[1:])
        for x in range(width):
            a = row[x - 1] if x else 0
            b = prior[x]
            c = prior[x - 1] if x else 0
            if kind == 1:
                row[x] = (row[x] + a) & 255
            elif kind == 2:
                row[x] = (row[x] + b) & 255
            elif kind == 3:
                row[x] = (row[x] + (a + b) // 2) & 255
            elif kind == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                row[x] = (row[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(row))
        prior = row
    return width, height, palette, rows


def write_splash():
    """splashw.h: the widescreen splash's pixels, and its palette in the game's 6 bits a channel
    (the DLL shows it only when the game's BRS2.RAW palette is the same)."""
    width, height, palette, rows = png_indexed(SPLASH_WIDE)
    # 320x180 at square pixels (2026-11-24), or 200 rows at the menus' own pixel shape, as wide
    # as the widest screen it should fill (the director's 4:3 version, 2026-11-27: 480x200)
    if not ((width, height) == (320, 180) or (height == 200 and 320 < width <= 640 and width % 2 == 0)) \
            or len(palette) != 768:
        raise BuildError(f"{rel(SPLASH_WIDE)} must be 320x180, or 200 rows and an even width from 322 to 640, "
                         "with a 256-colour palette (BRS2.RAW's)")
    def table(values):
        return "\n".join("    " + " ".join(f"{v}," for v in values[i:i + 24]) for i in range(0, len(values), 24))
    pixels = b"".join(rows)
    (OUT / "splashw.h").write_text(
        f"/* Generated by python3 brr.py dropin-build from {rel(SPLASH_WIDE)}: the\n"
        " * widescreen version of the start-up splash (BRS2.RAW) made for Big Red Launcher, and its\n"
        " * palette (6 bits a channel). render.c only. */\n"
        f"#define SPLASH_WIDE_W {width}\n#define SPLASH_WIDE_H {height}\n"
        "static const unsigned char splash_wide_palette[768] = {\n" + table([v >> 2 for v in palette]) + "\n};\n"
        f"static const unsigned char splash_wide[{width * height}] = {{\n" + table(pixels) + "\n};\n")


def watcom_bin():
    """Open Watcom's programs: Linux, or macOS ARM or Intel (all in the release snapshot; on the
    director's Mac, armo64/ is replaced by a build from source).
    Chosen by this machine, not by what's there: a copied tools/ folder can hold another's."""
    if platform.system() == "Darwin":
        names = ("armo64", "bino64") if platform.machine() == "arm64" else ("bino64",)
    else:
        names = ("binl64",)
    for name in names:
        if (WATCOM / name / "wcc386").exists():
            return WATCOM / name
    return WATCOM / names[0]


def watcom_env():
    if not (watcom_bin() / "wcc386").exists():
        raise BuildError(f"Open Watcom isn't in {rel(WATCOM)}: unpack ow-snapshot.tar.xz from "
                         f"{WATCOM_RELEASE} there (SHA-256 in docs/KNOWLEDGE.md, Tools)")
    return dict(os.environ, WATCOM=str(WATCOM), INCLUDE=f"{WATCOM / 'h'}:{WATCOM / 'h' / 'nt'}",
                PATH=f"{watcom_bin()}:{os.environ.get('PATH', '')}")


def run_tool(command, env, what, cwd=None):
    result = subprocess.run(command, capture_output=True, text=True, env=env, cwd=cwd)
    output = (result.stdout + result.stderr).strip()
    if result.returncode != 0:
        raise BuildError(f"{what} failed:\n" + output[-4000:])


def fetch_pinned(folder, name, url, digest):
    """A pinned third-party file: downloaded if missing, every byte checked."""
    path = THIRD_PARTY / folder / name
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=60) as response:
            path.write_bytes(response.read())
        print(f"  downloaded {rel(path)}")
    if sha256(path.read_bytes()) != digest:
        raise BuildError(f"{rel(path)} doesn't match its pinned SHA-256 ({sha256(path.read_bytes())}); "
                         "delete it to download it again")
    return path


def fetch_decoders():
    """Download the pinned decoders if missing, and check every byte."""
    return [fetch_pinned(*decoder).parent for decoder in DECODERS]


# padmaps.h's inputs, in its order; each a byte: 0 none, 1-32 button n-1, 0x40 | mask the hat
# (SDL's h0.mask: 1 up, 2 right, 4 down, 8 left), 0x80 | axis << 2 | 1 its positive half, | 2
# its negative half (whole axes, "a5", count as their positive half)
PAD_INPUTS = ["a", "b", "back", "start", "lefttrigger", "righttrigger", "leftshoulder", "rightshoulder",
              "dpup", "dpdown", "dpleft", "dpright"]


def pad_input(value):
    match = re.fullmatch(r"b(\d+)", value)
    if match and int(match[1]) < 32:
        return int(match[1]) + 1
    match = re.fullmatch(r"h0\.(\d+)", value)
    if match and 0 < int(match[1]) < 16:
        return 0x40 | int(match[1])
    match = re.fullmatch(r"([+-]?)a(\d+)~?", value)
    if match and int(match[2]) < 8:
        return 0x80 | int(match[2]) << 2 | (2 if match[1] == "-" else 1)
    return 0


def write_padmaps():
    """padmaps.h: the Windows entries of SDL's controller database whose GUID is a USB (03) or
    Bluetooth (05) device's vendor and product, which joyGetDevCaps gives as wMid and wPid. One
    entry per pair: USB before Bluetooth, else the later line, as SDL lets a later mapping
    replace an earlier one."""
    path = fetch_pinned(*CONTROLLER_DB)
    found = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("#") or "platform:Windows" not in line:
            continue
        fields = line.split(",")
        guid = re.fullmatch(r"0([35])000000([0-9a-f]{2})([0-9a-f]{2})0000([0-9a-f]{2})([0-9a-f]{2})000000000000",
                            fields[0])
        if not guid:
            continue
        bus, key = guid[1], (int(guid[3] + guid[2], 16), int(guid[5] + guid[4], 16))
        if key in found and found[key][0] == "3" and bus == "5":
            continue
        mapping = dict(f.split(":", 1) for f in fields[2:] if ":" in f)
        inputs = [pad_input(mapping.get(name, "")) for name in PAD_INPUTS]
        name = re.sub(r"[^ -~]", "?", fields[1]).replace("\\", "/").replace('"', "'")[:40]
        found[key] = (bus, name, inputs)
    entries = sorted(found.items())
    rows = [f'    {{0x{v:04X}, 0x{p:04X}, "{name}", {{{", ".join(str(i) for i in inputs)}}}}},'
            for (v, p), (_, name, inputs) in entries]
    (OUT / "padmaps.h").write_text(
        f"/* Generated by python3 brr.py dropin-build from SDL's controller database ({CONTROLLER_DB[2]}):\n"
        " * the Windows pads by USB vendor and product, sorted, and each input as a byte: 0 none, 1-32\n"
        " * button n-1, 0x40 | the hat's SDL mask, 0x80 | axis << 2 | 1 positive or 2 negative half.\n"
        " * The inputs: " + ", ".join(PAD_INPUTS) + ". controller.c only. */\n"
        f"#define PADMAP_COUNT {len(rows)}\n"
        "static const struct padmap { unsigned short vendor, product; const char *name;\n"
        f"                              unsigned char in[{len(PAD_INPUTS)}]; }} padmaps[PADMAP_COUNT] = {{\n"
        + "\n".join(rows) + "\n};\n")
    return len(rows)


def compile_dll(dll):
    env = watcom_env()
    # The decoders' folders relative to the repository, as the compiler runs there: their
    # assert messages record each file's path as it was found, which would otherwise put the
    # builder's own folder (user name included) into PATCH.DLL
    includes = [f"-i={folder.relative_to(ROOT).as_posix()}" for folder in fetch_decoders()]
    objects = OUT / "obj"
    objects.mkdir(exist_ok=True)
    files = []
    for name in C_FILES:
        obj = objects / (name.rsplit(".", 1)[0] + ".obj")
        flags = [f for f in CFLAGS if f not in ("-w4", "-we")] + ["-w0"] if name in QUIET_FILES else CFLAGS
        run_tool([str(watcom_bin() / "wcc386"), *flags, f"-i={OUT}", f"-i={SOURCE}", *includes,
                  f"-fo={obj}", str(SOURCE / name)], env, f"compiling {name}", cwd=ROOT)
        files.append(obj)
    for path in [SOURCE / name for name in ASM_FILES] + [OUT / "trampolines.asm"]:
        obj = objects / (path.stem + ".obj")
        run_tool([str(watcom_bin() / "wasm"), "-q", "-4", f"-i={SOURCE}", f"-fo={obj}", str(path)],
                 env, f"assembling {path.name}")
        files.append(obj)
    res = compile_resource(SOURCE / "patch.rc", objects / "patch.res", env)
    script = OUT / "patch.lnk"
    script.write_text("\n".join([
        "system nt_dll initinstance terminstance",
        f"name '{dll}'",
        f"option quiet, caseexact, statics, map='{OUT / 'PATCH.map'}'",
        "option osversion=4.0",
        "runtime windows=4.0",
        f"option resource='{res}'",
        "library winmm.lib",
        *[f"file '{f}'" for f in files],
        *[f"export '{name}'.{ordinal}='{symbol}'" for ordinal, name, symbol in EXPORTS],
    ]) + "\n")
    run_tool([str(watcom_bin() / "wlink"), f"@{script}"], env, "linking")


def compile_resource(rc, res, env):
    """A .rc file (a DLL's version information) compiled with Open Watcom's wrc."""
    run_tool([str(watcom_bin() / "wrc"), "-q", "-r", "-bt=nt", f"-i={SOURCE}", f"-i={WATCOM / 'h' / 'nt'}",
              f"-i={WATCOM / 'h'}", str(rc), f"-fo={res}"], env, f"compiling {rc.name}")
    return res


LAUNCHER_SOURCE = ROOT / "src" / "launcher"
LAUNCHER = "Big Red Racing.exe"
BRRPATCH_SOURCE = ROOT / "src" / "brrpatch"
LAUNCHER_FILES = [LAUNCHER_SOURCE / "launcher.c", LAUNCHER_SOURCE / "winfix.c", LAUNCHER_SOURCE / "winfile.c",
                  LAUNCHER_SOURCE / "gamecheck.c", SOURCE / "sha256.c", SOURCE / "tracks.c",
                  BRRPATCH_SOURCE / "brrpatch.c"]
# headers forced into a source file: the file patchers get Windows' file functions (winfile.h)
LAUNCHER_FORCED = {"brrpatch.c": LAUNCHER_SOURCE / "winfile.h", "winfix.c": LAUNCHER_SOURCE / "winfile.h"}
LAUNCHER_DLLS = SYSTEM_DLLS | {"shell32.dll", "comctl32.dll"}
HELP_SOURCE = LAUNCHER_SOURCE / "HELP.md"
HELP_FILE = "Big Red Launcher Help.txt"
RT_ICON, RT_GROUP_ICON = 3, 14


def resources(pe, wanted):
    """{name or id: data} for one resource type, first language of each."""
    rva, size = pe.dirs[2]
    if not size:
        return {}
    base = pe.offset(rva)

    def entries(at):
        named, ids = struct.unpack_from("<12xHH", pe.data, at)
        return [struct.unpack_from("<II", pe.data, at + 16 + 8 * i) for i in range(named + ids)]

    found = {}
    for kind, below in entries(base):
        if kind != wanted:
            continue
        for name, langs in entries(base + (below & 0x7FFFFFFF)):
            _, leaf = entries(base + (langs & 0x7FFFFFFF))[0]
            data_rva, data_size = struct.unpack_from("<II", pe.data, base + leaf)
            start = pe.offset(data_rva)
            found[name] = pe.data[start:start + data_size]
    return found


def extract_icon(exe, path):
    """The game's own icon (its first icon group) from WINRACE.EXE, as an .ico file
    (the director confirmed it may be used, 2026-11-09)."""
    pe = PE(exe)
    groups = resources(pe, RT_GROUP_ICON)
    icons = resources(pe, RT_ICON)
    if not groups:
        raise BuildError("WINRACE.EXE has no icon")
    group = next(iter(groups.values()))
    count = struct.unpack_from("<H", group, 4)[0]
    entries, images = [], []
    for i in range(count):
        fields = struct.unpack_from("<BBBBHHIH", group, 6 + 14 * i)
        images.append(icons[fields[7]])
        entries.append(fields[:7])
    out = struct.pack("<HHH", 0, 1, count)
    offset = 6 + 16 * count
    for fields, image in zip(entries, images):
        out += struct.pack("<BBBBHHII", *fields[:6], len(image), offset)
        offset += len(image)
    path.write_bytes(out + b"".join(images))
    return count


def inline_text(text):
    text = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", r"\1 (\2)", text)
    text = re.sub(r"\*\*([^*]+)\*\*", r"\1", text)
    text = re.sub(r"(?<![\w*])\*([^*]+)\*(?![\w*])", r"\1", text)
    return text.replace("`", "")


def markdown_to_text(markdown, width=78):
    """Plain text for Notepad from our simple Markdown: headings underlined, paragraphs and
    list items wrapped, code blocks indented, links written out."""
    out, paragraph, indent, code = [], [], "", False

    def flush():
        nonlocal paragraph, indent
        if paragraph:
            first, rest = (indent, " " * len(indent)) if indent else ("", "")
            out.extend(textwrap.wrap(inline_text(" ".join(paragraph)), width, initial_indent=first,
                                     subsequent_indent=rest, break_on_hyphens=False))
        paragraph, indent = [], ""

    for line in markdown.splitlines():
        stripped = line.strip()
        if stripped.startswith("```"):
            flush()
            code = not code
            continue
        if code:
            out.append("    " + line)
            continue
        heading = re.match(r"(#{1,3}) (.*)", stripped)
        item = re.match(r"([-*]|\d+\.) (.*)", stripped)
        if not stripped:
            flush()
            if out and out[-1]:
                out.append("")
        elif heading:
            flush()
            title = inline_text(heading.group(2))
            out.append(title)
            if len(heading.group(1)) < 3:
                out.append(("=" if len(heading.group(1)) == 1 else "-") * len(title))
        elif item and not line.startswith("  "):
            flush()
            indent = ("- " if item.group(1) in "-*" else item.group(1) + " ")
            paragraph = [item.group(2)]
        elif item:
            flush()
            indent = "  " + ("- " if item.group(1) in "-*" else item.group(1) + " ")
            paragraph = [item.group(2)]
        else:
            paragraph.append(stripped)
    flush()
    return "\n".join(out).strip() + "\n"


def write_help(path):
    text = markdown_to_text(HELP_SOURCE.read_text().replace("@VERSION@", launcher_version()))
    path.write_bytes(text.replace("\n", "\r\n").encode("ascii"))


def launcher_version():
    return re.search(r'BRRFIX_VERSION "([^"]+)"', (SOURCE / "version.h").read_text()).group(1)


# The game's files that the DOS patch (BRRPATCH and the launcher's button) or launchers before
# 2026-11-15 change in place, keeping the original as NAME.ORI: the game-files check accepts
# them so (Install Game Files.ps1's $DosPatched, plus WINRACE.EXE)
GAME_FILES_ORI = {"RACING.EXE", "CITY4.LEV", "INGAME.WAP", "TEAMS.TEA", "WINRACE.EXE"}


def write_game_files(path):
    """gamefiles.h, the launcher's list of the v2.25 game's files (gamecheck.c): each one's name
    in the Game folder, size and SHA-256 (data/game-manifest.json's game tree), and how the check
    treats it: the 1996 installer's own (origin "installer") only need to be there. The digests
    are text (hexadecimal), as checksum lists usually are: as raw bytes they made 28 KB of
    random-looking data, which antivirus heuristics read as an encrypted payload."""
    game = json.loads(MANIFEST.read_text())["game"]
    lines = ["/* Generated by dropin-build from data/game-manifest.json: the v2.25 game's files, each",
             " * with its size and SHA-256, for the launcher's check of the Game folder (gamecheck.c) */",
             "#include <stdint.h>",
             f"#define GAME_FILE_COUNT {len(game)}",
             "#define GF_INSTALLER 1  /* the 1996 installer's own: only needs to be there */",
             "#define GF_ORI 2        /* changed by the DOS patch or an earlier launcher: fine if its .ORI is the original */",
             "static const struct game_file {",
             "    const char *name;",
             "    uint32_t size;",
             "    const char *sha256;  /* 64 hexadecimal digits, lower case */",
             "    unsigned char flags;",
             "} game_files[] = {"]
    for name, entry in sorted(game.items()):
        if not re.fullmatch(r"[A-Za-z0-9_./ -]+", name):
            raise BuildError(f"data/game-manifest.json: can't list {name!r}")
        digest = entry["sha256"].lower()
        if not re.fullmatch(r"[0-9a-f]{64}", digest):
            raise BuildError(f"data/game-manifest.json: {name}'s SHA-256 isn't 64 hexadecimal digits")
        flags = [flag for flag, on in (("GF_INSTALLER", entry["origin"] == "installer"),
                                       ("GF_ORI", name.upper() in GAME_FILES_ORI)) if on] or ["0"]
        lines.append(f'    {{"{name.replace("/", chr(92) * 2)}", {entry["size"]}u, "{digest}", {" | ".join(flags)}}},')
    lines.append("};")
    path.write_text("\n".join(lines) + "\n")
    return len(game)


def build_launcher(manifest):
    import brrpatch_build  # it imports this module
    env = watcom_env()
    objects = OUT / "obj" / "launcher"
    objects.mkdir(parents=True, exist_ok=True)
    dos = brrpatch_build.write_data()
    print(f"  the DOS patch for the launcher's button: {dos['ops']} steps, {dos['literals']:,} bytes of ours")
    data = (GAME / "WINRACE.EXE").read_bytes()
    (OUT / "game.h").write_text(
        "/* Generated by dropin-build from data/game-manifest.json: the v2.25 WINRACE.EXE as\n"
        " * installed, with its section headers corrected in place (launchers before 2026-11-15),\n"
        " * and as WINRACEP.EXE (headers corrected, timer.dll imported as PATCH.DLL, and with\n"
        " * cnc-ddraw DDRAW.dll as CNCDD.DLL; WINRACEP_PLAIN without) */\n"
        f'#define GAME_EXE_SHA256 "{manifest["sha256"]}"\n#define GAME_EXE_SIZE {manifest["size"]}u\n'
        f'#define GAME_EXE_CORRECTED_SHA256 "{corrected_sha256()}"\n'
        f'#define WINRACEP_SHA256 "{winracep_sha256()}"\n'
        f'#define WINRACEP_PLAIN_SHA256 "{winracep_sha256(False)}"\n'
        f'#define CNC_DDRAW_DLL "{CNC_DDRAW_DLL}"\n'
        f"#define WINRACEP_TIMER_OFFSET 0x{import_offset(data, TIMER_IMPORT[0]):X}u  /* \"timer.dll\" */\n"
        f"#define WINRACEP_DDRAW_OFFSET 0x{import_offset(data, DDRAW_IMPORT[0]):X}u  /* \"DDRAW.dll\" */\n")
    extract_icon((GAME / "WINRACE.EXE").read_bytes(), OUT / "launcher.ico")
    print(f"  the game's files for the launcher's check: {write_game_files(OUT / 'gamefiles.h')}")
    write_help(OUT / HELP_FILE)
    files = []
    for source in LAUNCHER_FILES:
        obj = objects / (source.stem + ".obj")
        forced = [f"-fi={LAUNCHER_FORCED[source.name]}"] if source.name in LAUNCHER_FORCED else []
        run_tool([str(watcom_bin() / "wcc386"), *[f for f in CFLAGS if f != "-bd"], *forced,
                  f"-i={OUT}", f"-i={SOURCE}", f"-i={LAUNCHER_SOURCE}", f"-i={BRRPATCH_SOURCE}",
                  f"-i={brrpatch_build.OUT}", f"-fo={obj}", str(source)],
                 env, f"compiling {source.name}")
        files.append(obj)
    res = objects / "launcher.res"
    run_tool([str(watcom_bin() / "wrc"), "-q", "-r", "-bt=nt", f"-i={OUT}", f"-i={SOURCE}",
              f"-i={LAUNCHER_SOURCE}", f"-i={WATCOM / 'h' / 'nt'}", f"-i={WATCOM / 'h'}",
              str(LAUNCHER_SOURCE / "launcher.rc"), f"-fo={res}"], dict(env, INCLUDE=f"{OUT}:{env['INCLUDE']}"),
             "compiling launcher.rc")
    exe = OUT / LAUNCHER
    exe.unlink(missing_ok=True)
    script = OUT / "launcher.lnk"
    script.write_text("\n".join([
        "system nt_win",
        f"name '{exe}'",
        f"option quiet, caseexact, map='{objects / 'launcher.map'}'",
        "option osversion=4.0",
        "runtime windows=4.0",
        f"option resource='{res}'",
        "library shell32.lib",
        "library comctl32.lib",
        *[f"file '{f}'" for f in files],
    ]) + "\n")
    run_tool([str(watcom_bin() / "wlink"), f"@{script}"], env, "linking the launcher")
    pe = PE(exe.read_bytes())
    extra = [name for name in pe.imports() if name.lower() not in LAUNCHER_DLLS]
    if extra:
        raise BuildError(f"the launcher imports non-system DLLs: {', '.join(extra)}")
    machine, os_version, subsystem, sub_version = pe.header()
    if machine != 0x14C or os_version != (4, 0) or sub_version != (4, 0) or subsystem != 2:
        raise BuildError(f"the launcher's PE header isn't marked for Windows 4.0: {os_version} {sub_version}")
    count = check_windows95(LAUNCHER, pe)
    print(f"  built {rel(exe)} ({exe.stat().st_size:,} bytes): imports {', '.join(pe.imports())} "
          f"({count} functions, all in Windows 95); PE headers 4.0")
    tidy_headers(exe)


def tidy_headers(path):
    """pe_tidy: the usual section names and header fields, after the checks above."""
    print(f"  {path.name}'s headers tidied: {'; '.join(pe_tidy.tidy(path))}")


def check_windows95(name, pe):
    """Every function a program imports statically must be in Windows 95: data/win95-api.json,
    the list dropin-compat checks against. Returns how many there are."""
    reference = {dll: set(names) for dll, names in json.loads(WIN95_API.read_text())["windows95"].items()}
    imported = pe.imported_functions()
    missing = [f"{dll}: {function}" for dll, functions in imported.items() for function in functions
               if function not in reference.get(dll.upper(), set())]
    if missing:
        raise BuildError(f"{name} imports functions Windows 95 doesn't have ({', '.join(missing)}). Look "
                         f"newer ones up at run time with GetProcAddress; if it's a Windows 95 function, add "
                         f"it to {rel(WIN95_API)}")
    return sum(len(functions) for functions in imported.values())


def mingw():
    """(the command that runs MinGW-w64's i686 GCC, its version), or None: from PATH (Homebrew's
    mingw-w64 on a Mac, a Linux distribution's package), or else inside the brr-dev distrobox."""
    found = shutil.which(NT_COMPILER)
    if found:
        result = subprocess.run([found, "-dumpfullversion"], capture_output=True, text=True)
        return [found], result.stdout.strip()
    try:
        from common import box_exists, in_box
    except ImportError:  # the public repository has no distrobox of its own
        return None
    if not shutil.which("distrobox") or not box_exists():
        return None
    result = subprocess.run(in_box(["sh", "-c", f"command -v {NT_COMPILER} >/dev/null && {NT_COMPILER} -dumpfullversion"]),
                            capture_output=True, text=True)
    if result.returncode != 0 or not result.stdout.strip():
        return None
    return in_box([NT_COMPILER]), result.stdout.strip().splitlines()[-1]


def build_nt():
    """PATCHNT.DLL from src/dropin/nt/ with MinGW-w64 GCC, checked."""
    dll = OUT / NT_DLL
    dll.unlink(missing_ok=True)
    compiler = mingw()
    if not compiler:
        raise BuildError(f"{NT_DLL} needs MinGW-w64's i686 GCC ({NT_COMPILER}), which isn't on PATH or in the "
                         "brr-dev distrobox: install it (Fedora: sudo dnf install mingw32-gcc; Debian and Ubuntu: "
                         "gcc-mingw-w64-i686; macOS: brew install mingw-w64), or build without it: dropin-build --no-nt")
    command, version = compiler
    link_map = OUT / "PATCHNT.map"
    result = subprocess.run([*command, *NT_CFLAGS, *NT_LDFLAGS, f"-Wl,-Map,{link_map}", f"-I{NT_SOURCE}", "-o", str(dll),
                             *[str(NT_SOURCE / name) for name in NT_FILES], *NT_LIBRARIES],
                            capture_output=True, text=True, cwd=ROOT)
    if result.returncode != 0 or not dll.exists():
        raise BuildError(f"building {NT_DLL} failed:\n" + (result.stdout + result.stderr).strip()[-4000:])
    pe = PE(dll.read_bytes())
    machine, os_version, subsystem, sub_version = pe.header()
    if machine != 0x14C:
        raise BuildError(f"{NT_DLL} isn't for i386 (machine 0x{machine:X})")
    extra = [name for name in pe.imports() if name.lower() not in SYSTEM_DLLS]
    if extra:
        raise BuildError(f"{NT_DLL} imports DLLs that aren't Windows system DLLs: {', '.join(extra)}")
    exports = sorted(name for _ordinal, name in pe.exports())
    if exports != NT_EXPORTS:
        raise BuildError(f"{NT_DLL}'s exports are {exports}, not {NT_EXPORTS}")
    # which of libgcc's routines went in (THIRD-PARTY.txt names libgcc only if any did)
    pieces = sorted(set(re.findall(r"libgcc\.a\((\w+)\.o\)", link_map.read_text(errors="replace"))))
    functions = sum(len(names) for names in pe.imported_functions().values())
    print(f"  built {rel(dll)} ({dll.stat().st_size:,} bytes) with MinGW-w64 GCC {version}: PE i386, OS version "
          f"{os_version[0]}.{os_version[1]}, subsystem {subsystem} version {sub_version[0]}.{sub_version[1]}; imports "
          f"{', '.join(pe.imports())} ({functions} functions); exports {', '.join(exports)}; libgcc routines "
          f"linked in: {', '.join(pieces) if pieces else 'none'}")


def build(nt=True):
    manifest = json.loads(MANIFEST.read_text())["game"]["WINRACE.EXE"]
    exe_path = GAME / "WINRACE.EXE"
    if not exe_path.exists():
        raise BuildError("work/game/WINRACE.EXE is missing: run python3 brr.py prepare")
    data = exe_path.read_bytes()
    if sha256(data) != manifest["sha256"]:
        raise BuildError("work/game/WINRACE.EXE isn't the v2.25 file in data/game-manifest.json")
    OUT.mkdir(parents=True, exist_ok=True)
    if (ROOT / "symbols" / "WINRACE.EXE.csv").exists():  # not in the public repository
        import game_symbols
        with contextlib.redirect_stdout(io.StringIO()) as report:
            failed = game_symbols.main(["--check"])
        if failed:
            raise BuildError("the game's names: " + report.getvalue().strip())
    doc = check_sites(PE(data))
    print(f"  WINRACE.EXE v2.25 checked; {len(doc['sites'])} patch sites and "
          f"{len(doc['protected'])} protected functions match")
    write_header(doc, manifest["sha256"], manifest["size"])
    write_settings()
    sprites, maps, points = hud_art_header()
    print(f"  hudart.h: the new HUD art, {sprites} sprites and {maps} maps ({points} points)")
    write_splash()
    pads = write_padmaps()
    print(f"  padmaps.h: {pads} pads from SDL's controller database")
    dll = OUT / "PATCH.DLL"
    dll.unlink(missing_ok=True)
    (OUT / "TIMER.DLL").unlink(missing_ok=True)  # the DLL's name before 2026-11-15
    compile_dll(dll)
    # Windows line endings, so Notepad on Windows 95/98 shows it properly
    text = (SOURCE / "BRRFIX.INI").read_text().replace("\r\n", "\n")
    (OUT / "BRRFIX.INI").write_bytes(text.replace("\n", "\r\n").encode("ascii"))
    text = (SOURCE / "ddraw.ini").read_text().replace("\r\n", "\n")
    (OUT / "ddraw.ini").write_bytes(text.replace("\n", "\r\n").encode("ascii"))
    check_dll(dll)
    tidy_headers(dll)
    if nt:
        build_nt()
    else:
        (OUT / NT_DLL).unlink(missing_ok=True)
        print(f"  {NT_DLL} left out (--no-nt): PATCH.DLL composes the Modern renderer's pictures on the game's thread")
    build_dplay()
    build_launcher(manifest)
    print(f"  built {rel(dll)} ({dll.stat().st_size:,} bytes) with Open Watcom, "
          f"and {rel(OUT / 'BRRFIX.INI')}")


def build_dplay():
    """DPLAY.DLL: our stand-in for DirectX 3's DirectPlay (Windows 10 and 11 have none), which
    WINRACE.EXE imports by ordinal: 1 DirectPlayCreate, 2 DirectPlayEnumerate."""
    env = watcom_env()
    obj = OUT / "obj" / "dplay.obj"
    obj.parent.mkdir(exist_ok=True)
    run_tool([str(watcom_bin() / "wcc386"), *CFLAGS, f"-fo={obj}", str(SOURCE / "dplay.c")], env,
             "compiling dplay.c")
    dll = OUT / "DPLAY.DLL"
    dll.unlink(missing_ok=True)
    res = compile_resource(SOURCE / "dplay.rc", OUT / "obj" / "dplay.res", env)
    script = OUT / "dplay.lnk"
    script.write_text("\n".join([
        "system nt_dll initinstance terminstance",
        f"name '{dll}'",
        f"option quiet, caseexact, map='{OUT / 'DPLAY.map'}'",
        "option osversion=4.0",
        "runtime windows=4.0",
        f"option resource='{res}'",
        f"file '{obj}'",
        "export 'DirectPlayCreate'.1='_DirectPlayCreate@12'",
        "export 'DirectPlayEnumerate'.2='_DirectPlayEnumerate@8'",
    ]) + "\n")
    run_tool([str(watcom_bin() / "wlink"), f"@{script}"], env, "linking DPLAY.DLL")
    pe = PE(dll.read_bytes())
    if pe.exports() != [(1, "DirectPlayCreate"), (2, "DirectPlayEnumerate")]:
        raise BuildError(f"DPLAY.DLL's exports aren't ordinals 1 and 2: {pe.exports()}")
    extra = [name for name in pe.imports() if name.lower() not in SYSTEM_DLLS]
    if extra:
        raise BuildError(f"DPLAY.DLL imports non-system DLLs: {', '.join(extra)}")
    print(f"  built {rel(dll)} ({dll.stat().st_size:,} bytes): exports 1:DirectPlayCreate, "
          f"2:DirectPlayEnumerate; imports {', '.join(pe.imports())}")
    tidy_headers(dll)


def check_dll(dll):
    ours = PE(dll.read_bytes())
    original = PE((GAME / "TIMER.DLL").read_bytes())
    timer = [name for _ordinal, name in ours.exports() if name != NO_OP_EXPORT[1]]
    if NO_OP_EXPORT[:2] not in ours.exports() or timer != [name for _ordinal, name in original.exports()]:
        raise BuildError(f"exports aren't {NO_OP_EXPORT[1]} then the original TIMER.DLL's: {ours.exports()} vs "
                         f"{original.exports()}")
    if b"timer.dll\0" not in (GAME / "WINRACE.EXE").read_bytes() or any(
            name.startswith("#") for name in PE((GAME / "WINRACE.EXE").read_bytes()).imported_functions()["timer.dll"]):
        raise BuildError("WINRACE.EXE doesn't import timer.dll's functions by name, so their ordinals matter")
    extra = [name for name in ours.imports() if name.lower() not in SYSTEM_DLLS]
    if extra:
        raise BuildError(f"the DLL imports non-system DLLs: {', '.join(extra)}")
    count = check_windows95("PATCH.DLL", ours)
    machine, os_version, subsystem, sub_version = ours.header()
    if machine != 0x14C or os_version != (4, 0) or sub_version != (4, 0) or subsystem != 2:
        raise BuildError(f"PE header not marked for Windows 4.0: machine 0x{machine:X}, OS version "
                         f"{os_version}, subsystem {subsystem} version {sub_version}")
    print(f"  exports: {NO_OP_EXPORT[1]}, then the original's by name (the game imports them by name): "
          f"{', '.join(f'{o}:{n}' for o, n in ours.exports())}")
    print(f"  imports only system DLLs: {', '.join(ours.imports())} ({count} functions, all in Windows 95)")
    print("  PE headers: i386, OS version 4.0, Windows GUI subsystem 4.0")


def main(args):
    if args and args[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    unknown = [arg for arg in args if arg != "--no-nt"]
    if unknown:
        print(f"dropin-build: unknown option {unknown[0]} (see --help)")
        return 1
    try:
        build(nt="--no-nt" not in args)
    except (BuildError, FileNotFoundError) as error:
        print(f"dropin-build: FAILED. {error}")
        return 1
    print("dropin-build: PASS")
    return 0
