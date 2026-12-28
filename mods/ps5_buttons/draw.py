"""Draws the PS5 button pictures into one file for the app's kit. Nothing here comes from the disc: the PS5 puts them into the player's own
files during setup (src/setup/buttons.cpp). Usage: draw.py <out file>
File: "P8BTN1", a new line, a zero, then for each picture its number, width and height (32 bit) and its pixels (4 floats, 0 to 255)."""
import struct,sys; import numpy as np; import glyphs
# The boxes of the game's button strip, and the sizes for the two loading tips
SIZES=[(0,40,43),(1,41,43),(2,40,43),(3,41,43),(8,52,39),(9,46,39),(14,62,40),(15,61,40),(16,47,43),(17,47,43),(18,130,40),(19,47,47),(20,47,47),(21,47,46),(22,47,47)]
SIZES+=[(3,34,34),(3,31,31)]+[(k,s,s) for k in (19,22) for s in (38,35)]
with open(sys.argv[1],'wb') as f:
    f.write(b'P8BTN1\n\0')
    for k,w,h in SIZES:
        p=glyphs.draw(k,w,h).astype('<f4'); assert p.shape==(h,w,4); f.write(struct.pack('<3I',k,w,h)+p.tobytes())
