"""Writes the empty icon of the Windows shell. Each picture is an uncompressed bitmap that begins with a mark, so
tools/shells.mjs finds its place in the finished program and the Studio can put the game's own icon there."""
import struct, sys

pictures = []
for size in (16, 32, 48, 256):
    mask = (size + 31) // 32 * 4 * size
    pixels = f"ZINOICON{size:08d}".encode().ljust(size * size * 4, b"\0")
    pictures.append((size, struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, len(pixels) + mask, 0, 0, 0, 0) + pixels + bytes(mask)))
out, at = struct.pack("<HHH", 0, 1, len(pictures)), 6 + 16 * len(pictures)
for size, data in pictures:
    out += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), at)
    at += len(data)
open(sys.argv[1], "wb").write(out + b"".join(d for _, d in pictures))
