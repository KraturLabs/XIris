"""The material maps' names file: lets a texture that an HD pack replaced find the map made for the game's own.

    python -I scripts\\material-names.py GAME_FOLDER PACK_FOLDER [--check OVERLAY_FOLDER]

Vana Client's material pack finds a texture's maps by its picture's bytes, so a texture an HD pack (XIPivot) replaced finds
none. This reads the game's own DAT files and writes PACK_FOLDER\\xiris-names.bin: for each texture the pack has maps for,
its identity as the renderer reads it from the game's memory (src/native/scenery_assets.cpp's texture identity: its 16
character name, then its own 4 character tag and its folders' tags, innermost first, up to the file's top), hashed, and
the map it gets. An identity two different maps share is left out. --check OVERLAY_FOLDER: how many of an HD pack's world
and gear textures would then find a map (the right one: the game's texture of the same file and identity).
Format: "XMNM", u32 count, count x (u64 identity hash, u64 map key), sorted by hash.
"""
import argparse
import collections
import os
import struct
import sys

M64 = (1 << 64) - 1
P = 0x100000001B3


def fnv(data, h=0xCBF29CE484222325):
    for b in data:
        h = ((h ^ b) * P) & M64
    return h


def content_key(w, h, tag, data):
    """Vana Client's Texture::content_key (src/native/material_pack.cpp's material_key)."""
    x = ((0xCBF29CE484222325 ^ ((w << 32) | h)) * P) & M64
    x = ((x ^ tag) * P) & M64
    n = len(data) // 8
    for v in struct.unpack_from(f'<{n}Q', data):
        x = ((x ^ v) * P) & M64
    x = ((x ^ (x >> 30)) * 0xBF58476D1CE4E5B9) & M64
    x = ((x ^ (x >> 27)) * 0x94D049BB133111EB) & M64
    return x ^ (x >> 31)


def key_of(p):
    """The pack's key of an IMG chunk's top level (DXT1 and DXT3 only, as the renderer keys them), or None."""
    if len(p) < 69 or p[0] != 0xA1:
        return None
    w, h = struct.unpack_from('<II', p, 21)
    kind, size = bytes(p[57:61]), struct.unpack_from('<I', p, 61)[0]
    blocks = ((w + 3) // 4) * ((h + 3) // 4)
    if not (0 < w <= 4096 and 0 < h <= 4096):
        return None
    if kind == b'1TXD' and size >= blocks * 8 and len(p) >= 69 + blocks * 8:
        return content_key(w, h, 1, bytes(p[69:69 + blocks * 8]))
    if kind == b'3TXD' and size >= blocks * 16 and len(p) >= 69 + blocks * 16:
        d = bytearray(p[69:69 + blocks * 16])
        for b0 in range(0, len(d), 16):   # PS2 alpha: each 4-bit value doubled
            for i in range(b0, b0 + 8):
                v = d[i]
                d[i] = min((v & 15) * 2, 15) | (min((v >> 4) * 2, 15) << 4)
        return content_key(w, h, 2, bytes(d))
    return None


def textures(path):
    """(identity hash, IMG payload) of each picture in a DAT file, its folders tracked as texture_catalog.cpp does."""
    data = open(path, 'rb').read()
    folders, off = [], 0
    while len(data) - off >= 16:
        tag, flags = struct.unpack_from('<4sI', data, off)
        length = ((flags >> 7) & 0x7FFFF) * 16
        if length < 16 or length > len(data) - off:
            return   # (not a file of chunks)
        kind = flags & 127
        if kind == 1:
            folders.append(tag)
        elif kind == 0 and folders:
            folders.pop()
        elif kind == 0x20 and length >= 16 + 69:
            p = memoryview(data)[off + 16:off + length]
            yield fnv(bytes(p[1:17]) + tag + b''.join(reversed(folders))), p
        off += length


def dats(root):
    for r, _, fs in os.walk(root):
        for f in fs:
            if f.upper().endswith('.DAT'):
                yield os.path.relpath(os.path.join(r, f), root).upper()


def main():
    a = argparse.ArgumentParser()
    a.add_argument('game')
    a.add_argument('pack')
    a.add_argument('--check')
    o = a.parse_args()
    raw = open(os.path.join(o.pack, 'index.bin'), 'rb').read()
    if raw[:4] != b'VMIX':
        sys.exit('no material pack index in ' + o.pack)
    n = struct.unpack_from('<I', raw, 4)[0]
    index = {struct.unpack_from('<Q', raw, 8 + 16 * i)[0]: struct.unpack_from('<Q', raw, 16 + 16 * i)[0] for i in range(n)}
    maps, truth = collections.defaultdict(set), {}
    files = list(dats(o.game))
    for i, rel in enumerate(files):
        if i % 5000 == 0:
            print(f'{i}/{len(files)} files', file=sys.stderr, flush=True)
        for ident, p in textures(os.path.join(o.game, rel)):
            k = key_of(p)
            if k is not None and k in index:
                maps[ident].add(index[k])
                truth[(rel, ident)] = index[k]
    names = sorted((ident, next(iter(m))) for ident, m in maps.items() if len(m) == 1)
    shared = sum(len(m) > 1 for m in maps.values())
    out = os.path.join(o.pack, 'xiris-names.bin')
    with open(out + '.tmp', 'wb') as f:
        f.write(b'XMNM' + struct.pack('<I', len(names)))
        for ident, m in names:
            f.write(struct.pack('<QQ', ident, m))
    os.replace(out + '.tmp', out)
    print(f'{out}: {len(names)} identities ({shared} shared by different maps, left out)')
    if o.check:
        found = dict(names)
        stats = collections.Counter()
        for rel in dats(o.check):
            for ident, p in textures(os.path.join(o.check, rel)):
                cat = bytes(p[1:9]).decode('latin-1').strip()
                if cat not in ('model', 'ship', 'ship_f', 'tim', 'timws'):
                    continue
                k = key_of(p)
                if k is not None and k in index:
                    stats['found by its picture'] += 1
                elif (rel, ident) not in truth:
                    stats['no map for the game\'s own texture'] += 1
                elif ident not in found:
                    stats['identity shared: none'] += 1
                else:
                    stats['found by identity, right' if found[ident] == truth[(rel, ident)] else 'found by identity, WRONG'] += 1
        print('check:', dict(stats))


if __name__ == '__main__':
    main()
