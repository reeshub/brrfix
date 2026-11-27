"""Big Red Launcher's data fixes, from data/dropin-data.json to PATCH.DLL's tables.

Not a command: dropin-build calls check() and write(); level-check --data (data_fixes.py) uses
parse() and apply() to try them. Each fix (the launcher's Data tab, a [data] setting of the same
name) lists the game files it changes: a file in an archive (a level's MAP.DAT, say), its size
and SHA-256, and its edits. An edit is a line of text:
  object N x|y|z OLD>NEW            a placed object's position (MAP.DAT: 22-byte records,
                                    x, y, z at +1, +5, +9)
  zone N x|z|half_x|half_z|first|end|margin OLD>NEW
                                    a zone's field (MAP.GRP: 22-byte records <iiiihhh)
  zone + X Z HALF_X HALF_Z FIRST END MARGIN
                                    a new zone, added at the file's end
  bytes OFFSET HEX>HEX              any bytes (OFFSET in hexadecimal)
or an object, which adds bytes at a place (the file grows; the bytes after it move up):
  {"at": "HEX", "insert": "HEX"}    bytes, at OFFSET (hexadecimal)
  {"at": "HEX", "lines": [...]}     lines of text, each ended with CR LF
with "remove": N to take N bytes out there first (the file's SHA-256 has checked them).
Offsets are the file's as the game shipped it, whichever other edits are on: PATCH.DLL makes
them in the order of their offsets, each replacement's old bytes checked, the additions at the
end last. A file entry with "from": NAME (or "ARCHIVE NAME") is a file made from that entry of
the same archive (or of ARCHIVE), whose size and SHA-256 the entry gives: the game reads it
whenever it asks the archive for the file, whether the archive has one or not. A fix's "folders" ({"LEVEL": "OTHER"})
make the game load the samples it looks for in folder LEVEL (one the game's folder doesn't
have) from folder OTHER, and its "courses" (N) are the courses it adds to the single race's
list, which the attract demo leaves out.
PATCH.DLL makes a copy of each file with the edits of the fixes that are on, from the player's
own archive (checked by size and SHA-256 first), into a folder of its own, and the game reads
the copies instead through its own PATCHES.TXT mechanism (datafix.c).
Writes into work/build/dropin/:
  datafix.h         the fixes, the files, the edits and the folders, for datafix.c
"""

import hashlib
import struct

OBJECT = 22
OBJECT_FIELDS = {"x": 1, "y": 5, "z": 9}
ZONE = 22
ZONE_FIELDS = {"x": (0, "<i"), "z": (4, "<i"), "half_x": (8, "<i"), "half_z": (12, "<i"),
               "first": (16, "<h"), "end": (18, "<h"), "margin": (20, "<h")}


class DataError(Exception):
    pass


def parse(edit):
    """One edit as (offset or None to add at the end, old bytes to check, new bytes, bytes
    removed): a replacement removes as many as it checks; an insertion checks none."""
    if isinstance(edit, dict):
        try:
            if "lines" in edit:
                new = b"".join(line.encode("latin-1") + b"\r\n" for line in edit["lines"])
            else:
                new = bytes.fromhex(edit["insert"])
            removed = int(edit.get("remove", 0))
            if set(edit) - {"at", "insert", "lines", "remove"} or removed < 0 or not (new or removed):
                raise ValueError
            return int(edit["at"], 16), b"", new, removed
        except (KeyError, ValueError, TypeError, UnicodeEncodeError):
            raise DataError(f"an edit data/dropin-data.json can't read: {edit!r}")
    words = edit.split()
    try:
        if words[0] == "object" and len(words) == 4 and words[2] in OBJECT_FIELDS:
            old, new = (int(v) for v in words[3].split(">"))
            old, new = struct.pack("<i", old), struct.pack("<i", new)
            return int(words[1]) * OBJECT + OBJECT_FIELDS[words[2]], old, new, len(old)
        if words[0] == "zone" and words[1] == "+" and len(words) == 9:
            values = [int(v) for v in words[2:]]
            return None, b"", struct.pack("<iiiihhh", *values), 0
        if words[0] == "zone" and len(words) == 4 and words[2] in ZONE_FIELDS:
            at, kind = ZONE_FIELDS[words[2]]
            old, new = (int(v) for v in words[3].split(">"))
            old, new = struct.pack(kind, old), struct.pack(kind, new)
            return int(words[1]) * ZONE + at, old, new, len(old)
        if words[0] == "bytes" and len(words) >= 3:
            old, new = " ".join(words[2:]).split(">")
            old, new = bytes.fromhex(old), bytes.fromhex(new)
            if len(old) != len(new) or not old:
                raise ValueError
            return int(words[1], 16), old, new, len(old)
    except (ValueError, IndexError, struct.error):
        pass
    raise DataError(f"an edit data/dropin-data.json can't read: {edit!r}")


