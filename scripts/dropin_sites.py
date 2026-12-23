"""Big Red Launcher's patch sites, from data/dropin-patches.json to PATCH.DLL's code.

Not a command: dropin-build calls check() and write(). Each site in the JSON names its place in
WINRACE.EXE v2.25 (address), the bytes there (original) and what replaces them (code), as parts
laid one after another, the rest NOPs:
  call, jmp, jz     an E8, E9 or 0F 84 to a C expression (our function, or a game address G_...)
  rel32, abs32      four bytes: the distance to, or the value of, a C expression
  u8, u16, u32      a C expression's value, read when the DLL patches (optional min and max: out of
                    range, nothing at all is patched)
  asm               assembly, assembled here by Open Watcom's wasm; {abs32:EXPR} for a pointer in it
  hex               bytes as they are (with an asm note, where wasm would encode it differently)
  original_with     the original bytes with each named game address (G_...) replaced by an expression's
A site with "trampoline": NAME also gets a routine of that name that runs the instructions the site
replaced and goes on in the game after them (they must be ones that can run anywhere: no relative
jumps or calls, which objdump checks where it's installed).
Content patches ("content") correct the game's own files as they load: a file (and its archive),
its size and SHA-256, and the bytes at an offset before (original) and after (replacement); or,
with "moves" (made by model-check --write-order), the range at the offset rebuilt from stretches of
the file as loaded, [offset, length] in their new order, so none of the game's bytes are kept here.
Flat objects ("flat_objects", made by model-check --write-flat) are the scenery models lit by face
([display] flat_objects, flatobj.c): each model's file, size, SHA-256 and first 32 bytes.
Writes into work/build/dropin/:
  fixes.h           the patch groups (fix), FIX_<name>, for features.c and patch.c
  sites.h           the sites, their original bytes, and site_bytes(): each site's new bytes
  trampolines.asm   the trampolines
  patch-listing.txt each site disassembled before and after (objdump), for review
"""

import json
import re
import shutil
import subprocess

from omf import read_object

PARTS = ("call", "jmp", "jz", "rel32", "abs32", "u8", "u16", "u32", "asm", "hex", "original_with")
SIZES = {"u8": 1, "u16": 2, "u32": 4}


class SiteError(Exception):
    pass


def game_names(header):
    """{G_name: address} from src/dropin/gamesyms.h."""
    return {m.group(1): int(m.group(2), 16)
            for m in re.finditer(r"#define (G_\w+) 0x([0-9A-F]+)", header.read_text())}


def made_by_data_fix(fix, archive, name, game_file):
    """A file as a Data fix makes it from the player's own (game_file(archive, name) -> bytes or
    None), or None: content patches marked "data_fix" are for that file, not the game's own (the
    Epson vehicles' bodies: src/dropin/epson-vehicles.json's edits, as PATCH.DLL makes them)."""
    import hashlib
    import json
    import dropin_data
    from common import ROOT
    if fix != "epson_vehicles":
        return None
    doc = json.loads((ROOT / "src" / "dropin" / "epson-vehicles.json").read_text())
    for entry in doc["files"]:
        if entry["archive"].upper() == archive.upper() and entry["file"].upper() == name.upper():
            data = game_file(archive, name)
            if data is None or len(data) != entry["size"] or hashlib.sha256(data).hexdigest() != entry["sha256"]:
                return None
            try:
                made = dropin_data.apply(data, entry["edits"])
            except dropin_data.DataError as error:
                raise SiteError(f"{archive}'s {name}: src/dropin/epson-vehicles.json: {error}")
            if len(made) != entry["makes"]["size"] or hashlib.sha256(made).hexdigest() != entry["makes"]["sha256"]:
                raise SiteError(f"{archive}'s {name}: src/dropin/epson-vehicles.json's edits don't make what it says")
            return made
    return None


