#!/usr/bin/env python3
"""Check native character GLBs without depending on the authoring toolchain."""
import json
import math
import struct
import sys
from pathlib import Path


def fail(path, reason):
    raise ValueError(f'{path}: {reason}')


def check(path):
    raw = path.read_bytes()
    if len(raw) < 20:
        fail(path, 'short GLB header')
    magic, version, length, json_size = struct.unpack_from('<4sIII', raw)
    if magic != b'glTF' or version != 2 or length != len(raw):
        fail(path, 'invalid GLB 2 header or total length')
    if 20 + json_size + 8 > len(raw):
        fail(path, 'JSON chunk exceeds file')
    doc = json.loads(raw[20:20 + json_size])
    binary_size, kind = struct.unpack_from('<I4s', raw, 20 + json_size)
    if kind != b'BIN\0' or 28 + json_size + binary_size != len(raw):
        fail(path, 'invalid BIN chunk or length')
    binary = memoryview(raw)[28 + json_size:]
    if len(doc.get('buffers', ())) != 1 or doc['buffers'][0]['byteLength'] > len(binary):
        fail(path, 'missing or oversized binary buffer')

    for i, view in enumerate(doc['bufferViews']):
        start, size = view.get('byteOffset', 0), view['byteLength']
        if start < 0 or size < 0 or start + size > len(binary):
            fail(path, f'bufferView {i} is out of bounds')
    for i, accessor in enumerate(doc['accessors']):
        view = doc['bufferViews'][accessor['bufferView']]
        width = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}[accessor['type']]
        stride = view.get('byteStride', width * {5121: 1, 5123: 2, 5125: 4, 5126: 4}[accessor['componentType']])
        if accessor['count'] < 1 or accessor.get('byteOffset', 0) + (accessor['count'] - 1) * stride + width * {5121: 1, 5123: 2, 5125: 4, 5126: 4}[accessor['componentType']] > view['byteLength']:
            fail(path, f'accessor {i} is out of bounds')

    if len(doc.get('skins', ())) != 1 or len(doc['skins'][0]['joints']) != 65:
        fail(path, 'expected one 65-joint skin')
    joint_count = len(doc['skins'][0]['joints'])
    total_triangles = 0
    for mesh in doc['meshes']:
        for primitive in mesh['primitives']:
            attrs = primitive['attributes']
            positions = doc['accessors'][attrs['POSITION']]['count']
            if any(name.startswith(('JOINTS_', 'WEIGHTS_')) and name not in ('JOINTS_0', 'WEIGHTS_0') for name in attrs):
                fail(path, 'skin uses multiple joint or weight streams')
            for name in ('JOINTS_0', 'WEIGHTS_0'):
                accessor = doc['accessors'][attrs[name]]
                if (accessor['type'] != 'VEC4' or accessor['componentType'] != 5121
                        or accessor.get('normalized', False) is not (name == 'WEIGHTS_0')):
                    fail(path, f'{name} has invalid skin accessor format')
            joints = read(doc, binary, attrs['JOINTS_0'])
            weights = read(doc, binary, attrs['WEIGHTS_0'])
            if len(joints) != positions or len(weights) != positions:
                fail(path, 'skin streams do not match POSITION')
            for ids, values in zip(joints, weights):
                if sum(values) != 255:
                    fail(path, 'skin weights do not sum to 255')
                if any(weight and joint >= joint_count for joint, weight in zip(ids, values)):
                    fail(path, 'active joint index exceeds skin')
            index_count = doc['accessors'][primitive['indices']]['count']
            if index_count % 3:
                fail(path, 'triangle index stream is incomplete')
            total_triangles += index_count // 3
    if total_triangles < 1 or total_triangles > 1500:
        fail(path, f'triangle budget exceeded: {total_triangles}')

    animations = doc.get('animations', ())
    if [a['name'] for a in animations] != ['idle', 'walk', 'run', 'jump', 'jump-running']:
        fail(path, 'clip names or order do not match the character rig')
    for animation in animations:
        channels = animation['channels']
        if len(channels) != joint_count * 2:
            fail(path, f"{animation['name']}: expected translation and rotation for every joint")
        seen = set()
        inputs = set()
        for channel in channels:
            target = channel['target']
            key = (target['node'], target['path'])
            if key in seen or target['path'] not in ('translation', 'rotation'):
                fail(path, f"{animation['name']}: duplicate or unsupported channel")
            seen.add(key)
            sampler = animation['samplers'][channel['sampler']]
            times = doc['accessors'][sampler['input']]
            if times['type'] != 'SCALAR' or times['componentType'] != 5126 or 'min' not in times or 'max' not in times:
                fail(path, f"{animation['name']}: invalid time accessor")
            values = [row[0] for row in read(doc, binary, sampler['input'])]
            if not all(math.isfinite(x) for x in values) or values[0] != 0 or any(a >= b for a, b in zip(values, values[1:])):
                fail(path, f"{animation['name']}: invalid clip times")
            output = doc['accessors'][sampler['output']]
            if output['count'] != times['count'] or output['type'] != ('VEC3' if target['path'] == 'translation' else 'VEC4'):
                fail(path, f"{animation['name']}: track values do not match its times")
            inputs.add(sampler['input'])
        if len(inputs) != 1:
            fail(path, f"{animation['name']}: time accessor is not shared")
    image = doc['images'][0]
    if image.get('mimeType') != 'image/png' or 'bufferView' not in image:
        fail(path, 'embedded PNG texture is missing')
    return total_triangles, {a['name']: doc['accessors'][a['samplers'][0]['input']]['count'] for a in animations}


def read(doc, binary, index):
    a = doc['accessors'][index]
    view = doc['bufferViews'][a['bufferView']]
    width = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}[a['type']]
    code = {5121: 'B', 5123: 'H', 5125: 'I', 5126: 'f'}[a['componentType']]
    size = struct.calcsize('<' + code)
    start = view.get('byteOffset', 0) + a.get('byteOffset', 0)
    return [struct.unpack_from('<' + code * width, binary, start + row * width * size) for row in range(a['count'])]


if __name__ == '__main__':
    folder, *names = sys.argv[1:]
    paths = [Path(folder) / f'{name}.glb' for name in names] if names else sorted(Path(folder).glob('*.glb'))
    if not paths:
        raise SystemExit('usage: roundtrip.py DIR [NAME ...] (no GLBs found)')
    for path in paths:
        triangles, clips = check(path)
        print(f'{path.name}: {triangles} triangles; ' + ', '.join(f'{name} {count} keys' for name, count in clips.items()))
