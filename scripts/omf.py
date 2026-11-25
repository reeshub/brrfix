"""Read OMF object libraries (.lib), the format of Open Watcom's runtime libraries.

Not a command itself. Gives each module's segments (bytes, and a mask of the bytes that
fixups fill in), and its public and local symbols, enough to recognise library functions
in the game's code (runtime-match). Supports the records Watcom's 32-bit libraries use:
THEADR, LNAMES, SEGDEF, GRPDEF, EXTDEF/LEXTDEF, PUBDEF/LPUBDEF, LEDATA, LIDATA (marked
unknown), FIXUPP, COMDAT (marked unknown) and MODEND.
Example:
    from omf import read_library
    for module in read_library(path):
        for symbol in module.functions():
            print(module.name, symbol.name, len(symbol.code))
"""

import struct
from dataclasses import dataclass, field

FIXUP_SIZES = {0: 1, 1: 2, 2: 2, 3: 4, 4: 1, 5: 2, 9: 4, 11: 6, 13: 4}


class OmfError(Exception):
    pass


@dataclass
class Segment:
    name: str
    cls: str
    length: int
    data: bytearray = None
    mask: bytearray = None      # 1 where a fixup (or iterated data) supplies the byte
    targets: dict = field(default_factory=dict)  # offset -> external name of a fixup

    def __post_init__(self):
        self.data = bytearray(self.length)
        self.mask = bytearray(self.length)


@dataclass
class Function:
    module: str
    name: str
    local: bool
    code: bytes
    mask: bytes
    calls: list                 # external names its fixups refer to, in order


@dataclass
class Module:
    name: str
    segments: list = field(default_factory=list)
    symbols: list = field(default_factory=list)   # (name, segment index, offset, local)
    externs: list = field(default_factory=list)

    def functions(self):
        """Each symbol in a code segment, up to the next symbol or the segment's end."""
        found = []
        for index, segment in enumerate(self.segments):
            if segment is None or "CODE" not in segment.cls.upper():
                continue
            here = sorted({(off, name, local) for name, seg, off, local in self.symbols if seg == index})
            for n, (offset, name, local) in enumerate(here):
                end = here[n + 1][0] if n + 1 < len(here) else segment.length
                if end <= offset:
                    continue
                calls = [segment.targets[o] for o in sorted(segment.targets) if offset <= o < end]
                found.append(Function(self.name, name, local, bytes(segment.data[offset:end]),
                                      bytes(segment.mask[offset:end]), calls))
        return found


def _index(body, p):
    b = body[p]
    if b & 0x80:
        return ((b & 0x7F) << 8) | body[p + 1], p + 2
    return b, p + 1


def _name(body, p):
    n = body[p]
    return body[p + 1:p + 1 + n].decode("latin-1"), p + 1 + n


def _number(body, p, wide):
    if wide:
        return struct.unpack_from("<I", body, p)[0], p + 4
    return struct.unpack_from("<H", body, p)[0], p + 2


def read_library(path):
    data = open(path, "rb").read()
    if not data or data[0] != 0xF0:
        raise OmfError(f"{path}: not an OMF library")
    return _modules(data, struct.unpack_from("<H", data, 1)[0] + 3)


def read_object(path):
    """The one module of an object file (.obj, as wasm and wcc386 write them)."""
    data = open(path, "rb").read()
    if not data or data[0] not in (0x80, 0x82):
        raise OmfError(f"{path}: not an OMF object")
    modules = _modules(data, None)
    if len(modules) != 1:
        raise OmfError(f"{path}: {len(modules)} modules")
    return modules[0]


def _modules(data, page):
    """The modules in OMF records from the start of data; page: a library's page size (its
    modules start on page boundaries), or None for an object file."""
    modules, module, lnames, last = [], None, [None], None
    o = 0
    while o + 3 <= len(data):
        kind = data[o]
        length = struct.unpack_from("<H", data, o + 1)[0]
        body = data[o + 3:o + 3 + length - 1]
        following = o + 3 + length
        wide = kind & 1
        if kind == 0xF1:
            break
        if kind == 0x80:
            module, lnames, last = Module(_name(body, 0)[0]), [None], None
            module.segments.append(None)
            module.externs.append(None)
        elif module is None:
            pass
        elif kind == 0x96:
            p = 0
            while p < len(body):
                text, p = _name(body, p)
                lnames.append(text)
        elif kind in (0x98, 0x99):
            attributes, p = body[0], 1
            if attributes >> 5 == 0:
                p += 3
            size, p = _number(body, p, wide)
            if attributes & 2:
                size = 1 << (32 if wide else 16)
            seg_name, p = _index(body, p)
            cls_name, p = _index(body, p)
            module.segments.append(Segment(lnames[seg_name], lnames[cls_name], size))
        elif kind in (0x8C, 0xB4):
            p = 0
            while p < len(body):
                text, p = _name(body, p)
                _type, p = _index(body, p)
                module.externs.append(text)
        elif kind in (0x90, 0x91, 0xB6, 0xB7):
            _group, p = _index(body, 0)
            segment, p = _index(body, p)
            if segment == 0:
                p += 2
            while p < len(body):
                text, p = _name(body, p)
                offset, p = _number(body, p, wide)
                _type, p = _index(body, p)
                module.symbols.append((text, segment, offset, kind in (0xB6, 0xB7)))
        elif kind in (0xA0, 0xA1):
            segment, p = _index(body, 0)
            offset, p = _number(body, p, wide)
            chunk = body[p:]
            module.segments[segment].data[offset:offset + len(chunk)] = chunk
            last = (segment, offset)
        elif kind in (0xA2, 0xA3, 0xC2, 0xC3):
            # Iterated data and COMDATs: not needed for the runtime's code; their fixups
            # must not land on the previous LEDATA.
            if kind in (0xA2, 0xA3):
                segment, p = _index(body, 0)
                offset, p = _number(body, p, wide)
                seg = module.segments[segment]
                seg.mask[offset:] = b"\1" * (seg.length - offset)
            last = None
        elif kind in (0x9C, 0x9D):
            p = 0
            while p < len(body):
                first = body[p]
                if not first & 0x80:
                    method, frame_thread = (first >> 2) & 7, first & 0x40
                    p += 1
                    if (frame_thread and method < 3) or (not frame_thread and method < 3):
                        _datum, p = _index(body, p)
                    elif method == 3:
                        p += 2
                    continue
                location = (first >> 2) & 0x0F
                offset = ((first & 3) << 8) | body[p + 1]
                fix = body[p + 2]
                p += 3
                if not fix & 0x80:
                    frame = (fix >> 4) & 7
                    if frame < 3:
                        _datum, p = _index(body, p)
                    elif frame == 3:
                        p += 2
                target_name = None
                if not fix & 0x08:
                    method = fix & 3
                    datum, p = _index(body, p)
                    if method == 2 and datum < len(module.externs):
                        target_name = module.externs[datum]
                if not fix & 0x04:
                    _shift, p = _number(body, p, wide)
                if last is None or location not in FIXUP_SIZES:
                    continue
                seg = module.segments[last[0]]
                at = last[1] + offset
                seg.mask[at:at + FIXUP_SIZES[location]] = b"\1" * FIXUP_SIZES[location]
                if target_name:
                    seg.targets[at] = target_name
        elif kind in (0x8A, 0x8B):
            modules.append(module)
            module = None
            if page:
                following = (following + page - 1) // page * page
        o = following
    return modules
