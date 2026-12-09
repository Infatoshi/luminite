#!/usr/bin/env python3
"""Frame-locked 1080p60 video wall from up to 16 terraria_render clips.

  scripts/make_mosaic.py --out WALL.mp4 [--layout grid|split] [--labels a,b,...]
      [--borders c1,c2,...] [--left-title T --right-title T] [--title T]
      CLIP1.mp4 ... CLIP16.mp4

grid : 4x4 wall (clip i at row i // 4, column i % 4).
split: 2x4 versus 2x4: clips 1-8 fill the left two columns, 9-16 the right two,
       with a vertical divider and a dedicated 56 px dark top header bar so
       group titles never overlap gameplay pixels, boss bars, or cell footers.

When a header bar is active (split mode or any title provided), each cell is
448x252 (exact 16:9) inside a 1920x1080 frame with clean dark gutters and thin
borders. When no header is active in grid mode, cells pack 4x4 at 480x270.
Every clip is forced to 60 fps, scaled nearest-neighbour, and held on its last
frame (tpad clone) until the longest clip ends, so all panels stay tick-locked.
"""
import argparse
import json
import subprocess
import sys

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
OUT_W, OUT_H = 1920, 1080
HEADER_H = 56


def esc(t):
    return t.replace('\\', '\\\\').replace(':', '\\:').replace("'", '\u2019').replace(',', '\\,')


