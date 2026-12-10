"""Tidy a PE file's headers after Open Watcom's linker, so our programs look like ordinary Windows
programs to antivirus engines' heuristics, which weigh unusual headers. The code and
data are untouched; Windows 95 to 11 and Wine read these fields the same way or ignore them:
- the sections Open Watcom names AUTO (code) and DGROUP (data) get the usual names, .text and .data;
- a section whose virtual size is 0 (which the loader reads as its size in the file) gets its real
  size: its data directory's when one starts there, else its size in the file;
- DllCharacteristics: Open Watcom's 0x0001 and 0x0002 (for "initinstance terminstance", reserved
  bits that must be zero) cleared; ASLR (0x0040, only with relocations) and DEP (0x0100) marked,
  and, for programs, Terminal Server aware (0x8000), as Microsoft's linker does;
- the checksum is computed (Open Watcom leaves 0).
Not imitated: another linker's version or "Rich" header; nothing hides what the programs do.
Not a command: dropin_build calls tidy() on Big Red Racing.exe, PATCH.DLL and DPLAY.DLL.
"""

import struct

NAMES = {b"AUTO": b".text", b"DGROUP": b".data"}
RESERVED = 0x000F
DYNAMIC_BASE, NX_COMPAT, TS_AWARE = 0x0040, 0x0100, 0x8000
IMAGE_FILE_RELOCS_STRIPPED, IMAGE_FILE_DLL = 0x0001, 0x2000


def checksum(data, field):
    """The PE checksum (as imagehlp's CheckSumMappedFile), the field itself counted as 0."""
    total = 0
    padded = data + b"\0" * (len(data) % 2)
    for i in range(0, len(padded), 2):
        if field <= i < field + 4:
            continue
        total += padded[i] | padded[i + 1] << 8
        total = (total & 0xFFFF) + (total >> 16)
    total = (total & 0xFFFF) + (total >> 16)
    return (total & 0xFFFF) + len(data)


def tidy(path):
    """Rewrite the file's headers in place; returns a list of what changed."""
    data = bytearray(path.read_bytes())
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise ValueError(f"{path.name}: not a PE file")
    count, opt_size, characteristics = struct.unpack_from("<H12xHH", data, pe + 6)
    opt = pe + 24
    if struct.unpack_from("<H", data, opt)[0] != 0x10B:
        raise ValueError(f"{path.name}: not a 32-bit PE file")
    dirs = [struct.unpack_from("<II", data, opt + 96 + 8 * i) for i in range(16)]
    changes = []
    names = [bytes(data[opt + opt_size + 40 * i:opt + opt_size + 40 * i + 8]).rstrip(b"\0") for i in range(count)]
    for i, name in enumerate(names):
        s = opt + opt_size + 40 * i
        new = NAMES.get(name)
        if new and new not in names:
            data[s:s + 8] = new.ljust(8, b"\0")
            changes.append(f"{name.decode()} named {new.decode()}")
        vsize, va, rsize = struct.unpack_from("<III", data, s + 8)
        if vsize == 0 and rsize:
            size = next((size for rva, size in dirs if rva == va and 0 < size <= rsize), rsize)
            struct.pack_into("<I", data, s + 8, size)
            changes.append(f"{(new or name).decode()} virtual size {size:#x}")
    flags = old = struct.unpack_from("<H", data, opt + 70)[0]
    flags &= ~RESERVED
    if dirs[5][1] and not characteristics & IMAGE_FILE_RELOCS_STRIPPED:
        flags |= DYNAMIC_BASE
    flags |= NX_COMPAT
    if not characteristics & IMAGE_FILE_DLL:
        flags |= TS_AWARE
    if flags != old:
        struct.pack_into("<H", data, opt + 70, flags)
        changes.append(f"DllCharacteristics {old:#06x} to {flags:#06x}")
    struct.pack_into("<I", data, opt + 64, 0)
    value = checksum(bytes(data), opt + 64)
    struct.pack_into("<I", data, opt + 64, value)
    changes.append(f"checksum {value:#x}")
    path.write_bytes(bytes(data))
    return changes
