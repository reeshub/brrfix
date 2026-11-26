"""dropin-package: zip Big Red Launcher for players: our files only.

Writes work/release/big-red-launcher-<version>.zip containing our PATCH.DLL, PATCHNT.DLL (the
Modern renderer's companion for the Windows NT family), DPLAY.DLL (the stand-in for DirectX 3's
DirectPlay), the launcher (Big Red Racing.exe) and its help
file (Big Red Launcher Help.txt), all from work/build/dropin/ - run dropin-build first;
BRRFIX.INI and ddraw.ini (defaults, with comments), "Install Game Files.bat" (the players' installer for
the game and its music, made by setup-build), README.txt, THIRD-PARTY.txt, LICENSE.txt (the
GNU GPL, version 3, from LICENSE) and cnc-ddraw (its ddraw.dll, renamed CNCDD.DLL, which the launcher's
WINRACEP.EXE imports by that name, and the three shaders our presets use),
taken from its pinned official release zip, checked by SHA-256 (downloaded into
tools/cnc-ddraw/ if missing), with its licence. THIRD-PARTY.txt (also written to the
repository root) lists every third-party part with its version, source and licence. Text files get Windows line endings. Every file is checked against the game
manifests (data/game-manifest.json): any file whose SHA-256 matches a game file is
refused. Prints the zip's contents. It doesn't publish anything.
Example:
    python3 brr.py dropin-package
"""

import hashlib
import io
import json
import re
import time
import urllib.request
import zipfile

from common import DATA, ROOT, WORK
import setup_build
from dropin_build import CNC_DDRAW_DLL
from prepkit import rel

HELP = "zip Big Red Launcher for players (our files only, checked against the game manifest)"

SOURCE = ROOT / "src" / "dropin"
BUILD = WORK / "build" / "dropin"
RELEASE = WORK / "release"
MANIFEST = DATA / "game-manifest.json"
LICENCES = [ROOT / "LICENSE", ROOT / "LICENSE.txt", ROOT / "LICENSE.md"]
THIRD_PARTY = ROOT / "tools" / "third-party"
CNC_DDRAW = {"version": "v7.1.0.0",
             "zip": "https://github.com/FunkyFr3sh/cnc-ddraw/releases/download/v7.1.0.0/cnc-ddraw.zip",
             "zip_sha256": "0b13ab89a64c9918189b1dadd449ef6ed3cb3b7b19cabd96d8adbd95505bb908",
             "licence": "https://raw.githubusercontent.com/FunkyFr3sh/cnc-ddraw/v7.1.0.0/LICENSE",
             "licence_sha256": "a705144535bbfccc05e8310c4f8ab5f0b6f0ec2c9371b76ca5a522cf90e031f5"}
# from the release zip: cnc-ddraw itself, and the shaders our ddraw.ini presets name
CNC_FILES = ["ddraw.dll", "Shaders/nearest-neighbor.glsl", "Shaders/interpolation/lanczos2-sharp.glsl",
             "Shaders/interpolation/catmull-rom-bilinear.glsl"]
def zip_date():
    """Every entry dated the time it was packaged (local time; zip stores no time zone), so
    builds can be told apart by their files' dates (the director, 2026-11-16)."""
    return time.localtime()[:6]


def game_checksums():
    manifest = json.loads(MANIFEST.read_text())
    return {entry["sha256"]: f"{tree}/{name}" for tree, files in manifest.items()
            for name, entry in files.items()}


def crlf(text):
    return text.replace("\r\n", "\n").replace("\n", "\r\n").encode("utf-8")


def fetch(url, path, digest):
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=120) as response:
            path.write_bytes(response.read())
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise SystemExit(f"dropin-package: {rel(path)} doesn't match its pinned SHA-256; delete it to download again")
    return data


