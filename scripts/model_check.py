# brrfix's own small version of the development repository's model_check.py: only what the build
# scripts here use. Written by that repository's brrfix-sync; don't edit it here.
"""The content patches made in a model, for brrpatch_build's model fixes."""

import struct


def apply_content(data, entries):
    """A model with content patches made, every one checked against the model as loaded first
    (size, SHA-256, original bytes), as PATCH.DLL and BRRPATCH do; None if one doesn't apply. A
    patch with "moves" rebuilds its bytes from stretches of the model as loaded: [offset, length]
    pairs, one after another, which between them hold every byte of the patch's range once; then
    its "adjust", [offset, delta] pairs, adds each delta to the 32-bit value at that offset (an
    op's field that is relative to itself, whose op or target moved)."""
    import hashlib
    fixed = bytearray(data)
    for entry in entries:
        offset = int(entry["offset"], 0)
        if len(data) != entry["size"] or hashlib.sha256(data).hexdigest() != entry["sha256"]:
            return None
        if "moves" in entry:
            replacement = b"".join(data[int(at, 0):int(at, 0) + length] for at, length in entry["moves"])
            if sorted(replacement) != sorted(data[offset:offset + len(replacement)]):
                return None
        else:
            original, replacement = bytes.fromhex(entry["original"]), bytes.fromhex(entry["replacement"])
            if data[offset:offset + len(original)] != original or len(original) != len(replacement):
                return None
        fixed[offset:offset + len(replacement)] = replacement
        for at, delta in entry.get("adjust", []):
            at = int(at, 0)
            fixed[at:at + 4] = struct.pack("<i", struct.unpack_from("<i", fixed, at)[0] + delta)
    return bytes(fixed)