def check(doc, read, game_file=None):
    """Check (or record) each site's original bytes and each protected range's SHA-256 against
    the game (read(address, size) -> bytes), and each content patch against its file
    (game_file(archive, name) -> bytes or None; without it, content patches aren't checked; a
    patch marked "data_fix" against the file as that fix makes it); returns how many values
    were recorded."""
    import hashlib
    recorded = 0
    for entry in doc.get("content", []):
        if "data_fix" in entry:
            fix = entry["data_fix"]
            entry_file = game_file and (lambda archive, name: made_by_data_fix(fix, archive, name, game_file))
        else:
            entry_file = game_file
        if "moves" in entry:
            # a rearrangement of the entry's own range: every byte of it taken once, in stretches
            offset = int(entry["offset"], 16)
            taken = sorted((int(at, 16), length) for at, length in entry["moves"])
            end = offset
            for at, length in taken:
                if at != end or length <= 0:
                    raise SiteError(f"content {entry['name']}: its moves don't cover its range once")
                end += length
            if any(not offset <= int(at, 16) <= end - 4 for at, _ in entry.get("adjust", [])):
                raise SiteError(f"content {entry['name']}: an adjustment outside its range")
            data = entry_file(entry["archive"], entry["file"]) if entry_file else None
            if data is not None and (len(data) != entry["size"] or hashlib.sha256(data).hexdigest() != entry["sha256"]):
                raise SiteError(f"content {entry['name']}: {entry['archive']}'s {entry['file']} isn't as "
                                f"data/dropin-patches.json describes it")
            continue
        original, replacement = bytes.fromhex(entry["original"]), bytes.fromhex(entry["replacement"])
        if len(original) != len(replacement):
            raise SiteError(f"content {entry['name']}: original and replacement differ in length")
        data = entry_file(entry["archive"], entry["file"]) if entry_file else None
        if data is None:
            continue
        offset = int(entry["offset"], 16)
        if (len(data) != entry["size"] or hashlib.sha256(data).hexdigest() != entry["sha256"]
                or data[offset:offset + len(original)] != original):
            raise SiteError(f"content {entry['name']}: {entry['archive']}'s {entry['file']} isn't as "
                            f"data/dropin-patches.json describes it")
    for entry in doc.get("flat_objects", []):
        data = game_file(entry["archive"], entry["file"]) if game_file else None
        if data is None:
            continue
        if (len(data) != entry["size"] or hashlib.sha256(data).hexdigest() != entry["sha256"]
                or data[:32] != bytes.fromhex(entry["head"])):
            raise SiteError(f"flat object {entry['file']}: {entry['archive']}'s copy isn't as "
                            f"data/dropin-patches.json describes it")
    for site in doc["sites"]:
        address = int(site["address"], 16)
        if "original" not in site:
            if "length" not in site:
                raise SiteError(f"site {site['name']}: no original bytes and no length to record them from")
            site["original"] = read(address, site.pop("length")).hex(" ").upper()
            recorded += 1
        original = bytes.fromhex(site["original"])
        if read(address, len(original)) != original:
            raise SiteError(f"site {site['name']} at {site['address']}: the game's bytes aren't its original "
                            f"bytes in data/dropin-patches.json")
    for entry in doc["protected"]:
        digest = hashlib.sha256(read(int(entry["address"], 16), entry["size"])).hexdigest()
        if "sha256" not in entry:
            entry["sha256"] = digest
            recorded += 1
        elif entry["sha256"] != digest:
            raise SiteError(f"protected {entry['name']} at {entry['address']} doesn't match data/dropin-patches.json")
    names = [s["name"] for s in doc["sites"]]
    if len(set(names)) != len(names):
        raise SiteError("two sites with one name")
    # a function patched on purpose leaves the protected list (protected_about says why), or the
    # DLL's check after patching would find it changed; or it names the one group that may patch it
    # ("patched_by"), and the DLL leaves it out of that check while that group is on
    for site in doc["sites"]:
        start = int(site["address"], 16)
        end = start + len(bytes.fromhex(site["original"]))
        for entry in doc["protected"]:
            low = int(entry["address"], 16)
            if start < low + entry["size"] and low < end and entry.get("patched_by") != site["fix"]:
                raise SiteError(f"site {site['name']} at {site['address']} is inside protected {entry['name']}: "
                                f"take it off the protected list and say why in protected_about")
    for entry in doc["protected"]:
        if "patched_by" in entry and entry["patched_by"] not in {s["fix"] for s in doc["sites"]}:
            raise SiteError(f"protected {entry['name']}: patched_by {entry['patched_by']} is no site's group")
    return recorded


