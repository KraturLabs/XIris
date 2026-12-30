r"""What a surface is made of, changed in the running XIris: the one command of the live material data (src/native/material_reload.cpp).

    python -I scripts\material-tables.py FOLDER MODEL:SURFACE sand           the texture there, as a whole
    python -I scripts\material-tables.py FOLDER MODEL:SURFACE A1-D8=stone    ... a part of it (more than one: A1-B2=4 C3=wood)
    python -I scripts\material-tables.py FOLDER MODEL:SURFACE                only says what it is now
    python -I scripts\material-tables.py FOLDER [--from TABLES]              only starts the folder
    python -I scripts\material-tables.py --test

FOLDER is the one a build made with scripts\Build.ps1 -ShaderReload watches (xiris\materials-live beside its d3d8.dll, or
native.material_reload in xiris.ini). It is started from this repository's tables (src\native; --from: another folder that
holds material-labels.bin and material_grids.inc). XIris writes drawn.txt there: every surface drawn so far, by its model
and its number in the model. A material is a name or its number: 0 none, 1 stone, 2 wood, 3 metal, 4 sand, 5 soil, 6 snow,
7 fabric, 8 paper, 9 vegetation, 10 ice, 11 ceramic, 12 water.

As a whole: a rule in material-labels.bin for every model in drawn.txt that shows this texture (--only-here: this model alone).
Where the texture has a grid, the cells it names win over the rule: change those by their area (A1-H8 is all of it).
A part: the picture seen as a sheet of 8 x 8 squares, columns A to H from its left (u 0 to 1), rows 1 to 8 from its top
(v 0 to 1); in material_grids.inc, for this picture wherever it is drawn. Cells no part names keep what they were; in a new
grid they are 0, the label's. --cells: in 32 x 32 cells instead, column.row from 0, as 0.0-15.31=stone.
When it is right, FOLDER's two files are the ones to put into src\native.
"""
import re
import struct
import sys
import time
from pathlib import Path

NAMES = 'none stone wood metal sand soil snow fabric paper vegetation ice ceramic water'.split()
FILES = LABELS, GRIDS = 'material-labels.bin', 'material_grids.inc'
HEAD = '// Reviewed stock and replacement artwork, keyed by top-mip content. Each digit is one 32 x 32 material cell.\n'
P, M64 = 0x100000001B3, (1 << 64) - 1


def kind(word):
    word = word.lower()
    if word in NAMES:
        return NAMES.index(word)
    if word.isdigit() and int(word) < len(NAMES):
        return int(word)
    sys.exit(f'no material "{word}": {", ".join(NAMES)}, or 0 to 12')


def model_rule(texture, model):
    """The key of a texture on one model alone (material_pack.cpp's find_surface)."""
    h = ((texture ^ 0xFF) * P) & M64
    for c in model.encode('latin1')[:16].ljust(16, b' '):
        h = ((h ^ c) * P) & M64
    return h


def read_labels(path):
    b = path.read_bytes()
    count = struct.unpack_from('<I', b, 4)[0] if b[:4] == b'XMLB' and len(b) >= 8 else -1
    if len(b) != 8 + 16 * count:
        sys.exit(f'{path} is no label table')
    v = struct.unpack_from(f'<{2 * count}Q', b, 8)
    return dict(zip(v[::2], v[1::2]))


def labels_bytes(table):
    return b'XMLB' + struct.pack('<I', len(table)) + b''.join(struct.pack('<QQ', k, table[k]) for k in sorted(table))


def read_grids(path):
    text = path.read_text('utf8')
    found = re.findall(r'\{0x([0-9a-fA-F]+)ull,\s*((?:"[0-9:;<]*"\s*)+)\}', text)
    grids = {int(k, 16): re.sub(r'[^0-9:;<]', '', body) for k, body in found}
    if not grids or len(found) != text.count('{') or any(len(g) != 1024 for g in grids.values()):
        sys.exit(f'{path} is no whole table of grids')
    return grids


