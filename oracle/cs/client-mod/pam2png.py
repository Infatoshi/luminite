"""Convert render-bench .pam dumps to .png (composited over dark grey for RTs with alpha)."""
import sys
from pathlib import Path
from PIL import Image
for f in sys.argv[1:]:
    p = Path(f)
    data = p.read_bytes()
    end = data.index(b"ENDHDR\n") + 7
    hdr = dict(l.split(" ", 1) for l in data[:end].decode().splitlines()[1:-1])
    w, h = int(hdr["WIDTH"]), int(hdr["HEIGHT"])
    im = Image.frombytes("RGBA", (w, h), data[end:end + w * h * 4])
    im.save(p.with_suffix(".png"))
    print(p.with_suffix(".png"), w, h)