def cnc_ddraw_files():
    release = fetch(CNC_DDRAW["zip"], ROOT / "tools" / "cnc-ddraw" / "cnc-ddraw.zip", CNC_DDRAW["zip_sha256"])
    licence = fetch(CNC_DDRAW["licence"], ROOT / "tools" / "cnc-ddraw" / f"LICENSE-{CNC_DDRAW['version']}",
                    CNC_DDRAW["licence_sha256"])
    with zipfile.ZipFile(io.BytesIO(release)) as archive:
        names = {n.replace("\\", "/"): n for n in archive.namelist()}
        files = {name: archive.read(names[name]) for name in CNC_FILES}
    return files, licence.decode("utf-8")


def licence_block(text, start_marker):
    """The licence text at the end of a single-file library (from start_marker)."""
    i = text.find(start_marker)
    return text[i:].strip().strip("*/").strip() if i >= 0 else "(see the source file)"


def libgcc_pieces():
    """The libgcc routines linked into PATCHNT.DLL, from its link map (dropin-build): usually none,
    as it's built without a C runtime."""
    link_map = BUILD / "PATCHNT.map"
    if not link_map.exists():
        return []
    return sorted(set(re.findall(r"libgcc\.a\((\w+)\.o\)", link_map.read_text(errors="replace"))))


def third_party_text(cnc_licence, shaders):
    from dropin_build import DECODERS
    parts = ["Third-party code and sound in Big Red Launcher",
             "==============================================",
             "Everything else in this package is the project's own code: free software under the",
             "GNU General Public License, version 3 or (at your option) any later version",
             "(LICENSE.txt). Each part below is pinned to a release or commit and checked by",
             "SHA-256 when the package is built.", ""]
    parts += ["cnc-ddraw " + CNC_DDRAW["version"] + " (" + CNC_DDRAW_DLL + ", which is its ddraw.dll renamed, "
              "and Shaders\\nearest-neighbor.glsl)",
              "  Source: https://github.com/FunkyFr3sh/cnc-ddraw (official release cnc-ddraw.zip,",
              "  SHA-256 " + CNC_DDRAW["zip_sha256"] + ")", "  Licence:", "",
              cnc_licence.strip(), ""]
    for name, data in shaders.items():
        header = data.decode("latin-1")
        block = header[header.find("/*"):header.find("*/") + 2] if "/*" in header else ""
        parts += [f"{name.replace('/', chr(92))} (from the same cnc-ddraw release)", "  Licence, from the file:", "",
                  block.strip() or "(cnc-ddraw's, above)", ""]
    for folder, filename, url, digest in DECODERS:
        text = (THIRD_PARTY / folder / filename).read_text(errors="replace")
        parts += [f"{filename} ({folder}), compiled into PATCH.DLL", f"  Source: {url}", f"  SHA-256 {digest}",
                  "  Licence, from the file:", "",
                  licence_block(text, "This software is available as a choice of the following licenses")
                  if "This software is available as a choice" in text
                  else licence_block(text, "This software is available under 2 licenses"), ""]
    pieces = libgcc_pieces()
    if pieces:
        parts += [f"Routines from GCC's runtime library, libgcc ({', '.join(pieces)}), linked into PATCHNT.DLL",
                  "  by MinGW-w64 GCC (https://gcc.gnu.org, https://www.mingw-w64.org)",
                  "  Licence: the GNU General Public License, version 3, with the GCC Runtime Library",
                  "  Exception, version 3.1, which allows them in any program GCC compiles:",
                  "  https://www.gnu.org/licenses/gcc-exception-3.1.html", ""]
    parts += ["The menus' joystick click (JOYCLICK.WAV, built into PATCH.DLL, which writes it into the",
              "game's SAMPLES folder): \"UI Click Deep\"",
              "  Sound Effect by SoundShelfStudio from Pixabay",
              "  https://pixabay.com/users/soundshelfstudio-46480698/",
              "  https://pixabay.com/sound-effects/",
              "  Under the Pixabay Content License; converted to the game's own sample format",
              "  (11,025 Hz, 8-bit, mono) and trimmed to the click.", ""]
    parts += ["Downloaded by Install Game Files.bat, only if you choose that music format",
              "(not in this package; each from its own source, checked by SHA-256):",
              f"  {setup_build.FLAC['Label']} for FLAC: {setup_build.FLAC['Url']}",
              "  (Xiph.Org's Windows build; the flac tool is under the GNU GPL, version 2 or",
              "  later, libFLAC under the BSD-3-Clause licence; their COPYING files are in that zip)",
              f"  {setup_build.FFMPEG['Label']} for Ogg Vorbis: {setup_build.FFMPEG['Url']}",
              "  (gyan.dev's essentials build, linked from ffmpeg.org; GNU GPL, version 3)", ""]
    return "\n".join(parts) + "\n"