def grids_bytes(grids):
    """material_grids.inc, byte for byte as the build's own is written (Windows' line ends)."""
    out = [HEAD]
    for k in sorted(grids):
        out.append('{0x%016xull,\n' % k + '\n'.join(f' "{grids[k][i:i + 32]}"' for i in range(0, 1024, 32)) + '},\n')
    return ''.join(out).replace('\n', '\r\n').encode('ascii')


def put(path, data):
    """In one step, so XIris never meets half a file; again where it is reading the old one just now."""
    new = path.with_name(path.name + '.new')
    new.write_bytes(data)
    for tries in range(50):
        try:
            new.replace(path)
            return
        except PermissionError:
            time.sleep(.02)
    sys.exit(f'{path} is held by another program')


def part(word, cells):
    """'A1-D8=stone' -> (the numbers of its cells among the 1024, the material)."""
    where, _, what = word.partition('=')
    ends = [e for e in where.split('-')]
    try:
        if cells:
            at = [tuple(map(int, e.split('.'))) for e in ends]
            size, step = 32, 1
        else:
            at = [('ABCDEFGH'.index(e[0].upper()), int(e[1:]) - 1) for e in ends]
            size, step = 8, 4
        assert len(at) in (1, 2) and all(len(a) == 2 and 0 <= a[0] < size and 0 <= a[1] < size for a in at)
    except (ValueError, IndexError, AssertionError):
        sys.exit(f'no part "{word}": A1-D8=stone (columns A to H, rows 1 to 8)' + (', with --cells 0.0-15.31=stone' if cells else ''))
    (x0, y0), (x1, y1) = at[0], at[-1]
    x0, x1, y0, y1 = min(x0, x1) * step, (max(x0, x1) + 1) * step, min(y0, y1) * step, (max(y0, y1) + 1) * step
    return [y * 32 + x for y in range(y0, y1) for x in range(x0, x1)], kind(what)


def drawn(folder):
    path = folder / 'drawn.txt'
    if not path.exists():
        sys.exit(f'no {path}: XIris writes it once it runs with this folder (a build made with scripts\\Build.ps1 -ShaderReload)')
    rows = []
    for line in path.read_text('latin1').splitlines()[1:]:
        model, surface, texture, picture, original, *_ = line.split('\t')
        rows.append((model.strip(), int(surface), int(texture, 16), int(picture, 16), int(original, 16)))
    return rows


