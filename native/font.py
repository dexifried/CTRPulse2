"""Build the native ASCII font table from the bundled OFL typeface."""
from pathlib import Path
from PIL import ImageFont
import struct

here=Path(__file__).resolve().parent
data=bytearray()
for size,style in [(11,"Bold"),(13,"Regular"),(14,"Bold"),(16,"Bold"),(24,"Bold")]:
    font=ImageFont.truetype(str(here/f"vendor/atkinson/AtkinsonHyperlegible-{style}.ttf"),size)
    for c in range(32,127):
        s=chr(c)
        glyph,(x,y)=font.getmask2(s,mode="L",anchor="ls")
        w,h=glyph.size
        data.extend(struct.pack("<BbbBB",round(font.getlength(s)),x,y,w,h))
        data.extend(bytes(glyph))
(here/'font.bin').write_bytes(data)
