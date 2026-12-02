#!/usr/bin/env python3
"""BRRPATCH.PY: the DOS patch for Big Red Racing, for players on Linux, macOS or any PC with
Python 3.8 or newer (standard library only). A port of BRRPATCH.EXE (brrpatch.c and main.c
beside this file), doing exactly what it does, with the same data (BRRPATCH.JSN, written by
"python3 brr.py brrpatch-build" from the values in BRRPATCH.EXE's brrdata.h):

  python3 BRRPATCH.PY [folder]      ask about each fix (Y or N), patch RACING.EXE, keeping the
                                    original as RACING.ORI, and correct the broken 3D models in
                                    CITY4.LEV, INGAME.WAP and TEAMS.TEA, keeping them as .ORI
  python3 BRRPATCH.PY /Y [folder]   every fix, without asking
  python3 BRRPATCH.PY /N [folder]   ask and patch (the same as without /N here: only the DOS
                                    program starts the game afterwards)
  python3 BRRPATCH.PY /U [folder]   put the originals back
(-y, -n, -u and -? work too.) The files it writes are byte for byte BRRPATCH.EXE's, and it
recognises, updates and undoes what either of them, or Big Red Launcher's "Patch the DOS
version" button, wrote. File names are matched in any case (racing.exe as RACING.EXE).
"""

import hashlib
import json
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROGRAM = "python3 BRRPATCH.PY"

MISSING, ORIGINAL, PATCHED, OTHER, UNREADABLE, EARLIER = range(6)
CHUNK = 2048


def find_data():
    for path in (HERE / "BRRPATCH.JSN", HERE.parent.parent / "work" / "build" / "brrpatch" / "BRRPATCH.JSN"):
        if path.exists():
            return json.loads(path.read_text())
    print("Can't find BRRPATCH.JSN: it should be beside BRRPATCH.PY.")
    sys.exit(1)


D = find_data()
OPTIONS_DEFAULT = bytes.fromhex(D["options_default"])
TAG_DEFAULT = bytes.fromhex(D["tag_default"])
LITERALS = bytes.fromhex(D["literals"])


class Choices:
    """The fixes the questions ask about (1 on, 0 off), as struct brr_dos_choices."""

    def __init__(self):
        self.stutter = self.camera = self.interpolation = self.retrace = 0
        self.short_catch_up = self.menu_navigation = self.menu_inverted = self.models = 0


# ---- files, in any case ----

def game_path(folder, name):
    """The file called name in folder, whatever the case of its name there; a new file's name
    follows RACING.EXE's case."""
    base = Path(folder) if folder else Path(".")
    exact = base / name
    if exact.exists():
        return str(exact)
    try:
        entries = os.listdir(base)
    except OSError:
        return str(exact)
    for entry in entries:
        if entry.upper() == name.upper():
            return str(base / entry)
    if "racing.exe" in entries:
        return str(base / name.lower())
    return str(exact)


UNREADABLE_FILE = object()  # read()'s answer for a file that's there but can't be read


def read(path):
    """A file's bytes, None if it isn't there, or UNREADABLE_FILE"""
    try:
        with open(path, "rb") as f:
            return f.read()
    except FileNotFoundError:
        return None
    except OSError:
        return UNREADABLE_FILE


dots = 0


