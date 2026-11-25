"""Big Red Launcher's data fixes, from data/dropin-data.json to PATCH.DLL's tables.

Not a command: dropin-build calls check() and write(); level-check --data (data_fixes.py) uses
parse() and apply() to try them. Each fix (the launcher's Data tab, a [data] setting of the same
name) lists the game files it changes: a file in an archive (a level's MAP.DAT, say), its size
and SHA-256, and its edits, applied in order:
  object N x|y|z OLD>NEW            a placed object's position (MAP.DAT: 22-byte records,
                                    x, y, z at +1, +5, +9)
  zone N x|z|half_x|half_z|first|end|margin OLD>NEW
                                    a zone's field (MAP.GRP: 22-byte records <iiiihhh)
  zone + X Z HALF_X HALF_Z FIRST END MARGIN
                                    a new zone, added at the file's end
  bytes OFFSET HEX>HEX              any bytes (OFFSET in hexadecimal)
PATCH.DLL makes a copy of each file with the edits of the fixes that are on, from the player's
own archive (checked by size and SHA-256 first, and each edit's old bytes), into a folder of its
own, and the game reads the copies instead through its own PATCHES.TXT mechanism (datafix.c).
Writes into work/build/dropin/:
  datafix.h         the fixes, the files and the edits, for datafix.c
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


def parse(text):
    """One edit as (offset or None to add at the end, old bytes, new bytes)."""
    words = text.split()
    try:
        if words[0] == "object" and len(words) == 4 and words[2] in OBJECT_FIELDS:
            old, new = (int(v) for v in words[3].split(">"))
            return (int(words[1]) * OBJECT + OBJECT_FIELDS[words[2]], struct.pack("<i", old),
                    struct.pack("<i", new))
        if words[0] == "zone" and words[1] == "+" and len(words) == 9:
            values = [int(v) for v in words[2:]]
            return None, b"", struct.pack("<iiiihhh", *values)
        if words[0] == "zone" and len(words) == 4 and words[2] in ZONE_FIELDS:
            at, kind = ZONE_FIELDS[words[2]]
            old, new = (int(v) for v in words[3].split(">"))
            return int(words[1]) * ZONE + at, struct.pack(kind, old), struct.pack(kind, new)
        if words[0] == "bytes" and len(words) >= 3:
            old, new = " ".join(words[2:]).split(">")
            old, new = bytes.fromhex(old), bytes.fromhex(new)
            if len(old) != len(new) or not old:
                raise ValueError
            return int(words[1], 16), old, new
    except (ValueError, IndexError, struct.error):
        pass
    raise DataError(f"an edit data/dropin-data.json can't read: {text!r}")


def apply(data, edits):
    """The file with the edits made, each checked against its old bytes."""
    out = bytearray(data)
    for text in edits:
        offset, old, new = parse(text)
        if offset is None:
            out += new
        elif out[offset:offset + len(old)] != old:
            raise DataError(f"edit {text!r}: the file doesn't have its old value there")
        else:
            out[offset:offset + len(old)] = new
    return bytes(out)


def files(doc):
    """{(archive, file): [(fix, entry)]}, in the fixes' order."""
    out = {}
    for fix in doc["fixes"]:
        for entry in fix["files"]:
            out.setdefault((entry["archive"].upper(), entry["file"].upper()), []).append((fix["name"], entry))
    return out


def check(doc, game_file=None):
    """Each file's fixes agree on its size and SHA-256, every edit can be read, and (with
    game_file(archive, name) -> bytes or None, where the game is) each file is the one described
    and takes every fix's edits; returns how many files were checked against the game."""
    names = [fix["name"] for fix in doc["fixes"]]
    if len(set(names)) != len(names):
        raise DataError("data/dropin-data.json: two fixes with one name")
    checked = 0
    for (archive, name), entries in files(doc).items():
        if len({(e["size"], e["sha256"]) for _, e in entries}) != 1:
            raise DataError(f"data/dropin-data.json: the fixes describe {archive}'s {name} differently")
        changed = {}
        for fix, entry in entries:
            for text in entry["edits"]:
                offset, old, _ = parse(text)
                for at in range(len(old)) if offset is not None else ():
                    if changed.setdefault(offset + at, fix) != fix:
                        raise DataError(f"{fix} and {changed[offset + at]} both change {archive}'s {name} "
                                        f"at 0x{offset + at:X}")
        data = game_file(archive, name) if game_file else None
        if data is None:
            continue
        size, sha = entries[0][1]["size"], entries[0][1]["sha256"]
        if len(data) != size or hashlib.sha256(data).hexdigest() != sha:
            raise DataError(f"{archive}'s {name} isn't as data/dropin-data.json describes it")
        for fix, entry in entries:
            try:
                apply(data, entry["edits"])
            except DataError as error:
                raise DataError(f"{fix}, {archive}'s {name}: {error}")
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
             " * they change and their edits. Included by datafix.c. */",
             f"#define DATA_FIX_COUNT {len(fixes)}",
             "static const char *const data_fix_names[DATA_FIX_COUNT] = {",
             *[f'    "{name}",' for name in fixes], "};",
             "/* each fix's setting ([data] in BRRFIX.INI) */",
             "static int data_fix_on(int fix)", "{", "    switch (fix) {"]
    lines += [f"    case {i}: return cfg.data_{name};" for i, name in enumerate(fixes)]
    lines += ["    }", "    return 0;", "}", "",
              "/* the edits: offset (or DATA_ADD: at the end), length, old bytes, new bytes */",
              "static const struct data_edit DATA_EDITS[] = {"]
    rows, count = [], 0
    for fix_index, fix in enumerate(doc["fixes"]):
        for entry in fix["files"]:
            first = count
            for text in entry["edits"]:
                offset, old, new = parse(text)
                if offset is None:
                    lines.append(f'    {{DATA_ADD, {len(new)}u, NULL, (const uint8_t *)"{c_bytes(new)}"}},')
                else:
                    offset, old, new = trimmed(offset, old, new)
                    lines.append(f'    {{{offset}u, {len(new)}u, (const uint8_t *)"{c_bytes(old)}", '
                                 f'(const uint8_t *)"{c_bytes(new)}"}},')
                count += 1
            rows.append(f'    {{{fix_index}, "{entry["archive"].upper()}", "{entry["file"].upper()}", {entry["size"]}u, '
                        f'"{entry["sha256"]}", {first}u, {count - first}u}},')
    if not count:
        lines.append("    {0, 0, NULL, NULL}")
    lines += ["};", "", "/* the files: fix, archive, file, size, SHA-256, first edit, edits */",
              "static const struct data_file DATA_FILES[] = {", *rows]
    if not rows:
        lines.append('    {0, "", "", 0, "", 0, 0}')
    lines.append("};")
    return "\n".join(lines) + "\n", len(fixes), len(rows), count


def write(doc, out):
    """datafix.h into out; returns (fixes, files, edits)."""
    text, fixes, file_count, edits = render(doc)
    (out / "datafix.h").write_text(text)
    return fixes, file_count, edits
