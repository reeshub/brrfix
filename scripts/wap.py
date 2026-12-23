# A copy of the development repository's wap.py, which the build scripts here use.
# Written by that repository's brrfix-sync; don't edit it here.
"""The game's archives (.SCN, .WAP, .TEA, .ENV, .LEV, .VHC): read and unpack their entries.

Layout, from the game's reader (WINRACE.EXE 0x42A4A4 and 0x42A614): entries one after
another, each a NUL-terminated name, the packed size and the unpacked size (32-bit,
little-endian), a method byte and the packed bytes; an empty name ends the archive.
Methods: 0 stored; 1 run-length (a byte below 0x80 = that many plus one literal bytes,
otherwise the next byte repeated (byte - 125) times); 2-5 LZSS: a flag byte per eight
items, bit set = a literal byte, clear = a 16-bit reference whose low 12, 11, 10 or 9
bits are a position in a 4,096, 2,048, 1,024 or 512-byte window and whose remaining bits
are the length minus 2. The window starts at position 1 for each entry. Methods 6-12
(adaptive Huffman-coded variants) are in the game but unused by its files.
"""

import struct

LZSS_BITS = {2: 12, 3: 11, 4: 10, 5: 9}


class ArchiveError(Exception):
    pass


def entries(data):
    """(name, method, unpacked size, packed bytes) for each entry."""
    pos = 0
    while pos < len(data):
        end = data.index(b"\0", pos)
        name = data[pos:end].decode("latin-1")
        if not name:
            return
        if end + 10 > len(data):
            raise ArchiveError(f"entry {name} runs past the end of the file")
        packed, unpacked = struct.unpack_from("<II", data, end + 1)
        method = data[end + 9]
        start = end + 10
        yield name, method, unpacked, data[start:start + packed]
        pos = start + packed


def unpack(method, size, packed):
    if method == 0:
        out = bytes(packed[:size])
    elif method == 1:
        out = bytearray()
        i = 0
        while len(out) < size:
            control = packed[i]
            if control < 0x80:
                out += packed[i + 1:i + 2 + control]
                i += 2 + control
            else:
                out += bytes([packed[i + 1]]) * (control - 0x7D)
                i += 2
    elif method in LZSS_BITS:
        bits = LZSS_BITS[method]
        window_mask = (1 << bits) - 1
        window = bytearray(1 << bits)
        at = 1
        out = bytearray()
        i = 0
        flags = mask = 0
        while len(out) < size:
            if not mask:
                flags, mask = packed[i], 1
                i += 1
            if flags & mask:
                byte = packed[i]
                i += 1
                out.append(byte)
                window[at] = byte
                at = (at + 1) & window_mask
            else:
                word = packed[i] | packed[i + 1] << 8
                i += 2
                source = word & window_mask
                for _ in range((word >> bits) + 2):
                    byte = window[source]
                    out.append(byte)
                    window[at] = byte
                    at = (at + 1) & window_mask
                    source = (source + 1) & window_mask
            mask = (mask << 1) & 0xFF
    else:
        raise ArchiveError(f"compression method {method} isn't supported")
    if len(out) < size:
        raise ArchiveError(f"unpacked {len(out)} bytes, expected {size}")
    return bytes(out[:size])


def read(path):
    """{name: unpacked bytes} for every entry of an archive file, in order."""
    data = path.read_bytes()
    return {name: unpack(method, size, packed) for name, method, size, packed in entries(data)}
