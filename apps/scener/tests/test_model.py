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


def quad(grey=None, skin=False, normals=True, clips=()):
    """A one-metre quad facing +Z with a 2 by 2 image: red, green over blue, white. (document, binary)

    clips: (name, node, path, interpolation, times, rows) each."""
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
    doc['animations'] = [dict(name=name, channels=[dict(sampler=0, target=dict(node=node, path=path))], samplers=[dict(
        input=add(floats([(t,) for t in times]), 'SCALAR', count=len(times)), output=add(floats(rows), f'VEC{len(rows[0])}', count=len(rows)), interpolation=ease)])
        for name, node, path, ease, times, rows in clips]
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

# Clips move joints and plain nodes; speed, offset and loop choose the moment.
X = [(0, 0, 0), (1, 0, 0)]
clips = [('slide', 1, 'translation', 'LINEAR', (0, 2), X), ('jump', 1, 'translation', 'STEP', (0, 2), X),
         ('ease', 1, 'translation', 'CUBICSPLINE', (0, 2), [(0,) * 3, X[0], (0,) * 3, (0,) * 3, X[1], (0,) * 3]),
         ('turn', 1, 'rotation', 'LINEAR', (0, 2), [(0, 0, 0, 1), (0, 0, .5 ** .5, .5 ** .5)]), ('grow', 1, 'scale', 'LINEAR', (0, 2), [(1, 1, 1), (3, 1, 1)])]
walker = {'m.glb': glb(*quad(skin=True, clips=clips))}


def walker_rig():
    """A textured square on a named rig. Its shadow should change without changing the square."""
    doc, blob = quad(skin=True, clips=[('step', 1, 'translation', 'LINEAR', (0, 1), [(0, .9, 0), (.3, .9, 0)])])
    joints = [('Spine', 0, .15, 0), ('Spine2', 0, .35, 0), ('Neck', 0, .55, 0),
              ('Head', 0, .65, 0), ('HeadTop_End', 0, .85, 0)]
    for side, sign in [('Right', -1), ('Left', 1)]:
        for name, x, y, z in [('Arm', .2, .5, 0), ('ForeArm', .4, .3, 0), ('Hand', .5, .1, 0),
                              ('HandMiddle4', .55, 0, 0), ('UpLeg', .1, 0, 0), ('Leg', .1, -.4, .05),
                              ('Foot', .1, -.82, 0), ('ToeBase', .1, -.86, .12), ('Toe_End', .1, -.86, .2)]:
            joints.append((side + name, sign * x, y, z))
    doc['nodes'][1] = dict(name='Hips', translation=[0, .9, 0], children=list(range(2, 2 + len(joints))))
    doc['nodes'].extend(dict(name=name, translation=[x, y, z]) for name, x, y, z in joints)
    doc['skins'][0]['joints'] = list(range(1, len(doc['nodes'])))
    return {'m.glb': glb(doc, blob)}


def centre(time, attributes, files=walker, size=False):
    with tempfile.TemporaryDirectory() as d:
        b = json.loads(subprocess.run([BIN, '--query', str(scene(d, files, attributes)), '--time', str(time)], capture_output=True, text=True).stdout)['bounds']
        return b['max'][0] - b['min'][0] if size else (b['max'][0] + b['min'][0]) / 2


for time, attributes, x in [(0, 'clip="slide"', 0), (.5, 'clip="slide"', 25), (.5, 'clip="ease"', 15.625), (1.9, 'clip="jump"', 0), (2.5, 'clip="slide"', 25),
                            (2.5, 'clip="slide" loop="0"', 100), (.5, 'clip="slide" speed="2"', 50), (.5, 'clip="slide" speed="-1"', 75),
                            (.5, 'clip="slide" offset="1"', 75), (1, '', 25), (1, 'clip="slide" pos="10 0 0"', 60)]:
    got = centre(time, attributes)
    assert abs(got - x) < .01, (time, attributes, got, x)