def ordered(edits):
    """Parsed edits in the order PATCH.DLL makes them: by offset (insertions before a
    replacement at the same place, otherwise as listed), the additions at the end last."""
    placed = sorted((e for e in edits if e[0] is not None), key=lambda e: (e[0], e[1] != b""))
    return placed + [e for e in edits if e[0] is None]


def apply(data, *edit_lists):
    """The file with the edits of one or more fixes made (offsets the original file's), each
    replacement checked against its old bytes."""
    out, pos = bytearray(), 0
    for offset, old, new, removed in ordered([parse(e) for edits in edit_lists for e in edits]):
        if offset is None:
            out += data[pos:] + new
            pos = len(data)
            continue
        if offset < pos or offset + removed > len(data):
            raise DataError(f"an edit at 0x{offset:X} overlaps another, or is past the file's end")
        if data[offset:offset + len(old)] != old:
            raise DataError(f"the edit at 0x{offset:X}: the file doesn't have its old value there")
        out += data[pos:offset] + new
        pos = offset + removed
    return bytes(out + data[pos:])


def source(archive, entry):
    """(archive, name) a file entry is made from."""
    words = entry.get("from", entry["file"]).upper().split()
    return (words[0], words[1]) if len(words) == 2 else (archive.upper(), words[0])


def files(doc):
    """{(archive, file): [(fix, entry)]}, in the fixes' order."""
    out = {}
    for fix in doc["fixes"]:
        for entry in fix["files"]:
            out.setdefault((entry["archive"].upper(), entry["file"].upper()), []).append((fix["name"], entry))
    return out


def check(doc, game_file=None):
    """Each file's fixes agree on its size, SHA-256 and source, every edit can be read, no two
    fixes change one byte, and (with game_file(archive, name) -> bytes or None, where the game
    is) each file is the one described and takes each fix's edits, and all of them together;
    returns how many files were checked against the game."""
    names = [fix["name"] for fix in doc["fixes"]]
    if len(set(names)) != len(names):
        raise DataError("data/dropin-data.json: two fixes with one name")
    for fix in doc["fixes"]:
        for level, folder in fix.get("folders", {}).items():
            if not (level.isalnum() and folder.isalnum() and len(level) <= 8 and len(folder) <= 8):
                raise DataError(f"{fix['name']}: a folder the game can't use: {level!r} -> {folder!r}")
    checked = 0
    for (archive, name), entries in files(doc).items():
        if len({(e["size"], e["sha256"], e.get("from", "").upper()) for _, e in entries}) != 1:
            raise DataError(f"data/dropin-data.json: the fixes describe {archive}'s {name} differently")
        changed = {}
        for fix, entry in entries:
            for edit in entry["edits"]:
                offset, _, _, removed = parse(edit)
                for at in range(removed) if offset is not None else ():
                    if changed.setdefault(offset + at, fix) != fix:
                        raise DataError(f"{fix} and {changed[offset + at]} both change {archive}'s {name} "
                                        f"at 0x{offset + at:X}")
        from_archive, from_name = source(archive, entries[0][1])
        data = game_file(from_archive, from_name) if game_file else None
        if data is None:
            continue
        size, sha = entries[0][1]["size"], entries[0][1]["sha256"]
        if len(data) != size or hashlib.sha256(data).hexdigest() != sha:
            raise DataError(f"{from_archive}'s {from_name} isn't as data/dropin-data.json describes it")
        for fix, entry in entries:
            try:
                apply(data, entry["edits"])
            except DataError as error:
                raise DataError(f"{fix}, {archive}'s {name}: {error}")
        try:
            apply(data, *[entry["edits"] for _, entry in entries])
        except DataError as error:
            raise DataError(f"{archive}'s {name}, with every fix: {error}")
        checked += 1
    return checked


def c_bytes(data):
    return "".join(f"\\x{b:02X}" for b in data)