def main(args):
    if args and args[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    dll = BUILD / "PATCH.DLL"
    if not dll.exists():
        print("dropin-package: build it first: python3 brr.py dropin-build")
        return 1
    if not (BUILD / "PATCHNT.DLL").exists():
        print("dropin-package: PATCHNT.DLL is missing: build it (python3 brr.py dropin-build, without --no-nt)")
        return 1
    version = re.search(r'BRRFIX_VERSION "([^"]+)"', (SOURCE / "version.h").read_text()).group(1)
    winrace = json.loads(MANIFEST.read_text())["game"]["WINRACE.EXE"]["sha256"]
    readme = (SOURCE / "README.txt").read_text().replace("@VERSION@", version)
    readme = readme.replace("@WINRACE_SHA256@", winrace)
    cnc, cnc_licence = cnc_ddraw_files()
    shaders = {name: data for name, data in cnc.items() if name.startswith("Shaders/")}
    third_party = third_party_text(cnc_licence, {k: v for k, v in shaders.items() if "interpolation" in k})
    (ROOT / "THIRD-PARTY.txt").write_text(third_party)
    files = {"Big Red Racing.exe": (BUILD / "Big Red Racing.exe").read_bytes(),
             "Big Red Launcher Help.txt": (BUILD / "Big Red Launcher Help.txt").read_bytes(),
             "PATCH.DLL": dll.read_bytes(),
             "PATCHNT.DLL": (BUILD / "PATCHNT.DLL").read_bytes(),
             "DPLAY.DLL": (BUILD / "DPLAY.DLL").read_bytes(),
             "BRRFIX.INI": crlf((SOURCE / "BRRFIX.INI").read_text()),
             "ddraw.ini": crlf((SOURCE / "ddraw.ini").read_text()),
             CNC_DDRAW_DLL: cnc["ddraw.dll"],
             **shaders,
             setup_build.OUT_NAME: setup_build.make()[0],
             "README.txt": crlf(readme),
             "THIRD-PARTY.txt": crlf(third_party)}
    licence = next((path for path in LICENCES if path.exists()), None)
    if licence:
        files["LICENSE.txt"] = crlf(licence.read_text())
    known = game_checksums()
    refused = [f"{name} matches {known[digest]}" for name, data in files.items()
               if (digest := hashlib.sha256(data).hexdigest()) in known]
    if refused:
        print("dropin-package: REFUSED, game content: " + "; ".join(refused))
        return 1
    RELEASE.mkdir(parents=True, exist_ok=True)
    out = RELEASE / f"big-red-launcher-{version}.zip"
    date = zip_date()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, data in files.items():
            info = zipfile.ZipInfo(name, date)
            info.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(info, data)
    print(f"  {rel(out)} ({out.stat().st_size:,} bytes):")
    for name, data in files.items():
        print(f"    {name:48} {len(data):>9,} bytes  sha256 {hashlib.sha256(data).hexdigest()[:16]}...")
    print(f"  checked against {len(known):,} game files: no matches"
          + ("" if licence else "; no LICENSE yet (the project's licence isn't chosen)"))
    print("dropin-package: PASS")
    return 0