def assemble(text, work, run_wasm):
    """Bytes of one piece of assembly, and {offset: expression} for its {abs32:EXPR} pointers."""
    exprs = []

    def placeholder(m):
        exprs.append(m.group(1).strip())
        return f"0{0x7EAD0000 + len(exprs):08X}h"
    source = re.sub(r"\{abs32:([^}]*)\}", placeholder, text)
    work.mkdir(parents=True, exist_ok=True)
    asm, obj = work / "part.asm", work / "part.obj"
    asm.write_text("        .386\n        .model  flat\n        .code\n"
                   + "".join(f"        {line.strip()}\n" for line in source.splitlines()) + "        end\n")
    run_wasm(asm, obj)
    code = [s for s in read_object(obj).segments if s is not None and s.name == "_TEXT"][0]
    data = bytes(code.data)
    if any(code.mask):
        raise SiteError(f"assembly with a relocation (use {{abs32:...}} or a call part): {text!r}")
    pointers = {}
    for k, expr in enumerate(exprs, 1):
        value = (0x7EAD0000 + k).to_bytes(4, "little")
        if data.count(value) != 1:
            raise SiteError(f"can't place {{abs32:{expr}}} in {text!r}")
        pointers[data.index(value)] = expr
    return data, pointers


def build_site(site, names, assembled):
    """(the site's bytes with zeros where values go, [(offset, kind, expr, min, max)])."""
    original = bytes.fromhex(site["original"])
    out, fields, at = bytearray(b"\x90" * len(original)), [], 0

    def need(n):
        if at + n > len(original):
            raise SiteError(f"site {site['name']}: its code is longer than its {len(original)} bytes")
    for part in site["code"]:
        kinds = [k for k in PARTS if k in part and not (k == "asm" and "hex" in part)]  # asm: hex's note
        if len(kinds) != 1:
            raise SiteError(f"site {site['name']}: a part must be exactly one of {', '.join(PARTS)}: {part}")
        kind = kinds[0]
        value = part[kind]
        if kind in ("call", "jmp", "jz"):
            opcode = {"call": b"\xE8", "jmp": b"\xE9", "jz": b"\x0F\x84"}[kind]
            need(len(opcode) + 4)
            out[at:at + len(opcode)] = opcode
            at += len(opcode)
            fields.append((at, "rel32", value, None, None))
            at += 4
        elif kind in ("rel32", "abs32"):
            need(4)
            fields.append((at, kind, value, None, None))
            at += 4
        elif kind in SIZES:
            need(SIZES[kind])
            fields.append((at, kind, str(value), part.get("min"), part.get("max")))
            at += SIZES[kind]
        elif kind == "hex":
            data = bytes.fromhex(value)
            need(len(data))
            out[at:at + len(data)] = data
            at += len(data)
        elif kind == "asm":
            data, pointers = assembled[value]
            need(len(data))
            out[at:at + len(data)] = data
            fields += [(at + off, "abs32", expr, None, None) for off, expr in pointers.items()]
            at += len(data)
        else:  # original_with
            if at:
                raise SiteError(f"site {site['name']}: original_with must be the only part")
            out[:] = original
            wanted = {names[name]: expr for name, expr in value.items()}
            for off in range(0, len(original) - 3, 4):
                found = int.from_bytes(original[off:off + 4], "little")
                if found in wanted:
                    fields.append((off, "abs32", wanted[found], None, None))
            at = len(original)
    return bytes(out), fields


def c_bytes(data):
    return "".join(f"\\x{b:02X}" for b in data)