def progress(size):
    """A dot for every 64 KB read or written, as BRRPATCH.EXE prints"""
    global dots
    before = dots
    dots += size
    for _ in range(before // 65536, dots // 65536):
        sys.stdout.write(".")
    sys.stdout.flush()


# ---- RACING.EXE ----

def dword(value):
    return int(value).to_bytes(4, "little")


def choice_bytes(c):
    """The options block and the menu's tag for these choices (the defaults with None)"""
    block = bytearray(OPTIONS_DEFAULT)
    if c is None:
        return bytes(block), TAG_DEFAULT.split(b"\0")[0].decode("ascii")
    o = D["option"]
    for name, value in (("fine_angles", c.stutter != 0), ("roll_fix", c.stutter != 0), ("camera", c.camera != 0),
                        ("interpolation", c.interpolation != 0), ("retrace", c.retrace != 0),
                        ("cap", D["cap_default"] if c.short_catch_up else 35),
                        ("menu_pad", c.menu_navigation != 0),
                        ("menu_anim", bool(c.menu_navigation and c.menu_inverted))):
        block[o[name]:o[name] + 4] = dword(value)
    tag = D["tag_prefix"] + "".join(letter for offset, letter in D["tag_letters"]
                                    if int.from_bytes(block[offset:offset + 4], "little"))
    if not c.short_catch_up:
        tag += "35"
    return bytes(block), tag


def with_choices(data, c):
    block, tag = choice_bytes(c)
    out = bytearray(data)
    out[D["options_at"]:D["options_at"] + len(block)] = block
    text = tag.encode("ascii") + b"\0"
    out[D["tag_at"]:D["tag_at"] + len(text)] = text
    return bytes(out)


def write_choices(path, c):
    data = read(path)
    if data is None:
        return False
    try:
        with open(path, "r+b") as f:
            f.write(with_choices(data, c))
        return True
    except OSError:
        return False


def file_state(path):
    data = read(path)
    if data is None:
        return MISSING
    if data is UNREADABLE_FILE:
        return UNREADABLE
    progress(len(data))
    size = len(data)
    if size == D["patched"][0]:  # whatever was chosen
        chosen = bytearray(data)
        chosen[D["options_at"]:D["options_at"] + len(OPTIONS_DEFAULT)] = OPTIONS_DEFAULT
        chosen[D["tag_at"]:D["tag_at"] + len(TAG_DEFAULT)] = TAG_DEFAULT
        if hashlib.sha256(chosen).hexdigest() == D["patched"][1]:
            return PATCHED
        progress(size)  # read again, as BRRPATCH.EXE does
    digest = hashlib.sha256(data).hexdigest()  # as it is: an earlier release may be this size too
    if size == D["original"][0]:
        return ORIGINAL if digest == D["original"][1] else OTHER
    return EARLIER if [size, digest] in D["earlier"] else OTHER


def write_patched(source, target):
    """RACING.NEW from the original RACING.EXE; True when it's exactly the patched file"""
    data = read(source)
    if not data or data is UNREADABLE_FILE:
        return False
    out, at = bytearray(), 0
    for offset, length in D["ops"]:
        if offset < 0:
            out += LITERALS[at:at + length]
            at += length
        else:
            piece = data[offset:offset + length]
            if len(piece) != length:
                return False
            out += piece
    progress(len(out))
    if len(out) != D["patched"][0] or hashlib.sha256(out).hexdigest() != D["patched"][1]:
        return False
    try:
        with open(target, "wb") as f:
            f.write(out)
        return True
    except OSError:
        return False


def remove(path):
    try:
        os.remove(path)
        return True
    except OSError:
        return False


def rename(old, new):
    if os.path.exists(new):  # as DOS and Windows: never over an existing file
        return False
    try:
        os.rename(old, new)
        return True
    except OSError:
        return False


def exe_patch(folder, choices):
    """(0 done, 1 nothing to do, -1 failed; the message)"""
    block, tag = choice_bytes(choices)
    exe, backup, fresh = (game_path(folder, n) for n in ("RACING.EXE", "RACING.ORI", "RACING.NEW"))
    state = file_state(exe)
    if state == MISSING:
        return -1, (f"Can't find RACING.EXE in {folder or 'this folder'}. Run the patch in the game's folder "
                    "(for example C:\\BIGRED), or give the folder.")
    if state == PATCHED and choices is None:
        return 1, "RACING.EXE is already patched."
    if state == PATCHED:
        if not write_choices(exe, choices):
            return -1, "Couldn't change RACING.EXE (is it read-only?). Nothing was changed."
        return 0, f"RACING.EXE was already patched: it now has the fixes you chose ({tag})."
    if state == UNREADABLE:
        return -1, "Couldn't read RACING.EXE. Nothing was changed."
    if state == OTHER:
        return -1, ("This RACING.EXE isn't the one the patch is for: it needs RACING.EXE v2.24 (629,472 bytes), "
                    "from the official v2.25 update. Nothing was changed.")
    kept = file_state(backup)
    if state == EARLIER and kept != ORIGINAL:
        return -1, ("RACING.EXE has an earlier version of this patch, and the original isn't saved as RACING.ORI, "
                    "so it can't be updated. Put the original RACING.EXE back, then try again. Nothing was changed.")
    if kept not in (MISSING, ORIGINAL):
        return -1, ("RACING.ORI is already there, and it isn't the original RACING.EXE. Move or rename it, then try "
                    "again. Nothing was changed.")
    if not write_patched(backup if state == EARLIER else exe, fresh) or \
            (choices is not None and not write_choices(fresh, choices)):
        remove(fresh)
        return -1, ("Couldn't write the patched file (RACING.NEW). Is the disk full or write-protected? The patch "
                    "needs about 650 KB free. Nothing was changed.")
    # RACING.ORI may already hold the original, from an earlier patch and undo
    if not (remove(exe) if kept == ORIGINAL else rename(exe, backup)):
        remove(fresh)
        return -1, ("Couldn't replace RACING.EXE (is it read-only?). Nothing was changed." if kept == ORIGINAL else
                    "Couldn't rename RACING.EXE to RACING.ORI (is it read-only?). Nothing was changed.")
    if not rename(fresh, exe):
        rename(backup, exe)
        remove(fresh)
        return -1, "Couldn't rename RACING.NEW to RACING.EXE. The original RACING.EXE is back in place."
    if state == EARLIER:
        return 0, (f"Updated RACING.EXE from an earlier version of this patch to {D['version']} ({tag}). The original "
                   "is still saved as RACING.ORI.")
    return 0, f"Patched RACING.EXE ({tag}). The original is saved as RACING.ORI."


def exe_restore(folder):
    exe, backup = game_path(folder, "RACING.EXE"), game_path(folder, "RACING.ORI")
    kept = file_state(backup)
    state = file_state(exe)
    if state == ORIGINAL:
        return 1, "RACING.EXE is already the original."
    if kept == MISSING:
        return -1, "There's no RACING.ORI (the saved original) here to put back. Nothing was changed."
    if kept != ORIGINAL:
        return -1, "RACING.ORI isn't the original RACING.EXE, so it wasn't put back. Nothing was changed."
    if state not in (PATCHED, EARLIER, MISSING):
        return -1, ("RACING.EXE has been changed by something other than this patch, so it wasn't replaced. To put "
                    "the original back anyway, delete RACING.EXE and rename RACING.ORI to RACING.EXE. Nothing was "
                    "changed.")
    if state in (PATCHED, EARLIER) and not remove(exe):
        return -1, "Couldn't replace RACING.EXE (is it read-only?). Nothing was changed."
    if not rename(backup, exe):
        return -1, ("The patched RACING.EXE was removed, but RACING.ORI couldn't be renamed. Rename RACING.ORI to "
                    "RACING.EXE yourself.")
    return 0, "The original RACING.EXE is back in place."


# ---- the model fixes ----

def archive_state(path, a):
    data = read(path)
    if data is None:
        return MISSING
    if data is UNREADABLE_FILE:
        return UNREADABLE
    progress(len(data))
    digest = hashlib.sha256(data).hexdigest()
    if len(data) == a["size"] and digest == a["sha256"]:
        return ORIGINAL
    if len(data) == a["patched_size"] and digest == a["patched_sha256"]:
        return PATCHED
    return OTHER


def unpack(method, packed, size):
    """An archive entry's bytes unpacked (the game's wap_unpack): methods 0 stored, 1 run-length,
    2-5 LZSS with a 4,096 to 512-byte window starting at position 1. None if it isn't whole."""
    if method == 0:
        return bytes(packed[:size]) if len(packed) >= size else None
    out = bytearray()
    i = 0
    if method == 1:
        while len(out) < size and i + 1 < len(packed):
            control = packed[i]
            if control < 0x80:
                count = control + 1
                if i + 1 + count > len(packed):
                    return None
                out += packed[i + 1:i + 1 + count]
                i += 1 + count
            else:
                out += bytes([packed[i + 1]]) * (control - 0x7D)
                i += 2
        return bytes(out) if len(out) == size else None
    if 2 <= method <= 5:
        bits = 14 - method
        mask = (1 << bits) - 1
        window = bytearray(4096)
        at, flags, flag = 1, 0, 0
        while len(out) < size:
            if not flag:
                if i >= len(packed):
                    return None
                flags, flag = packed[i], 1
                i += 1
            if flags & flag:
                if i >= len(packed):
                    return None
                window[at] = packed[i]
                out.append(packed[i])
                i += 1
                at = (at + 1) & mask
            else:
                if i + 1 >= len(packed):
                    return None
                word = packed[i] | packed[i + 1] << 8
                i += 2
                source = word & mask
                for _ in range((word >> bits) + 2):
                    if len(out) >= size:
                        break
                    window[at] = window[source]
                    out.append(window[source])
                    at = (at + 1) & mask
                    source = (source + 1) & mask
            flag = (flag << 1) & 0xFF
        return bytes(out)
    return None


def patched_archive(data, index):
    """The archive with each of its models stored with our edits, checked; None if it isn't right"""
    out, at = bytearray(), 0
    for m in D["models"]:
        if m["archive"] != index:
            continue
        model = unpack(m["method"], data[m["start"]:m["start"] + m["packed"]], m["size"])
        if model is None or hashlib.sha256(model).hexdigest() != m["sha256"]:
            return None
        model = bytearray(model)
        for offset, replacement in m["edits"]:
            edit = bytes.fromhex(replacement)
            model[offset:offset + len(edit)] = edit
        out += data[at:m["head"]] + m["name"].encode("latin-1") + b"\0" + dword(m["size"]) + dword(m["size"]) \
            + b"\0" + model
        at = m["start"] + m["packed"]
    out += data[at:]
    a = D["archives"][index]
    progress(len(out))
    if len(out) != a["patched_size"] or hashlib.sha256(out).hexdigest() != a["patched_sha256"]:
        return None
    return bytes(out)


def write_archive(source, target, index):
    data = read(source)
    if not data or data is UNREADABLE_FILE:
        return False
    out = patched_archive(data, index)
    if out is None:
        return False
    try:
        with open(target, "wb") as f:
            f.write(out)
        return True
    except OSError:
        return False


def name_list(which, backups):
    """"A, B and C" for the archives (or their backups) in which"""
    names = [a["backup" if backups else "name"] for i, a in enumerate(D["archives"]) if i in which]
    return names[0] if len(names) == 1 else ", ".join(names[:-1]) + " and " + names[-1]


def models_fix(folder, want):
    """The model fixes made (want) or put back; (0 changed, 1 nothing to do, -1 failed; sentences)"""
    done, missing, other, stuck, failed = [], [], [], [], []
    for i, a in enumerate(D["archives"]):
        path, backup = game_path(folder, a["name"]), game_path(folder, a["backup"])
        fresh = game_path(folder, a["backup"].rsplit(".", 1)[0] + ".NEW")
        state = archive_state(path, a)
        if want:
            if state == PATCHED:
                continue
            if state == MISSING:
                missing.append(i)
                continue
            if state != ORIGINAL:
                other.append(i)
                continue
            kept = archive_state(backup, a)
            if kept not in (MISSING, ORIGINAL):
                stuck.append(i)
                continue
            if not write_archive(path, fresh, i):
                remove(fresh)
                failed.append(i)
                continue
            # the .ORI may already hold the original, from an earlier patch and undo
            if not (remove(path) if kept == ORIGINAL else rename(path, backup)):
                remove(fresh)
                failed.append(i)
                continue
            if not rename(fresh, path):
                rename(backup, path)
                remove(fresh)
                failed.append(i)
                continue
            done.append(i)
        else:
            if state == ORIGINAL:
                continue
            kept = archive_state(backup, a)
            if state == MISSING and kept != ORIGINAL:
                continue
            if state not in (PATCHED, MISSING):
                if kept == ORIGINAL:
                    other.append(i)
                continue
            if kept != ORIGINAL:
                stuck.append(i)
                continue
            if (state == PATCHED and not remove(path)) or not rename(backup, path):
                failed.append(i)
                continue
            done.append(i)
    text = []
    if done:
        several = len(done) > 1
        if want:
            text.append(f"Corrected the broken 3D models in {name_list(done, False)}; the original"
                        f"{'s are' if several else ' is'} saved as {name_list(done, True)}.")
        else:
            text.append(f"The original{'s of' if several else ''} {name_list(done, False)} "
                        f"{'are' if several else 'is'} back in place.")
    if other:
        verb = "have been" if len(other) > 1 else "has been"
        text.append(f"{name_list(other, False)} {verb} changed by something other than this patch, so the 3D model "
                    "fixes weren't made there." if want else
                    f"{name_list(other, False)} {verb} changed by something other than this patch, so the original "
                    "wasn't put back.")
    if stuck:
        several = len(stuck) > 1
        text.append(f"{name_list(stuck, True)} {'are' if several else 'is'} already there and not the original, so "
                    f"the 3D model fixes weren't made there. Move or rename {'them' if several else 'it'}, then try "
                    "again." if want else
                    f"{name_list(stuck, True)} {'are' if several else 'is'} missing or not the original, so the "
                    "model fixes weren't undone there.")
    if failed:
        text.append(f"Couldn't change {name_list(failed, False)} (is the disk full or write-protected?).")
    if want and missing:
        several = len(missing) > 1
        text.append(f"{name_list(missing, False)} {'are' if several else 'is'} not in this folder, so "
                    f"{'their' if several else 'its'} 3D model fixes weren't made.")
    return (-1 if failed or stuck or other else 0 if done else 1), text


def both(exe, models, message):
    result = -1 if exe < 0 or models < 0 else 0 if exe == 0 or models == 0 else 1
    if result == 1:
        message.append("Nothing was changed.")
    return result


def dos_patch(folder, choices):
    exe, text = exe_patch(folder, choices)
    if exe < 0:
        return exe, text
    message = [text]
    models, more = models_fix(folder, choices is None or bool(choices.models))
    message += more
    return both(exe, models, message), " ".join(message)


def dos_restore(folder):
    exe, text = exe_restore(folder)
    if exe < 0:
        return exe, text
    message = [text]
    models, more = models_fix(folder, False)
    message += more
    return both(exe, models, message), " ".join(message)


# ---- the command line (main.c) ----

def wrapped_from(text, indent):
    """text wrapped at 78 columns, its lines after the first indented"""
    width = 78
    while text:
        cut = len(text)
        if cut > width:
            cut = width
            while cut > 0 and text[cut] != " ":
                cut -= 1
            if cut == 0:
                cut = width
        print(text[:cut])
        text = text[cut:].lstrip(" ")
        if text:
            sys.stdout.write(" " * indent)
            width = 78 - indent


def usage():
    print("Fixes the camera stutter and smooths the picture on fast PCs, and corrects three\n"
          "broken 3D models that can crash the game; the physics is unchanged. Needs\n"
          "RACING.EXE v2.24, from the official v2.25 update.\n\n"
          f"  {PROGRAM}               ask about each fix, then patch the game\n"
          f"  {PROGRAM} ~/bigred      the same for the game in that folder\n"
          f"  {PROGRAM} /Y            every fix, without asking\n"
          f"  {PROGRAM} /N            ask and patch (as without /N)\n"
          f"  {PROGRAM} /U            undo: put the original files back\n"
          "(-y, -n, -u and -? work too.)\n\n"
          "The originals are kept as RACING.ORI, CITY4.ORI, INGAME.ORI and TEAMS.ORI. Run\n"
          f"{PROGRAM} again to change the fixes. Start the game as usual, with RACING.")


def key(letters):
    """One key: Y, N (or the letters given), Return for the first, Esc to stop. From the keyboard
    when there is one; otherwise one line of the input each, its first letter."""
    while True:
        c = None
        if sys.stdin.isatty():
            try:
                if os.name == "nt":
                    import msvcrt
                    c = msvcrt.getwch()
                    if c in ("\0", "\xe0"):  # an extended key's second code
                        msvcrt.getwch()
                        continue
                else:
                    import termios
                    import tty
                    fd = sys.stdin.fileno()
                    saved = termios.tcgetattr(fd)
                    try:
                        tty.setraw(fd)
                        c = sys.stdin.read(1)
                    finally:
                        termios.tcsetattr(fd, termios.TCSADRAIN, saved)
                    if c == "\x03":  # Ctrl+C
                        raise KeyboardInterrupt
            except ImportError:
                c = None
        if c is None:
            line = sys.stdin.readline()
            if not line:
                return "\x1b"
            c = line[0]
        if c in ("\r", "\n"):
            return letters[0]
        if c == "\x1b":
            return c
        if c.upper() in letters:
            return c.upper()


def ask_as(question, prompt):
    """1 yes, 0 no, -1 Esc"""
    wrapped_from(question, 3)
    sys.stdout.write(f"   {prompt} [Y/N] ")
    sys.stdout.flush()
    c = key("YN")
    print("(stopped)" if c == "\x1b" else "Yes" if c == "Y" else "No")
    return -1 if c == "\x1b" else int(c == "Y")


def ask(question):
    return ask_as(question, "Apply it?")


def questions(c):
    """0 when answered, -1 when stopped with Esc"""
    print("Choose the fixes (Y or N for each; Return for Y, Esc to stop):\n")
    for name, question in (
            ("stutter", "1. Camera stutter: finer camera angles and a steady camera lean, so the camera no longer "
                        "judders."),
            ("camera", "2. Camera timing: two camera calculations that depended on the frame rate no longer do."),
            ("interpolation", "3. Smooth movement: on fast PCs the vehicles are drawn between physics steps, 70 "
                              "pictures a second instead of 35."),
            ("retrace", "4. No tearing: on fast PCs each picture is shown at the screen's refresh."),
            ("short_catch_up", "5. Short catch-up: on fast PCs, after a pause, at most 8 ticks of game time are "
                               "caught up at once instead of 35."),
            ("menu_navigation", "6. Menu navigation: the joystick and the arrow keys step through the menus' items, "
                                "and button 1 or Return chooses.")):
        answer = ask(question)
        if answer < 0:
            return -1
        setattr(c, name, answer)
    c.menu_inverted = 0
    if c.menu_navigation:
        wrapped_from("   Menu animations: I for inverted (only the selected item animates, and the headings stay "
                     "still) or O for original-ish (the selected item stops animating).", 3)
        sys.stdout.write("   [I/O] ")
        sys.stdout.flush()
        k = key("IO")
        print("(stopped)" if k == "\x1b" else "Inverted" if k == "I" else "Original-ish")
        if k == "\x1b":
            return -1
        c.menu_inverted = int(k == "I")
    # a crash fix: a second chance before it's left out
    c.models = ask("7. Broken 3D models: Italy's statue and the nitro flames can crash or freeze the game when the "
                   "camera comes close, and a driver's close-up head can crash it too. Corrected in CITY4.LEV, "
                   "INGAME.WAP and TEAMS.TEA, keeping the originals as CITY4.ORI, INGAME.ORI and TEAMS.ORI.")
    if c.models < 0:
        return -1
    if not c.models:
        c.models = ask_as("   Are you sure? Without this fix the game can stop with \"divide by zero\" or freeze, "
                          "for example jumping the white steps into Italy's town.", "Apply it after all?")
        if c.models < 0:
            return -1
    print("\nThe physics is unchanged, and a 486 runs it exactly as before.\n")
    return 0


def main(argv):
    folder = ""
    undo = everything = False
    print(f"Big Red Racing DOS patch {D['version']}")
    print("For support please visit ctrl-alt-rees.com\n")
    for arg in argv:
        if arg[:1] in ("/", "-") and len(arg) == 2:
            letter = arg[1].upper()
            if letter == "U":
                undo = True
                continue
            if letter == "Y":
                everything = True
                continue
            if letter == "N":
                continue
            if letter in ("?", "H"):
                usage()
                return 0
            print(f"Unknown option {arg}. {PROGRAM} /? lists the options.")
            return 2
        folder = arg
    choices = Choices()
    if not undo and not everything:  # the questions only for a RACING.EXE it can patch
        sys.stdout.write("Checking RACING.EXE")
        sys.stdout.flush()
        state = file_state(game_path(folder, "RACING.EXE"))
        print("\n")
        if state in (ORIGINAL, PATCHED, EARLIER):
            if state == PATCHED:
                print("RACING.EXE is already patched: your answers change its fixes.")
            if state == EARLIER:
                print("RACING.EXE has an earlier version of this patch: your answers update it.")
            if questions(choices) < 0:
                print("Stopped. Nothing was changed.")
                return 1
        else:
            everything = True  # dos_patch says what's wrong
    if everything and not undo:
        print("This patch makes these changes to RACING.EXE:\n"
              " - finer camera angles and a steady camera lean: no more camera stutter\n"
              " - two camera calculations no longer depend on the frame rate\n"
              " - on fast PCs, vehicles drawn between physics steps (races and the track\n"
              "   flyover): 70 pictures a second\n"
              " - on fast PCs, each picture shown at the screen's refresh: no tearing\n"
              " - on fast PCs, a shorter catch-up after a pause\n"
              " - menu navigation with the joystick and the arrow keys\n"
              "and corrects three broken 3D models that can crash the game, in CITY4.LEV,\n"
              "INGAME.WAP and TEAMS.TEA (the originals kept as CITY4.ORI, INGAME.ORI and\n"
              "TEAMS.ORI).\n"
              "The physics is unchanged, and a 486 runs it exactly as before.\n")
    sys.stdout.write("Putting the originals back" if undo else "Patching the game")
    sys.stdout.flush()
    result, message = dos_restore(folder) if undo else dos_patch(folder, None if everything else choices)
    print()
    wrapped_from(message, 0)
    if result != 0 or undo:
        return 1 if result < 0 else 0
    print(f"Start the game as usual, with RACING. {PROGRAM} /U puts the originals back.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except KeyboardInterrupt:
        print("\nStopped.")
        sys.exit(1)