def duration(path):
    out = subprocess.run(
        ['ffprobe', '-v', 'error', '-show_entries', 'format=duration', '-of', 'json', path],
        check=True, capture_output=True, text=True,
    ).stdout
    return float(json.loads(out)['format']['duration'])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('clips', nargs='+')
    ap.add_argument('--out', required=True)
    ap.add_argument('--layout', choices=['grid', 'split'], default='grid')
    ap.add_argument('--labels', default='')
    ap.add_argument('--borders', default='')
    ap.add_argument('--title', default='')
    ap.add_argument('--left-title', default='')
    ap.add_argument('--right-title', default='')
    ap.add_argument('--crf', type=int, default=16)
    a = ap.parse_args()
    if len(a.clips) > 16:
        sys.exit('at most 16 clips')
    labels = a.labels.split(',') if a.labels else []
    borders = a.borders.split(',') if a.borders else []
    secs = max(duration(c) for c in a.clips)

    has_header = (a.layout == 'split') or bool(a.title or a.left_title or a.right_title)
    if has_header:
        # Exact 16:9 cells (448x252) beneath a dedicated 56 px dark header bar.
        # Height: 56 header + 2 top + 4*252 + 3*4 row gaps + 2 bottom = 1080.
        tw, th = 448, 252
        row_ys = [HEADER_H + 2 + r * (th + 4) for r in range(4)]
        if a.layout == 'split':
            # Width: 24 + 448 + 16 + 448 + 20 + [8 divider] + 20 + 448 + 16 + 448 + 24 = 1920.
            col_xs = [24, 24 + tw + 16, 960 + 24, 960 + 24 + tw + 16]
        else:
            # Width: 28 + 448 + 24 + 448 + 24 + 448 + 24 + 448 + 28 = 1920.
            col_xs = [28 + c * (tw + 24) for c in range(4)]
    else:
        tw, th = 480, 270
        col_xs = [c * tw for c in range(4)]
        row_ys = [r * th for r in range(4)]

    args, chains = [], []
    for i in range(16):
        if i < len(a.clips):
            args += ['-i', a.clips[i]]
            src = '[%d:v]' % i
            f = (
                '%sfps=60,scale=%d:%d:flags=neighbor,setsar=1,'
                'tpad=stop_mode=clone:stop=-1,trim=duration=%.3f'
                % (src, tw, th, secs)
            )
        else:
            f = 'color=c=0x0b0f17:s=%dx%d:r=60:d=%.3f' % (tw, th, secs)
        if i < len(borders) and borders[i]:
            f += ',drawbox=x=0:y=0:w=iw:h=ih:t=3:color=%s' % borders[i]
        else:
            f += ',drawbox=x=0:y=0:w=iw:h=ih:t=1:color=0x263248'
        if i < len(labels) and labels[i]:
            # Top-center badge sits cleanly between top-left hotbar and top-right hearts.
            f += (
                ",drawtext=fontfile=%s:text='%s':x=(w-tw)/2:y=4:fontsize=13:fontcolor=0xf1f5f9:"
                "box=1:boxcolor=0x0b0f17@0.78:boxborderw=3"
                % (FONT, esc(labels[i]))
            )
        chains.append(f + '[t%d]' % i)

    if a.layout == 'grid':
        order = list(range(16))
    else:
        # Left 8 clips fill columns 0-1, right 8 clips fill columns 2-3.
        order = [0] * 16
        for k in range(8):
            order[(k // 2) * 4 + (k % 2)] = k
            order[(k // 2) * 4 + 2 + (k % 2)] = 8 + k

    if has_header:
        # Compose onto a dark 1920x1080 slate canvas so header and gutters are crisp and uniform.
        chains.append('color=c=0x0b0f17:s=%dx%d:r=60:d=%.3f[bg0]' % (OUT_W, OUT_H, secs))
        prev = '[bg0]'
        for p in range(16):
            cx = col_xs[p % 4]
            cy = row_ys[p // 4]
            nxt = '[c%d]' % p
            chains.append('%s[t%d]overlay=x=%d:y=%d:shortest=0%s' % (prev, order[p], cx, cy, nxt))
            prev = nxt
        # Dedicated 56 px dark header bar + crisp separator rule.
        post = prev + 'drawbox=x=0:y=0:w=%d:h=%d:t=fill:color=0x111827' % (OUT_W, HEADER_H)
        post += ',drawbox=x=0:y=%d:w=%d:h=2:t=fill:color=0x334155' % (HEADER_H - 2, OUT_W)
        if a.layout == 'split':
            post += ',drawbox=x=%d:y=0:w=4:h=%d:t=fill:color=0x94a3b8' % (OUT_W // 2 - 2, OUT_H)
            for title, x_expr, col in (
                (a.left_title, '(w/2-tw)/2', '0xf8fafc'),
                (a.right_title, 'w/2+(w/2-tw)/2', '0xf8fafc'),
            ):
                if title:
                    post += (
                        ",drawtext=fontfile=%s:text='%s':x=%s:y=(%d-th)/2:fontsize=26:fontcolor=%s"
                        % (FONT, esc(title), x_expr, HEADER_H - 2, col)
                    )
        elif a.title:
            post += (
                ",drawtext=fontfile=%s:text='%s':x=(w-tw)/2:y=(%d-th)/2:fontsize=26:fontcolor=0xf8fafc"
                % (FONT, esc(a.title), HEADER_H - 2)
            )
        chains.append(post + '[v]')
    else:
        layout = '|'.join('%d_%d' % (col_xs[p % 4], row_ys[p // 4]) for p in range(16))
        stack = ''.join('[t%d]' % order[p] for p in range(16)) + 'xstack=inputs=16:layout=%s' % layout
        chains.append(stack + '[v]')

    graph = ';'.join(chains)
    cmd = (
        ['ffmpeg', '-loglevel', 'error', '-y']
        + args
        + [
            '-filter_complex', graph,
            '-map', '[v]',
            '-r', '60',
            '-c:v', 'libx264',
            '-preset', 'medium',
            '-crf', str(a.crf),
            '-pix_fmt', 'yuv420p',
            '-movflags', '+faststart',
            '-t', '%.3f' % secs,
            a.out,
        ]
    )
    subprocess.run(cmd, check=True)
    print(
        'mosaic layout=%s header=%d cell=%dx%d clips=%d seconds=%.2f -> %s'
        % (a.layout, HEADER_H if has_header else 0, tw, th, len(a.clips), secs, a.out)
    )
    return 0


if __name__ == '__main__':
    sys.exit(main())
