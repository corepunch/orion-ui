#!/usr/bin/env python3
"""<model> loads glTF and GLB files, draws their texture and refuses broken ones.

    python3 apps/scener/tests/test_model.py scener-binary [--no-render]

Rendering needs a graphical session.
"""
import json, os, struct, subprocess, sys, tempfile, zlib
from pathlib import Path

BIN, RENDER = sys.argv[1], '--no-render' not in sys.argv
HEAD = '<camera name="C" pos="0 0 300" look="0 0 0" ortho="100"/><sun dir="0 -1 -1"/>'


def png(rows):
    """An RGB PNG from rows of (r, g, b)."""
    raw = b''.join(b'\0' + b''.join(bytes(p) for p in row) for row in rows)
    chunk = lambda tag, data: struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', len(rows[0]), len(rows), 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b'')


def unpng(path):
    """Pixels of an 8-bit RGB or RGBA PNG."""
    data = Path(path).read_bytes()
    w, h, _, kind = struct.unpack('>IIBB', data[16:26])
    n, at, packed = {2: 3, 6: 4}[kind], 8, b''
    while at < len(data):
        size, tag = struct.unpack('>I4s', data[at:at + 8])
        if tag == b'IDAT': packed += data[at + 8:at + 8 + size]
        at += size + 12
    raw, rows, last = zlib.decompress(packed), [], bytes(w * n)
    for y in range(h):
        kind, line = raw[y * (w * n + 1)], bytearray(raw[y * (w * n + 1) + 1:(y + 1) * (w * n + 1)])
        for i in range(w * n):
            a, b, c = line[i - n] if i >= n else 0, last[i], last[i - n] if i >= n else 0
            p = a + b - c
            paeth = min((a, b, c), key=lambda v: abs(p - v))
            line[i] = (line[i] + (0, a, b, (a + b) // 2, paeth)[kind]) & 255
        rows.append(line); last = line
    return lambda x, y: tuple(rows[y][x * n:x * n + 3])


QUAD = [(-.5, -.5, 0), (.5, -.5, 0), (.5, .5, 0), (-.5, .5, 0)]
RED, GREEN, BLUE, WHITE = (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255)


def quad(grey=None, skin=False, normals=True):
    """A one-metre quad facing +Z with a 2 by 2 image: red, green over blue, white. (document, binary)"""
    blob, views, accessors = b'', [], []

    def add(data, kind=None, component=5126, count=0):
        nonlocal blob
        blob += bytes(-len(blob) % 4)
        views.append(dict(buffer=0, byteOffset=len(blob), byteLength=len(data))); blob += data
        if kind: accessors.append(dict(bufferView=len(views) - 1, componentType=component, count=count, type=kind)); return len(accessors) - 1
        return len(views) - 1

    floats = lambda rows: struct.pack(f'<{sum(map(len, rows))}f', *(v for r in rows for v in r))
    at = dict(POSITION=add(floats(QUAD), 'VEC3', count=4), TEXCOORD_0=add(floats([(0, 1), (1, 1), (1, 0), (0, 0)]), 'VEC2', count=4))
    accessors[0].update(min=[-.5, -.5, 0], max=[.5, .5, 0])
    if normals: at['NORMAL'] = add(floats([(0, 0, 1)] * 4), 'VEC3', count=4)
    if grey is not None: at['COLOR_0'] = add(floats([(grey, grey, grey, 1)] * 4), 'VEC4', count=4)
    if skin:
        at['JOINTS_0'] = add(bytes(16), 'VEC4', 5121, 4)
        at['WEIGHTS_0'] = add(floats([(1, 0, 0, 0)] * 4), 'VEC4', count=4)
    faces = add(struct.pack('<6H', 0, 1, 2, 0, 2, 3), 'SCALAR', 5123, 6)
    image = add(png([[RED, GREEN], [BLUE, WHITE]]))
    doc = dict(asset=dict(version='2.0'), scene=0, scenes=[dict(nodes=[0])], nodes=[dict(mesh=0)],
               meshes=[dict(primitives=[dict(attributes=at, indices=faces, material=0)])],
               materials=[dict(doubleSided=True, pbrMetallicRoughness=dict(baseColorTexture=dict(index=0), metallicFactor=0))],
               textures=[dict(source=0, sampler=0)], samplers=[dict(magFilter=9728, minFilter=9728, wrapS=33071, wrapT=33071)],
               images=[dict(bufferView=image, mimeType='image/png')], bufferViews=views, accessors=accessors)
    if skin:
        doc['skins'] = [dict(joints=[1])]
        doc['nodes'] = [dict(mesh=0, skin=0, translation=[9, 9, 9]), dict(translation=[.25, 0, 0])]
        doc['scenes'] = [dict(nodes=[0, 1])]
    return doc, blob


def glb(doc, blob):
    doc = dict(doc, buffers=[dict(byteLength=len(blob))])
    text = json.dumps(doc).encode(); text += b' ' * (-len(text) % 4); blob += bytes(-len(blob) % 4)
    return struct.pack('<4sII', b'glTF', 2, 28 + len(text) + len(blob)) + struct.pack('<I4s', len(text), b'JSON') + text + struct.pack('<I4s', len(blob), b'BIN\0') + blob


def scene(folder, files, attributes='', body=''):
    for name, data in files.items(): Path(folder, name).write_bytes(data)
    path = Path(folder, 's.blks')
    path.write_text(f'<scene ambient="1 1 1">{HEAD}<model name="m" src="{next(iter(files), "none.glb")}" {attributes}>{body}</model></scene>')
    return path


def run(*args):
    r = subprocess.run([BIN, *map(str, args)], capture_output=True, text=True)
    assert r.returncode >= 0, f'{args}: crashed with signal {-r.returncode}\n{r.stderr}'
    return r.returncode, r.stdout + r.stderr


def check(files, *args, **kw):
    with tempfile.TemporaryDirectory() as d: return run('--check', scene(d, files, *args, **kw))


def bounds(files, *args):
    with tempfile.TemporaryDirectory() as d:
        out = subprocess.run([BIN, '--query', str(scene(d, files, *args))], capture_output=True, text=True).stdout
        return json.loads(out)['bounds']


def changed(edit, **kw):
    doc, blob = quad(**kw)
    edit(doc)
    return {'m.glb': glb(doc, blob)}


good = {'m.glb': glb(*quad())}
rc, out = check(good)
assert rc == 0 and '1 objects' in out and '0 warnings' in out, out   # an open two-sided sheet is sealed by its backs

# Metres become scene centimetres; a node moves its mesh, and a skin is placed by its joints alone.
near = lambda a, b: all(abs(x - y) < .01 for x, y in zip(a, b))
assert near(bounds(good)['min'], (-50, -50, 0)) and near(bounds(good)['max'], (50, 50, 0)), bounds(good)
moved = bounds(changed(lambda d: d['nodes'][0].update(translation=[1, 2, 0], scale=[2, 1, 1])))
assert near(moved['min'], (0, 150, 0)) and near(moved['max'], (200, 250, 0)), moved
posed = bounds({'m.glb': glb(*quad(skin=True))})
assert near(posed['min'], (-25, -50, 0)) and near(posed['max'], (75, 50, 0)), posed

# A .gltf keeps its buffer and image beside it.
doc, blob = quad()
view = doc['bufferViews'][doc['images'][0]['bufferView']]
doc['images'] = [dict(uri='two%20tone.png')]
doc['buffers'] = [dict(uri='m.bin', byteLength=len(blob))]
apart = {'m.gltf': json.dumps(doc).encode(), 'm.bin': blob, 'two tone.png': blob[view['byteOffset']:][:view['byteLength']]}
rc, out = check(apart)
assert rc == 0, out
rc, out = check({k: v for k, v in apart.items() if k != 'two tone.png'})
assert rc == 1 and "cannot read image 'two%20tone.png'" in out, out

errors = {
    'file not found': {}, 'invalid glTF': {'m.glb': b'glTX' + bytes(40)}, 'cut short': {'m.glb': good['m.glb'][:-60]},
    'KHR_draco_mesh_compression is not supported': changed(lambda d: d.update(extensionsUsed=['KHR_draco_mesh_compression'], extensionsRequired=['KHR_draco_mesh_compression'])),
    'strips and fans': changed(lambda d: d['meshes'][0]['primitives'][0].update(mode=5)),
    'no positions': changed(lambda d: d['meshes'][0]['primitives'][0]['attributes'].pop('POSITION')),
    'no triangles': changed(lambda d: d['nodes'][0].pop('mesh')),
    'no joint weights': changed(lambda d: d['meshes'][0]['primitives'][0]['attributes'].pop('WEIGHTS_0'), skin=True),
}
for text, files in errors.items():
    rc, out = check(files)
    assert rc == 1 and text in out, f'{text}: {out}'
rc, out = check({'m.glb': glb(quad()[0], quad()[1].replace(struct.pack('<6H', 0, 1, 2, 0, 2, 3), struct.pack('<6H', 0, 1, 2, 0, 2, 999)))})
assert rc == 1 and '<model' in out, out   # an index past the vertices

for text, files in {
    'casts no shadow': changed(lambda d: d['materials'][0].update(doubleSided=False)),
    'transparency is drawn opaque': changed(lambda d: d['materials'][0].update(alphaMode='BLEND')),
}.items():
    rc, out = check(files)
    assert rc == 0 and text in out, f'{text}: {out}'
rc, out = check(good, body='<bend angle="20"/>')
assert 'ignores <bend>' in out, out
rc, out = check(good, body='<gradient from="1 0 0" to="0 0 1"/>')
assert rc == 0 and '0 warnings' in out, out

# Cut and flipped bytes may be refused or drawn, but never crash.
data = good['m.glb']
for i in range(40):
    broken = bytearray(data); broken[20 + i * (len(data) - 20) // 40] ^= 0x15
    check({'m.glb': bytes(broken)})
for i in range(10): check({'m.glb': data[:len(data) * i // 10]})

if RENDER:
    def colours(files, attributes='unlit="1" castShadow="0"'):
        with tempfile.TemporaryDirectory() as d:
            rc, out = run('--render', scene(d, files, attributes), '--size', '100x100', '--format', 'png', '--supersample', '1', '--output-dir', d + '/out')
            assert rc == 0, out
            at = unpng(d + '/out/C.png')
            return [at(x, y) for x, y in ((25, 25), (75, 25), (25, 75), (75, 75), (48, 25), (52, 25))]
    exact = [RED, GREEN, BLUE, WHITE, RED, GREEN]   # the first row of the image is the top; nearest filtering keeps the edge hard
    assert colours(good) == exact, colours(good)
    assert colours(apart) == exact
    assert colours({'m.glb': glb(*quad(normals=False))}) == exact
    half = colours({'m.glb': glb(*quad(grey=.5))})[3]   # vertex colour is linear
    assert all(abs(v - 255 * .5 ** (1 / 2.2)) <= 3 for v in half), half
    assert colours(good, 'unlit="1" color="1 0 0"')[3] == RED
    with tempfile.TemporaryDirectory() as d:   # two files of one shape keep their own images
        doc, blob = quad()
        doc['images'][0] = dict(uri='w.png')
        files = dict(good, **{'n.glb': glb(doc, blob), 'w.png': png([[WHITE] * 2] * 2)})
        path = scene(d, files, 'unlit="1" pos="-25 0 0" scale="0.5"')
        path.write_text(path.read_text().replace('</scene>', '<model name="n" src="n.glb" unlit="1" pos="25 0 0" scale="0.5"/></scene>'))
        rc, out = run('--render', path, '--size', '100x100', '--format', 'png', '--supersample', '1', '--output-dir', d + '/out')
        at = unpng(d + '/out/C.png')
        assert rc == 0 and (at(12, 37), at(62, 37)) == (RED, WHITE), out
print('model tests passed')
