"""Makes the PC Studio's icon from its picture:  python3 tools/studio_icon.py studio/public/icon-512.png out.ico
Small sizes are plain bitmaps and the big one is a PNG, which every Windows since Vista reads."""
import struct, subprocess, sys

source, out = sys.argv[1:]
pictures = []
for size in (16, 20, 24, 32, 40, 48, 64, 256):
    if size == 256:
        data = subprocess.run(["convert", source, "-resize", "256x256", "png32:-"], check=True, capture_output=True).stdout
    else:
        raw = subprocess.run(["convert", source, "-resize", f"{size}x{size}", "-flip", "-depth", "8", "bgra:-"], check=True, capture_output=True).stdout
        mask = (size + 31) // 32 * 4 * size
        data = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, len(raw) + mask, 0, 0, 0, 0) + raw + bytes(mask)
    pictures.append((size, data))
head, at = struct.pack("<HHH", 0, 1, len(pictures)), 6 + 16 * len(pictures)
for size, data in pictures:
    head += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), at)
    at += len(data)
open(out, "wb").write(head + b"".join(d for _, d in pictures))