def main(a):
    flags = {f for f in a if f in ('--only-here', '--cells')}
    a = [x for x in a if x not in flags]
    source = Path(__file__).resolve().parent.parent / 'src' / 'native'
    if '--from' in a:
        i = a.index('--from')
        source = Path(a[i + 1])
        del a[i:i + 2]
    if not a or a[0].startswith('-'):
        sys.exit(__doc__)
    folder, words = Path(a[0]), a[1:]
    folder.mkdir(parents=True, exist_ok=True)
    for name in FILES:
        if not (folder / name).exists():
            put(folder / name, (source / name).read_bytes())
            print(f'{name}: from {source}')
    if not words:
        return
    model, _, surface = words[0].rpartition(':')
    rows = drawn(folder)
    here = {r[2:] for r in rows if r[0] == model and str(r[1]) == surface}
    if len(here) != 1:
        near = sorted({f'{r[0]}:{r[1]}' for r in rows if r[0] == model}) or sorted({r[0] for r in rows})
        sys.exit(f'{len(here)} surfaces "{words[0]}" in drawn.txt (MODEL:SURFACE); there are: ' + ' '.join(near))
    (texture, picture, original), = here
    labels, grids = read_labels(folder / LABELS), read_grids(folder / GRIDS)
    users = sorted({r[0] for r in rows if r[2] == texture})
    rule = lambda m: labels.get(model_rule(texture, m), labels.get(texture, 0))
    tell = lambda m: NAMES[rule(m)] if rule(m) < len(NAMES) else str(rule(m))
    print(f'texture {texture:016x}, picture {picture:016x}' + (f' made from {original:016x}' if original != picture else ''))
    print('its label now: ' + ', '.join(f'{m} {tell(m)}' for m in users))
    # A grid of the picture itself goes before its original's (material_maps.cpp's material_grid_tile). A new one goes under
    # the original's key, so it holds with other artwork too.
    key = picture if picture in grids else original
    parts = [w for w in words[1:] if '=' in w]
    whole = [w for w in words[1:] if '=' not in w]
    if key in grids:
        there = sorted(set(grids[key]))
        print(f'it has a grid ({key:016x}): ' + ', '.join(f'{grids[key].count(c)} {NAMES[ord(c) - 48]}' for c in there) + ' of 1024 cells')
    if len(whole) > 1:
        sys.exit('one material as a whole, or parts as A1-D8=stone')
    if whole:
        what = kind(whole[0])
        for m in [model] if '--only-here' in flags else users:
            labels[model_rule(texture, m)] = what
        put(folder / LABELS, labels_bytes(labels))
        print(f'{LABELS}: {NAMES[what]} on ' + (model if '--only-here' in flags else ', '.join(users)))
        if key in grids and set(grids[key]) != {'0'}:
            print('its grid still says otherwise for the cells above: A1-H8=' + NAMES[what] + ' changes them all')
    if parts:
        cells = list(grids.get(key, '0' * 1024))
        for w in parts:
            at, what = part(w, '--cells' in flags)
            for i in at:
                cells[i] = chr(48 + what)
        grids[key] = ''.join(cells)
        put(folder / GRIDS, grids_bytes(grids))
        print(f'{GRIDS}: {key:016x} ' + ' '.join(parts))


def test():
    import tempfile
    native = Path(__file__).resolve().parent.parent / 'src' / 'native'
    # Both tables read and written again are the same bytes (the text's line ends as Windows has them: git may have changed them).
    assert labels_bytes(read_labels(native / LABELS)) == (native / LABELS).read_bytes()
    assert grids_bytes(read_grids(native / GRIDS)) == (native / GRIDS).read_bytes().replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
    assert model_rule(0x1234, 'fixture') == 0x137c37988b5ec8a2   # (tests/material-maps-test.cpp's)
    at, what = part('B1-A2=stone', False)
    assert what == 1 and len(at) == 64 and at[0] == 0 and at[-1] == 7 * 32 + 7
    assert part('31.31=12', True) == ([1023], 12)
    with tempfile.TemporaryDirectory() as t:
        main([t])
        (Path(t) / 'drawn.txt').write_text('model\tsurface\ttexture\tpicture\toriginal\tlabel\tgrid\n'
                                     'one\t0\t0000000000001234\t0000000000000007\t0000000000000005\t0\t-\n'
                                     'two\t3\t0000000000001234\t0000000000000007\t0000000000000005\t0\t-\n')
        labels, grids = read_labels(Path(t) / LABELS), read_grids(Path(t) / GRIDS)
        main([t, 'one:0', 'sand'])
        assert read_labels(Path(t) / LABELS) == {**labels, model_rule(0x1234, 'one'): 4, model_rule(0x1234, 'two'): 4}
        main([t, 'two:3', 'stone', '--only-here'])
        assert read_labels(Path(t) / LABELS) == {**labels, model_rule(0x1234, 'one'): 4, model_rule(0x1234, 'two'): 1}
        main([t, 'one:0', 'A1-D8=wood', 'H8=water'])
        now = read_grids(Path(t) / GRIDS)
        assert now.pop(5) == ('2' * 16 + '0' * 16) * 28 + ('2' * 16 + '0' * 12 + '<' * 4) * 4 and now == grids
    print('material tables: ok')


if __name__ == '__main__':
    test() if sys.argv[1:] == ['--test'] else main(sys.argv[1:])
