#!/usr/bin/env python3
"""The humanoid: one closed, symmetrical, skinned body from its XML file, and a reason when the file is wrong.

    python3 apps/scener/tests/test_humanoid.py build/bin/humanoid
"""
import json, re, struct, subprocess, sys, tempfile
from collections import Counter
from pathlib import Path

TOOL = Path(sys.argv[1]).resolve()
SOURCE = (Path(__file__).resolve().parent.parent / 'characters/humanoid/human.xml').read_text()
folder = tempfile.TemporaryDirectory()
ROOT = Path(folder.name)


def run(xml):
    (ROOT / 'a.xml').write_text(xml)
    r = subprocess.run([TOOL, ROOT / 'a.xml', ROOT / 'a.glb'], capture_output=True, text=True)
    return r.returncode, r.stderr


def body(xml):
    code, message = run(xml)
    assert code == 0, message
    data = (ROOT / 'a.glb').read_bytes()
    size = struct.unpack_from('<I', data, 12)[0]
    gltf, binary = json.loads(data[20:20 + size]), data[28 + size:]
    assert struct.unpack_from('<I', data, 8)[0] == len(data) and gltf['buffers'][0]['byteLength'] == len(binary)
    vertices = list(struct.iter_unpack('<9f4H4f', binary[:gltf['bufferViews'][0]['byteLength']]))
    view = gltf['bufferViews'][1]
    corners = struct.unpack_from(f"<{view['byteLength'] // 4}I", binary, view['byteOffset'])
    return gltf, vertices, [corners[i:i + 3] for i in range(0, len(corners), 3)]


def check(xml, height):
    gltf, vertices, triangles = body(xml)
    edges = Counter((t[k], t[(k + 1) % 3]) for t in triangles for k in range(3))
    assert all(n == 1 and edges[b, a] == 1 for (a, b), n in edges.items()), 'the body is not closed'
    volume = sum(a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2]) + a[2] * (b[0] * c[1] - b[1] * c[0])
                 for a, b, c in ([vertices[i] for i in t] for t in triangles)) / 6
    assert .01 < volume / height ** 3 < .05, f'{volume} cubic metres, or inside out'
    assert abs(max(v[1] for v in vertices) - height) < 1e-4 and abs(min(v[1] for v in vertices)) < 1e-4
    assert all(abs(sum(v[13:]) - 1) < 1e-5 and max(v[9:13]) < len(gltf['skins'][0]['joints']) for v in vertices)
    assert all(abs(sum(c * c for c in v[3:6]) - 1) < 1e-4 for v in vertices)
    return gltf, vertices, triangles


gltf, vertices, triangles = check(SOURCE, 1.75)
names = [n['name'] for n in gltf['nodes'][:-1]]
assert len(set(names)) == 21 and {'Hips', 'Head', 'LeftArm', 'RightArm', 'LeftToeBase', 'RightToeBase'} <= set(names), names
places = {tuple(round(c, 4) for c in v[:3]) for v in vertices[184:]} # the head of basemesh is not quite even
assert all((-x if x else 0.0, y, z) in places for x, y, z in places), 'left and right differ'
side = lambda v: {names[j][:4] for j, w in zip(v[9:13], v[13:]) if w}
assert all('Righ' not in side(v) for v in vertices if v[0] > .01) and all('Left' not in side(v) for v in vertices if v[0] < -.01)

# Sections can be added anywhere, and a setting changes only what it says.
check(SOURCE.replace('height="175"', 'height="120"'), 1.2)
more = ''.join(f'<section y="{125 + i / 2}" width="35" depth="22"/>' for i in range(1, 15))
assert len(check(SOURCE.replace('    <section id="chest"', more + '<section id="chest"'), 1.75)[2]) > len(triangles)
wide = check(re.sub(r'(id="waist".*?width=)"[^"]*"', r'\1"50"', SOURCE), 1.75)[1]
moved = [v for v, w in zip(vertices, wide) if abs(v[0] - w[0]) > 1e-5]
assert moved and all(1.05 < v[1] < 1.1 for v in moved)

for text, xml in {
    'as XML': '<character', 'should be <character>': '<a/>', '<log> does not belong in <character>': SOURCE.replace('leg>', 'log>'), 'needs <leg>': re.sub(r'<leg>.*</leg>', '', SOURCE, flags=re.S),
    'needs width': SOURCE.replace('width="27"', ''), 'no attribute widht': SOURCE.replace('width="27"', 'widht="27"'), 'out of order: y rises': SOURCE.replace('y="89"', 'y="70"'),
    'out of order: y falls': SOURCE.replace('y="3"', 'y="7"'), 'width from 0.5 to 80': SOURCE.replace('width="27"', 'width="-1"'), 'armpit and shoulders': SOURCE.replace('"armpit"', '"pit"'),
    'three numbers for hips': SOURCE.replace('hips="0 94 -1"', 'hips="0 94"'), '#rrggbb': SOURCE.replace('#c99a7c', 'pink'), 'number for depth': SOURCE.replace('depth="18.5"', 'depth="nan"'),
    'is there twice': SOURCE.replace('<head ', '<head y="150"/><head '), 'needs 2 <section>': re.sub(r'<section id="(instep|sides)".*', '', SOURCE), 'above each other': SOURCE.replace('spine="0 105 -1"', 'spine="0 90 -1"'),
    'one too many': re.sub(r'(?s)(<leg>.*?/>).*?</leg>', lambda m: m[1] + ''.join(f'<section at="{i / 20}" width="9" depth="9"/>' for i in range(30)) + '</leg>', SOURCE),
}.items():
    code, message = run(xml)
    assert code == 1 and text in message, f'{text}: {message}'
print(f'humanoid: {len(vertices)} vertices, {len(triangles)} triangles, closed, symmetrical and skinned')
