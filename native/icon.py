"""Regenerate the bundled SMDH icon with Python's standard library."""
import struct
import zlib
from pathlib import Path

def chunk(t, data):
    return struct.pack(">I", len(data))+t+data+struct.pack(">I", zlib.crc32(t+data))

def pixel(x, y):
    c = "0b1d29"
    if (x % 8 == 0 or y % 8 == 0) and 3 < y < 44 and 3 < x < 44:
        c = "163747"
    if (7 <= x < 40 and 32 <= y < 35) or (7 <= x < 11 and 22 <= y < 35) or (16 <= x < 20 and 13 <= y < 35) or (25 <= x < 29 and 20 <= y < 35):
        c = "58e4bd"
    if (7 <= x < 20 and 32 <= y < 35 and x >= 11 and x < 16) or (20 <= x < 25 and 32 <= y < 35):
        c = "0b1d29"
    if 7 <= y <= 22 and 30 <= x < 45 and abs(y-15) <= (x-29) and any(r*r <= (x-29)**2 + (y-15)**2 < (r+3)**2 for r in (4,10)):
        c = "ffbd70"
    return bytes.fromhex(c)

rows = b"".join(b"\0"+b"".join(pixel(x,y) for x in range(48)) for y in range(48))
Path(__file__).with_name("icon.png").write_bytes(b"\x89PNG\r\n\x1a\n"+
    chunk(b'IHDR',struct.pack(">IIBBBBB",48,48,8,2,0,0,0))+
    chunk(b'IDAT',zlib.compress(rows,9))+chunk(b'IEND',b''))