assert abs(centre(1, 'clip="turn"', size=True) - 100 * 2 ** .5) < .01 and abs(centre(1, 'clip="grow"', size=True) - 200) < .01
assert abs(centre(1, 'clip="slide"', {'m.glb': glb(*quad(clips=[('slide', 0, *clips[0][2:])]))}) - 50) < .01
rc, out = check(walker, 'clip="fly"')
assert rc == 1 and "no clip 'fly'; it has slide, jump, ease, turn, grow" in out, out
assert check(walker, 'clip="slide" speed="nan"')[0] == 1
rc, out = check(walker, 'speed="2"')
assert rc == 0 and 'need a clip' in out, out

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

def clip(edit=lambda d: None, **kw): return changed(edit, skin=True, clips=[clips[0][:1] + (1, 'translation', 'LINEAR', kw.get('times', (0, 2)), kw.get('rows', X))])


errors = {
    'placed by a matrix': clip(lambda d: d['nodes'][1].update(matrix=[1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]) or d['nodes'][1].pop('translation')),
    'invalid glTF': clip(rows=X * 2), 'keys out of order': clip(times=(2, 0)), 'unreadable keys': clip(rows=[(0, 0, 0), (float('nan'), 0, 0)]),
    'file not found': {}, '>: invalid glTF': {'m.glb': b'glTX' + bytes(40)}, 'cut short': {'m.glb': good['m.glb'][:-60]},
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
moving = walker['m.glb']
for i in range(40):
    broken = bytearray(data); broken[20 + i * (len(data) - 20) // 40] ^= 0x15
    check({'m.glb': bytes(broken)})
    broken = bytearray(moving); broken[20 + i * (len(moving) - 20) // 40] ^= 0x15
    check({'m.glb': bytes(broken)}, 'clip="turn"')
for i in range(10): check({'m.glb': data[:len(data) * i // 10]})

if RENDER:
    with tempfile.TemporaryDirectory() as d:
        def cast(files, clip, attributes):
            path = scene(d, files, f'clip="{clip}" {attributes}')
            path.write_text(path.read_text().replace(HEAD,
                '<camera name="C" pos="0 80 500" look="0 80 0" ortho="350"/><sun dir="1 -1 -1"/>'
                '<box size="500 500 2" pos="0 0 -80" color="0.8 0.8 0.8"/>').replace('ambient="1 1 1"', 'ambient="0.2 0.2 0.2"'))
            rc, out = run('--render', path, '--time', .5, '--size', '160x160', '--format', 'png',
                          '--supersample', '1', '--output-dir', d)
            assert rc == 0, out
            return Path(d, 'C.png').read_bytes()

        proxy = 'shadowProxy="walker"'
        rig = walker_rig()
        plain = cast(rig, 'step', 'castShadow="0"')
        assert cast(rig, 'step', proxy + ' castShadow="0"') == plain
        assert len({plain, cast(rig, 'step', ''), cast(rig, 'step', proxy)}) == 3
        assert cast(walker, 'slide', proxy) == cast(walker, 'slide', '')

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
    with tempfile.TemporaryDirectory() as d:   # a frame reached by playing is the frame drawn alone, shadow included
        path = scene(d, walker, 'clip="turn" pos="-20 0 20"')
        wall = '<model name="n" src="m.glb" clip="slide" speed="-0.7" pos="0 0 20"/><box name="wall" size="200 200 2" pos="0 0 -20" color="0.8 0.8 0.8"/>'
        path.write_text(path.read_text().replace('ambient="1 1 1"', 'ambient="0.2 0.2 0.2"').replace('</scene>', wall + '</scene>'))
        shot = ('--size', '100x100', '--format', 'png', '--supersample', '1', '--output-dir')
        rc, out = run('--render', path, '--camera', 'C', '--frames', '0:3:4', *shot, d + '/all')
        assert rc == 0, out
        frames = [Path(d, 'all', f'C_{i:04d}.png').read_bytes() for i in range(12)]
        assert len(set(frames)) == 12
        for i in (1, 6, 11):
            run('--render', path, '--time', i / 4, *shot, f'{d}/{i}')
            assert Path(d, str(i), 'C.png').read_bytes() == frames[i], f'frame {i} differs'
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