def trimmed(offset, old, new):
    """Only the bytes an edit changes (an object's coordinate moved by one is one byte)."""
    while len(old) > 1 and old[0] == new[0]:
        offset, old, new = offset + 1, old[1:], new[1:]
    while len(old) > 1 and old[-1] == new[-1]:
        old, new = old[:-1], new[:-1]
    return offset, old, new


def render(doc):
    fixes = [fix["name"] for fix in doc["fixes"]]
    lines = ["/* Generated by dropin-build from data/dropin-data.json: the Data tab's fixes, the game files",
             " * they change, their edits and the sample folders they send elsewhere. Included by datafix.c. */",
             f"#define DATA_FIX_COUNT {len(fixes)}",
             "static const char *const data_fix_names[DATA_FIX_COUNT] = {",
             *[f'    "{name}",' for name in fixes], "};",
             "/* each fix's setting ([data] in BRRFIX.INI) */",
             "static int data_fix_on(int fix)", "{", "    switch (fix) {"]
    lines += [f"    case {i}: return cfg.data_{name};" for i, name in enumerate(fixes)]
    lines += ["    }", "    return 0;", "}",
              "/* the courses each fix adds to the single race's list (the attract demo leaves them out) */",
              "static const int data_fix_courses[DATA_FIX_COUNT] = {"
              + ", ".join(str(int(fix.get("courses", 0))) for fix in doc["fixes"]) + "};", "",
              "/* the edits, each file's in the order they're made: offset (or DATA_ADD: at the end), length,",
              " * bytes removed, old bytes (NULL: an insertion, unchecked), new bytes */",
              "static const struct data_edit DATA_EDITS[] = {"]
    rows, count = [], 0
    for fix_index, fix in enumerate(doc["fixes"]):
        for entry in fix["files"]:
            first = count
            for offset, old, new, removed in ordered([parse(edit) for edit in entry["edits"]]):
                if offset is None:
                    lines.append(f'    {{DATA_ADD, {len(new)}u, 0u, NULL, (const uint8_t *)"{c_bytes(new)}"}},')
                elif not old:
                    lines.append(f'    {{{offset}u, {len(new)}u, {removed}u, NULL, (const uint8_t *)"{c_bytes(new)}"}},')
                else:
                    offset, old, new = trimmed(offset, old, new)
                    lines.append(f'    {{{offset}u, {len(new)}u, {len(new)}u, (const uint8_t *)"{c_bytes(old)}", '
                                 f'(const uint8_t *)"{c_bytes(new)}"}},')
                count += 1
            from_archive, from_name = source(entry["archive"], entry)
            made_from = (f'"{from_archive}", "{from_name}"' if (from_archive, from_name) !=
                         (entry["archive"].upper(), entry["file"].upper()) else "NULL, NULL")
            rows.append(f'    {{{fix_index}, "{entry["archive"].upper()}", "{entry["file"].upper()}", {made_from}, '
                        f'{entry["size"]}u, "{entry["sha256"]}", {first}u, {count - first}u}},')
    if not count:
        lines.append("    {0, 0, 0, NULL, NULL}")
    lines += ["};", "", "/* the files: fix, archive, file, the archive and entry it's made from (NULL: itself), that",
              " * entry's size and SHA-256, first edit, edits */",
              "static const struct data_file DATA_FILES[] = {", *rows]
    if not rows:
        lines.append('    {0, "", "", NULL, NULL, 0, "", 0, 0}')
    folders = [(i, level.upper(), folder.upper()) for i, fix in enumerate(doc["fixes"])
               for level, folder in fix.get("folders", {}).items()]
    lines += ["};", "", "/* the sample folders sent elsewhere: fix, the level's folder, the one used instead */",
              f"#define DATA_FOLDER_COUNT {len(folders)}",
              "static const struct data_folder DATA_FOLDERS[] = {",
              *[f'    {{{i}, "{level}", "{folder}"}},' for i, level, folder in folders]]
    if not folders:
        lines.append('    {0, "", ""}')
    lines.append("};")
    return "\n".join(lines) + "\n", len(fixes), len(rows), count


def write(doc, out):
    """datafix.h into out; returns (fixes, files, edits)."""
    text, fixes, file_count, edits = render(doc)
    (out / "datafix.h").write_text(text)
    return fixes, file_count, edits