def render_c(doc, fixes, built):
    """fixes.h and sites.h."""
    fixes_h = ["/* Generated by dropin-build from data/dropin-patches.json: the patch groups (each site's fix). */",
               "#ifndef FIXES_H", "#define FIXES_H", "enum fix_id {"]
    fixes_h += [f"    FIX_{name}," for name in fixes] + ["    FIX_COUNT", "};",
                "extern const char *const brr_fix_names[FIX_COUNT];", "#endif"]
    sites = ["/* Generated by dropin-build from data/dropin-patches.json: the patch sites, the bytes each",
             " * replaces, and site_bytes(), which makes each one's new bytes. Included by patch.c, after",
             " * the definitions the expressions use. */",
             "const char *const brr_fix_names[FIX_COUNT] = {"]
    sites += [f'    "{name}",' for name in fixes] + ["};"]
    originals, offset, rows = [], 0, []
    for site in doc["sites"]:
        data = bytes.fromhex(site["original"])
        rows.append(f'    {{"{site["name"]}", FIX_{site["fix"]}, {len(data)}u, {site["address"]}u, ORIGINAL + {offset}}},')
        originals.append(data)
        offset += len(data)
    blob = b"".join(originals)
    sites.append(f"static const uint8_t ORIGINAL[{len(blob)}] = {{")
    for i in range(0, len(blob), 16):
        sites.append("    " + ", ".join(f"0x{b:02X}" for b in blob[i:i + 16]) + ",")
    move_arrays = [f"static const uint32_t MOVES_{i}[] = {{"
                   + ", ".join(f"{int(at, 16)}u, {length}u" for at, length in entry["moves"]) + "};"
                   for i, entry in enumerate(doc.get("content", [])) if "moves" in entry]
    move_arrays += [f"static const int32_t ADJUST_{i}[] = {{"
                    + ", ".join(f"{int(at, 16)}, {delta}" for at, delta in entry["adjust"]) + "};"
                    for i, entry in enumerate(doc.get("content", [])) if entry.get("adjust")]
    sites += ["};", "static const struct site_info SITES[] = {", *rows, "};", "", *move_arrays,
              "/* the content patches: name, group, file, its size and SHA-256, offset, length, before, after,",
              " * and for a rearrangement (no before or after) its stretches (MOVES_i: from, length, ...) and",
              " * the relative fields to adjust after (ADJUST_i: offset, delta, ...) */",
              "static const struct content_info CONTENT[] = {"]
    for i, entry in enumerate(doc.get("content", [])):
        if "moves" in entry:
            sites.append(f'    {{"{entry["name"]}", FIX_{entry["fix"]}, "{entry["file"]}", {entry["size"]}u, '
                         f'"{entry["sha256"]}", {entry["offset"]}u, {sum(n for _, n in entry["moves"])}u, NULL, NULL, '
                         f'MOVES_{i}, {len(entry["moves"])}u, '
                         + (f'ADJUST_{i}, {len(entry["adjust"])}u}},' if entry.get("adjust") else 'NULL, 0u},'))
            continue
        before, after = bytes.fromhex(entry["original"]), bytes.fromhex(entry["replacement"])
        sites.append(f'    {{"{entry["name"]}", FIX_{entry["fix"]}, "{entry["file"]}", {entry["size"]}u, '
                     f'"{entry["sha256"]}", {entry["offset"]}u, {len(before)}u, '
                     f'(const uint8_t *)"{c_bytes(before)}", (const uint8_t *)"{c_bytes(after)}", NULL, 0u, NULL, 0u}},')
    if not doc.get("content"):
        sites.append('    {"", 0, "", 0, "", 0, 0, NULL, NULL, NULL, 0, NULL, 0}')
    sites += ["};", "", "/* the flat objects lit by face (flatobj.c): file, size, SHA-256, first 32 bytes */",
              "static const struct flat_info FLAT[] = {"]
    for entry in doc.get("flat_objects", []):
        sites.append(f'    {{"{entry["file"]}", {entry["size"]}u, "{entry["sha256"]}", '
                     f'(const uint8_t *)"{c_bytes(bytes.fromhex(entry["head"]))}"}},')
    if not doc.get("flat_objects"):
        sites.append('    {"", 0, "", NULL}')
    sites += ["};", "",
              "/* The new bytes for site i into out; 0 if a value is out of its range (nothing is then patched). */",
              "static int site_bytes(size_t i, uint8_t *out)", "{", "    long v = 0;", "    switch (i) {"]
    for i, (site, (data, fields)) in enumerate(zip(doc["sites"], built)):
        address = int(site["address"], 16)
        sites.append(f"    case {i}:  /* {site['name']} */")
        sites.append(f'        memcpy(out, "{c_bytes(data)}", {len(data)});')
        for at, kind, expr, low, high in fields:
            if kind == "rel32":
                sites.append(f"        put_u32(out + {at}, (uint32_t)({expr}) - 0x{address + at + 4:X}u);")
            elif kind == "abs32":
                sites.append(f"        put_u32(out + {at}, (uint32_t)({expr}));")
            else:
                checks = []
                if low is not None:
                    checks.append(f"v < {low}")
                if high is not None:
                    checks.append(f"v > {high}")
                sites.append(f"        v = (long)({expr});")
                if checks:
                    sites.append(f"        if ({' || '.join(checks)})")
                    sites.append("            return 0;")
                if kind == "u8":
                    sites.append(f"        out[{at}] = (uint8_t)v;")
                elif kind == "u16":
                    sites.append(f"        put_u16(out + {at}, (uint16_t)v);")
                else:
                    sites.append(f"        put_u32(out + {at}, (uint32_t)v);")
        sites.append("        return 1;")
    sites += ["    }", "    return 0;", "}"]
    return "\n".join(fixes_h) + "\n", "\n".join(sites) + "\n"


