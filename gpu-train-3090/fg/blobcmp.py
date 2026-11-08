# blobcmp.py A B: how far blob B is from blob A (tiles, private blocks, shared tree, sim)
import sys, struct, numpy as np
def load(p):
    f = open(p, 'rb'); d = {}
    magic, simb, w, h = struct.unpack('<IIii', f.read(16)); tb = struct.unpack('<5I', f.read(20))
    d['dims'] = (w, h); d['sim'] = np.frombuffer(f.read(simb), np.uint8)
    d['arr'] = [np.frombuffer(f.read(w * h * tb[k]), np.uint8).reshape(w * h, tb[k]) for k in range(5)]
    np_, = struct.unpack('<i', f.read(4)); d['pools'] = []
    for _ in range(np_):
        pid, sz = struct.unpack('<iQ', f.read(12)); d['pools'].append((pid, f.read(sz)))
    t = struct.unpack('<12Q', f.read(96))
    d['arena_lo'], d['arena_used'], bin_lo, bin_hi, ck_addr, ck_bytes, d['sim_addr'] = t[:7]
    d['ck'] = f.read(ck_bytes); f.read(bin_hi - bin_lo)
    d['arena'] = np.frombuffer(f.read(d['arena_used']), np.uint8)
    d['priv'] = None; d['simg'] = None
    while True:
        m = f.read(4)
        if len(m) < 4: break
        m, = struct.unpack('<I', m)
        if m == 0x48434f54: f.read(8); n, = struct.unpack('<Q', f.read(8)); f.read(n)
        elif m == 0x4b4c4250: n, = struct.unpack('<Q', f.read(8)); d['priv'] = np.frombuffer(f.read(16 * n), np.int64).reshape(n, 2)
        elif m == 0x474d4953: n, = struct.unpack('<Q', f.read(8)); d['simg'] = np.frombuffer(f.read(n), np.uint8)
        elif m == 0x4645524c: f.read(4); n, = struct.unpack('<Q', f.read(8)); f.seek(n, 1)
        else: raise SystemExit('unknown section %08x' % m)
    return d
A, B = load(sys.argv[1]), load(sys.argv[2])
print('dims', A['dims'], B['dims'])
tiles = np.zeros(A['arr'][0].shape[0], bool)
for k, nm in enumerate(['type', 'wall', 'liquid', 'vis', 'state']):
    dk = np.any(A['arr'][k] != B['arr'][k], axis=1); tiles |= dk
    print(f'tiles differing in {nm}: {int(dk.sum())}')
print('tiles differing in any layer:', int(tiles.sum()))
print('arena used', A['arena_used'], B['arena_used'])
pa, pb = A['priv'], B['priv']
print('private blocks', None if pa is None else len(pa), None if pb is None else len(pb),
      'same layout' if pa is not None and pb is not None and pa.shape == pb.shape and (pa == pb).all() else 'DIFFERENT layout')
if A['arena_used'] == B['arena_used']:
    wa = A['arena'][: len(A['arena']) // 8 * 8].view(np.uint64).astype(np.int64)
    wb = B['arena'][: len(B['arena']) // 8 * 8].view(np.uint64).astype(np.int64)
    ina = (wa >= A['arena_lo']) & (wa < A['arena_lo'] + A['arena_used'])
    inb = (wb >= B['arena_lo']) & (wb < B['arena_lo'] + B['arena_used'])
    na = np.where(ina, wa - A['arena_lo'], wa); nb = np.where(inb, wb - B['arena_lo'], wb)
    diff = na != nb
    priv = np.zeros(len(wa), bool)
    if pa is not None:
        for lo, hi in pa: priv[lo // 8:(hi + 7) // 8] = True
    print(f'arena words differing (arena pointers normalized): {int(diff.sum())}, outside private blocks: {int((diff & ~priv).sum())}')
    idx = np.nonzero(diff & ~priv)[0]
    if len(idx): print('  first shared differing offsets:', [hex(int(i) * 8) for i in idx[:10]])
print('sim granules changed', None if A['simg'] is None else int(A['simg'].sum()), None if B['simg'] is None else int(B['simg'].sum()),
      'same' if A['simg'] is not None and B['simg'] is not None and (A['simg'] == B['simg']).all() else 'different')
print('pools', [(p, len(b)) for p, b in A['pools']], [(p, len(b)) for p, b in B['pools']])
