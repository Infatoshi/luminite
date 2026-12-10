#!/usr/bin/env python3
"""Pack Terraria PNG sprites into one flat atlas so the C renderers need no PNG decoder.

Format (little endian): b"LATL" u32 version=1 u32 count, then count entries of
{char name[48]; u16 w; u16 h; u8 avg_rgba[4]; u64 offset}, then raw RGBA8 pixels.
avg_rgba is the mean colour of the sprite's opaque pixels (worldgen map colours).
Glyphs of DejaVu Sans Bold are packed as glyph<px>_<code> for the HUD text.
Run: uv run --with pillow scripts/pack_sprite_atlas.py [ASSETS_DIR] [OUT]
"""
import os, re, struct, sys
from PIL import Image, ImageDraw, ImageFont, ImageStat

src = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser('~/dev/luminite/out/cs/assets/Images')
out = sys.argv[2] if len(sys.argv) > 2 else '/tmp/luminite_renders/sprites.atlas'
keep = re.compile(r'^(Tiles_\d+|Wall_\d+|NPC_\d+|Projectile_\d+|Item_\d+|Gore_\d+|Player_0_\d+|Player_Hair_\d+'
                  r'|Armor_(Head|Legs)_\d+|Armor/Armor_\d+|Tree_(Tops|Branches)_\d+|Liquid_\d+|Dust|Heart2?'
                  r'|Mana|Inventory_Back\d*|Sun|Moon_\d+|Background_\d+|Backgrounds/Underworld \d+|Extra_(39|58)|Chain\d*'
                  r'|WallOfFlesh|WallOfFlesh_Eye|NPC_Head_Boss_\d+|Wires|Flame_\d+)\.png$')
names = sorted(os.path.relpath(os.path.join(d, f), src) for d, _, fs in os.walk(src) for f in fs)
entries = []
for rel in names:
    if not keep.match(rel):
        continue
    im = Image.open(os.path.join(src, rel)).convert('RGBA')
    key = rel[:-4].replace('Armor/Armor_', 'Armor_Body_').replace('Backgrounds/Underworld ', 'Underworld_')
    entries.append((key, im))
font = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
for px in (9, 10, 16, 28, 44):
    f = ImageFont.truetype(font, px)
    asc, desc = f.getmetrics()
    for code in range(32, 127):
        # The cell is the advance, widened to the ink box: an advance-only
        # cell clipped overhanging ink (10 px 'x' lost its right column).
        l, _, r, _ = f.getbbox(chr(code))
        lpad = max(0, -l)
        w = max(1, int(round(f.getlength(chr(code)))), r) + lpad
        g = Image.new('RGBA', (w, asc + desc), (255, 255, 255, 0))
        d = ImageDraw.Draw(g)
        d.text((lpad, 0), chr(code), font=f, fill=(255, 255, 255, 255))
        entries.append(('glyph%d_%d' % (px, code), g))
os.makedirs(os.path.dirname(out), exist_ok=True)
head = bytearray(b'LATL' + struct.pack('<II', 1, len(entries)))
blob = bytearray()
for name, im in entries:
    raw = im.tobytes()
    a = im.getchannel('A').point(lambda v: 255 if v > 128 else 0)
    avg = [int(v) for v in ImageStat.Stat(im, a).mean[:3]] if a.getbbox() else [0, 0, 0]
    head += struct.pack('<48sHH4BQ', name.encode()[:47], im.width, im.height, *avg, 255, len(blob))
    blob += raw
with open(out + '.tmp', 'wb') as fh:  # rename: running renderers keep their mmapped copy
    fh.write(head)
    fh.write(blob)
os.replace(out + '.tmp', out)
print('packed entries=%d (sprites=%d glyphs=%d) bytes=%d -> %s' % (len(entries), len(entries) - 475, 475,
      len(head) + len(blob), out))
