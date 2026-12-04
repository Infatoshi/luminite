#!/usr/bin/env python3
"""Mix Terraria's own WAV sound effects onto a rendered video.

Reads the "tick<TAB>sound<TAB>volume<TAB>pan" cues that hellstone's
terraria_render writes (--sfx-out), places each WAV from the restored asset
tree (out/cs/assets/Sounds, gitignored) at sample tick * 735 (44.1 kHz at
60 ticks/s) on a stereo bus with constant-power pan, soft-clips the bus and
muxes it as AAC 192 kbps next to the untouched H.264 stream.

  uv run --with numpy scripts/mix_terraria_sfx.py --video IN.mp4 --sfx CUES.tsv \
      --out OUT.mp4 [--sounds DIR] [--first-tick 1] [--gain 0.8]

--first-tick is the tick shown on video frame 0 (terraria_render emits tick 1
first unless --start-tick moved it). Repeats of one sound within 3 ticks are
dropped (the game's own SoundEngine limits instance spam the same way).
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
import wave

import numpy as np

RATE = 44100
PER_TICK = RATE // 60  # 735


def load_wav(path, cache):
    if path in cache:
        return cache[path]
    with wave.open(path, 'rb') as w:
        ch, sw, sr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if sw == 2:
        a = np.frombuffer(raw, '<i2').astype(np.float32) / 32768.0
    elif sw == 1:
        a = (np.frombuffer(raw, 'u1').astype(np.float32) - 128.0) / 128.0
    else:
        raise SystemExit('unsupported sample width %d in %s' % (sw, path))
    a = a.reshape(-1, ch)
    if ch == 1:
        a = np.repeat(a, 2, axis=1)
    a = a[:, :2]
    if sr != RATE:
        t = np.arange(0, len(a) * RATE / sr) * sr / RATE
        a = np.stack([np.interp(t, np.arange(len(a)), a[:, c]) for c in range(2)], axis=1)
    cache[path] = a.astype(np.float32)
    return cache[path]


def probe_seconds(video):
    out = subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'format=duration', '-of', 'json',
                          video], check=True, capture_output=True, text=True).stdout
    return float(json.loads(out)['format']['duration'])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--video', required=True)
    ap.add_argument('--sfx', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--sounds', default=os.path.expanduser('~/dev/luminite/out/cs/assets/Sounds'))
    ap.add_argument('--first-tick', type=int, default=1)
    ap.add_argument('--gain', type=float, default=0.8)
    a = ap.parse_args()

    secs = probe_seconds(a.video)
    bus = np.zeros((int(secs * RATE) + RATE, 2), np.float32)
    cache, last, placed, missing = {}, {}, 0, set()
    for line in open(a.sfx):
        if not line.strip() or line.startswith('#'):
            continue
        tick, name, vol, pan = line.rstrip('\n').split('\t')
        tick, vol, pan = int(tick), float(vol), float(pan)
        if tick - last.get(name, -99) < 3:
            continue
        last[name] = tick
        path = os.path.join(a.sounds, name + '.wav')
        if not os.path.exists(path):
            missing.add(name)
            continue
        snd = load_wav(path, cache)
        at = (tick - a.first_tick) * PER_TICK
        if at < 0 or at >= len(bus):
            continue
        th = (pan + 1.0) * np.pi / 4.0
        g = np.array([np.cos(th), np.sin(th)], np.float32) * np.sqrt(2.0) * vol * a.gain
        n = min(len(snd), len(bus) - at)
        bus[at:at + n] += snd[:n] * g
        placed += 1
    bus = np.tanh(bus * 1.1) / np.tanh(1.1)  # soft clip
    pcm = (np.clip(bus, -1, 1) * 32767).astype('<i2')
    with tempfile.TemporaryDirectory() as td:
        wav = os.path.join(td, 'mix.wav')
        with wave.open(wav, 'wb') as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(pcm.tobytes())
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', a.video, '-i', wav, '-map', '0:v:0',
                        '-map', '1:a:0', '-c:v', 'copy', '-c:a', 'aac', '-b:a', '192k', '-ar', str(RATE),
                        '-t', '%.3f' % secs, '-movflags', '+faststart', a.out], check=True)
    peak = float(np.abs(bus).max()) if len(bus) else 0.0
    print('mixed cues=%d sounds=%d peak=%.3f seconds=%.2f -> %s%s' % (
        placed, len(cache), peak, secs, a.out, (' missing=' + ','.join(sorted(missing))) if missing else ''))
    return 0


if __name__ == '__main__':
    sys.exit(main())