def render_trampolines(doc):
    lines = ["; Generated by dropin-build from data/dropin-patches.json: for each site with a trampoline,",
             "; the instructions it replaced, then on in the game after them.",
             "        .386", "        .model  flat"]
    sites = [s for s in doc["sites"] if "trampoline" in s]
    lines += [f"        public  _{s['trampoline']}" for s in sites] + ["        .code"]
    for site in sites:
        data = bytes.fromhex(site["original"])
        after = int(site["address"], 16) + len(data)
        lines += [f"_{site['trampoline']}:                       ; {site['name']}, {site['address']}",
                  "        db      " + ", ".join(f"0{b:02X}h" for b in data),
                  f"        push    0{after:X}h", "        ret"]
    return "\n".join(lines + ["        end"]) + "\n"


def objdump(data, address):
    """[(offset, length, text)] of the instructions in data, or None without objdump."""
    tool = shutil.which("objdump")
    if not tool:
        return None
    import tempfile
    with tempfile.NamedTemporaryFile(suffix=".bin") as f:
        f.write(data)
        f.flush()
        result = subprocess.run([tool, "-D", "-b", "binary", "-m", "i386", "-M", "intel", "--insn-width=16",
                                 f"--adjust-vma=0x{address:X}", f.name], capture_output=True, text=True)
    found = []
    for line in result.stdout.splitlines():
        m = re.match(r"\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)", line)
        if m:
            found.append((int(m.group(1), 16) - address, len(m.group(2).split()), m.group(3).strip()))
    return found


def check_trampolines(doc):
    """Each trampoline's instructions must end where the site does and not be relative."""
    checked = 0
    for site in doc["sites"]:
        if "trampoline" not in site:
            continue
        data = bytes.fromhex(site["original"])
        listing = objdump(data, int(site["address"], 16))
        if listing is None:
            return None
        end = max(off + n for off, n, _ in listing) if listing else 0
        if end != len(data) or any(text.startswith(("j", "call", "loop")) or "(bad)" in text
                                   for _, _, text in listing):
            raise SiteError(f"site {site['name']}: its {len(data)} bytes can't be a trampoline: "
                            + "; ".join(text for _, _, text in listing))
        checked += 1
    return checked


def listing(doc, built):
    out = ["Big Red Launcher's patch sites, disassembled before and after (generated by dropin-build).",
           "Values set when the DLL patches are shown as zeros here, and listed after each site.", ""]
    for site, (data, fields) in zip(doc["sites"], built):
        address = int(site["address"], 16)
        out.append(f"{site['name']}  {site['address']}  ({len(data)} bytes, fix {site['fix']})")
        for title, code in (("before", bytes.fromhex(site["original"])), ("after", data)):
            out.append(f"  {title}:")
            out += [f"    {address + off:06X}  {text}" for off, _, text in objdump(code, address) or []]
        out += [f"    +{at}: {kind} {expr}" for at, kind, expr, _, _ in fields]
        out.append("")
    return "\n".join(out) + "\n"


def write(doc, out, names, run_wasm):
    """Writes fixes.h, sites.h, trampolines.asm and patch-listing.txt into out; returns
    (number of sites, assembly parts, trampolines checked or None without objdump)."""
    fixes = list(dict.fromkeys([site["fix"] for site in doc["sites"]] + [c["fix"] for c in doc.get("content", [])]))
    texts = {part["asm"] for site in doc["sites"] for part in site["code"] if "asm" in part and "hex" not in part}
    assembled = {text: assemble(text, out / "obj" / "parts", run_wasm) for text in sorted(texts)}
    built = [build_site(site, names, assembled) for site in doc["sites"]]
    fixes_h, sites_h = render_c(doc, fixes, built)
    (out / "fixes.h").write_text(fixes_h)
    (out / "sites.h").write_text(sites_h)
    (out / "trampolines.asm").write_text(render_trampolines(doc))
    checked = check_trampolines(doc)
    if checked is not None:
        (out / "patch-listing.txt").write_text(listing(doc, built))
    return len(built), len(assembled), checked
