"""make_gif.py FRAMES_DIR OUT.gif [every] [width]: tick_env frames to a GIF."""
import glob
import sys
from PIL import Image

d, out = sys.argv[1], sys.argv[2]
every = int(sys.argv[3]) if len(sys.argv) > 3 else 4
width = int(sys.argv[4]) if len(sys.argv) > 4 else 384
files = sorted(glob.glob(f"{d}/f*.ppm"))[::every]
frames = []
for f in files:
    im = Image.open(f).convert("RGB")
    h = int(im.height * width / im.width)
    frames.append(im.resize((width, h), Image.NEAREST).quantize(colors=64, method=Image.Quantize.MEDIANCUT))
frames[0].save(out, save_all=True, append_images=frames[1:], duration=50, loop=0, optimize=True)
print(out, len(frames), "frames")
