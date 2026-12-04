#!/usr/bin/env python3
"""Frame-locked 1080p60 video wall from up to 16 terraria_render clips.

  scripts/make_mosaic.py --out WALL.mp4 [--layout grid|split] [--labels a,b,...]
      [--borders c1,c2,...] [--left-title T --right-title T] CLIP1.mp4 ... CLIP16.mp4

grid : 4x4 wall, 480x270 per tile (clip i at row i // 4, column i % 4).
split: 2x4 versus 2x4: clips 1-8 fill the left two columns, 9-16 the right
       two, with a divider and one title per side (before/after RL, etc.).
Every clip is forced to 60 fps, scaled nearest-neighbour, and held on its
last frame (tpad clone) until the longest clip ends, so all panels stay on
the same tick. Missing slots are black. Borders are ffmpeg colour names per
tile (e.g. red for a defeat, gold for a kill). Labels use DejaVu Sans Bold.
Video only (mix audio afterwards with scripts/mix_terraria_sfx.py if needed).
"""
import argparse
import json
import subprocess
import sys

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
TW, TH = 480, 270


def esc(t):
    return t.replace('\\', '\\\\').replace(':', '\\:').replace("'", "’").replace(',', '\\,')


def duration(path):
    out = subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'format=duration', '-of', 'json', path],
                         check=True, capture_output=True, text=True).stdout
    return float(json.loads(out)['format']['duration'])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('clips', nargs='+')
    ap.add_argument('--out', required=True)
    ap.add_argument('--layout', choices=['grid', 'split'], default='grid')
    ap.add_argument('--labels', default='')
    ap.add_argument('--borders', default='')
    ap.add_argument('--left-title', default='')
    ap.add_argument('--right-title', default='')
    ap.add_argument('--crf', type=int, default=16)
    a = ap.parse_args()
    if len(a.clips) > 16:
        sys.exit('at most 16 clips')
    labels = a.labels.split(',') if a.labels else []
    borders = a.borders.split(',') if a.borders else []
    secs = max(duration(c) for c in a.clips)

    args, chains = [], []
    for i in range(16):
        if i < len(a.clips):
            args += ['-i', a.clips[i]]
            src = '[%d:v]' % i
            f = ('%sfps=60,scale=%d:%d:flags=neighbor,setsar=1,tpad=stop_mode=clone:stop=-1,trim=duration=%.3f'
                 % (src, TW, TH, secs))
        else:
            f = 'color=c=black:s=%dx%d:r=60:d=%.3f' % (TW, TH, secs)
        if i < len(borders) and borders[i]:
            f += ',drawbox=x=0:y=0:w=iw:h=ih:t=6:color=%s' % borders[i]
        else:
            f += ',drawbox=x=0:y=0:w=iw:h=ih:t=2:color=0x1c2333'
        if i < len(labels) and labels[i]:
            f += (",drawtext=fontfile=%s:text='%s':x=10:y=8:fontsize=18:fontcolor=white:"
                  "box=1:boxcolor=black@0.55:boxborderw=4" % (FONT, esc(labels[i])))
        chains.append(f + '[t%d]' % i)
    if a.layout == 'grid':
        order = list(range(16))
    else:  # left 8 in columns 0-1, right 8 in columns 2-3
        order = [0] * 16
        for k in range(8):
            order[(k // 2) * 4 + (k % 2)] = k
            order[(k // 2) * 4 + 2 + (k % 2)] = 8 + k
    layout = '|'.join('%d_%d' % ((p % 4) * TW, (p // 4) * TH) for p in range(16))
    stack = ''.join('[t%d]' % order[p] for p in range(16)) + 'xstack=inputs=16:layout=%s' % layout
    if a.layout == 'split':
        stack += ',drawbox=x=%d:y=0:w=8:h=ih:t=fill:color=white' % (2 * TW - 4)
        for title, x in ((a.left_title, '(w/2-tw)/2'), (a.right_title, 'w/2+(w/2-tw)/2')):
            if title:
                stack += (",drawtext=fontfile=%s:text='%s':x=%s:y=h-th-14:fontsize=34:fontcolor=white:"
                          "box=1:boxcolor=black@0.6:boxborderw=8" % (FONT, esc(title), x))
    graph = ';'.join(chains) + ';' + stack + '[v]'
    cmd = (['ffmpeg', '-loglevel', 'error', '-y'] + args +
           ['-filter_complex', graph, '-map', '[v]', '-r', '60', '-c:v', 'libx264', '-preset', 'medium',
            '-crf', str(a.crf), '-pix_fmt', 'yuv420p', '-movflags', '+faststart', '-t', '%.3f' % secs, a.out])
    subprocess.run(cmd, check=True)
    print('mosaic layout=%s clips=%d seconds=%.2f -> %s' % (a.layout, len(a.clips), secs, a.out))
    return 0


if __name__ == '__main__':
    sys.exit(main())
