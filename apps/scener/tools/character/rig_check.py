#!/usr/bin/env python3
"""Compare a native rig fragment with Harbor District's source pose plist."""
import plistlib
import struct
import sys
from pathlib import Path

CLIPS = ('idle', 'walk', 'run', 'jump', 'jump-running')
KINDS = {'u1': 1, 'i4': 4, 'f4': 4, 'f8': 8}


def store(path):
    raw = Path(path).read_bytes()
    if raw[:16] != b'scener body 1\0\0\0':
        raise ValueError(f'{path}: wrong body-file signature')
    arrays = {}
    offset = 16
    while offset < len(raw):
        if offset + 48 > len(raw):
            raise ValueError(f'{path}: truncated array header')
        name = raw[offset:offset + 40].split(b'\0', 1)[0].decode()
        kind = raw[offset + 40:offset + 44].split(b'\0', 1)[0].decode()
        count = struct.unpack_from('<I', raw, offset + 44)[0]
        if kind not in KINDS or name in arrays:
            raise ValueError(f'{path}: invalid or duplicate array {name}')
        size = count * KINDS[kind]
        start = offset + 48
        end = start + size
        if end > len(raw):
            raise ValueError(f'{path}: array {name} extends past end of file')
        arrays[name] = kind, count, raw[start:end]
        offset = end + (-size % 8)
    if offset != len(raw):
        raise ValueError(f'{path}: trailing partial array')
    return arrays


def matrices(data, joints):
    stride = joints * 16 * 8
    if len(data) % stride:
        raise ValueError('source has an incomplete joint frame')
    result = bytearray()
    for frame in range(len(data) // stride):
        for joint in range(joints):
            at = frame * stride + joint * 128
            matrix = struct.unpack_from('<16d', data, at)
            result += struct.pack('<16d', *(matrix[column * 4 + row] for row in range(4) for column in range(4)))
    return bytes(result)


def fit_arrays(folder, origins, head):
    expected = {}
    row_count = 0
    styles, hems = ('jacket', 'suit', 'coverall', 'bomber'), ('regular', 'relaxed', 'oversize')
    for model_path in sorted(Path(folder).glob('*/*/model.plist')):
        style, hem = model_path.parent.parent.name, model_path.parent.name
        if style not in styles or hem not in hems:
            continue
        model = plistlib.loads(model_path.read_bytes())
        count = model['vertexCount']
        starts = struct.unpack(f'<{count + 1}I', model['starts'])
        records = model['records']
        if len(records) % 32 or starts[-1] != len(records) // 32:
            raise ValueError(f'{model_path}: invalid influence records')
        out_starts = [0]
        joints, weights, points, normals, uv = bytearray(), bytearray(), bytearray(), bytearray(), bytearray()
        for origin in origins:
            if origin == -1:
                joints += struct.pack('<i', head)
                weights += struct.pack('<f', 1.)
                points += struct.pack('<3f', 0., 0., 0.)
                normals += struct.pack('<3f', 0., 1., 0.)
                out_starts.append(out_starts[-1] + 1)
            elif 0 <= origin < count:
                a, b = starts[origin:origin + 2]
                if not 1 <= b - a <= 4:
                    raise ValueError(f'{model_path}: invalid influence count at source vertex {origin}')
                for row in range(a, b):
                    raw = records[row * 32:(row + 1) * 32]
                    joints += raw[:4]; weights += raw[4:8]; points += raw[8:20]; normals += raw[20:32]
                out_starts.append(out_starts[-1] + b - a)
                uv += struct.pack('<2d', *struct.unpack_from('<2f', model['uv'], origin * 8))
            else:
                raise ValueError(f'{model_path}: invalid origin {origin}')
            if origin == -1:
                uv += struct.pack('<2d', 0., 0.)
        prefix = f'{style}-{hem}.'
        row_count = out_starts[-1]
        expected[prefix + 'starts'] = ('i4', len(out_starts), struct.pack(f'<{len(out_starts)}i', *out_starts))
        expected[prefix + 'joint'] = ('i4', row_count, bytes(joints))
        expected[prefix + 'weight'] = ('f4', row_count, bytes(weights))
        expected[prefix + 'point'] = ('f4', row_count * 3, bytes(points))
        expected[prefix + 'normal'] = ('f4', row_count * 3, bytes(normals))
        expected[prefix + 'uv'] = ('f8', len(origins) * 2, bytes(uv))
    if len(expected) != 4 * 3 * 6:
        raise ValueError(f'{folder}: expected all twelve fit source models')
    return expected, row_count


def compare(body_path, poses_path, fits_path=None, origin_path=None):
    source = plistlib.loads(Path(poses_path).read_bytes())
    names, parents = source['names'], source['parents']
    expected = {
        'rig.names': ('u1', len('\n'.join(names).encode()), '\n'.join(names).encode()),
        'rig.parents': ('i4', len(parents), struct.pack(f'<{len(parents)}i', *parents)),
        'rig.bind': ('f8', len(source['bindWorld']) // 8, matrices(source['bindWorld'], len(names))),
    }
    if set(source['clips']) != set(CLIPS):
        raise ValueError('source clip names do not match the rig order')
    frames = {}
    for name in CLIPS:
        clip = source['clips'][name]
        take = b''.join(clip['frames'])
        expected[f'rig.take.{name}'] = ('f8', len(take) // 8, matrices(take, len(names)))
        expected[f'rig.fps.{name}'] = ('f8', 1, struct.pack('<d', clip['fps']))
        expected[f'rig.loop.{name}'] = ('i4', 1, struct.pack('<i', int(clip['loop'])))
        expected[f'rig.includesLoopEnd.{name}'] = ('i4', 1, struct.pack('<i', int(clip.get('includesLoopEnd', False))))
        frames[name] = len(clip['frames'])
    actual = store(body_path)
    for name, row in expected.items():
        if actual[name] != row:
            raise ValueError(f'{name}: native array differs from the Harbor District plist')
    fit_count = 0
    row_count = 0
    if fits_path is not None:
        origin_data = Path(origin_path).read_bytes()
        if not origin_data or len(origin_data) % 4:
            raise ValueError('origin map must be a nonempty i4 stream')
        origins = struct.unpack(f'<{len(origin_data) // 4}i', origin_data)
        fit_expected, row_count = fit_arrays(fits_path, origins, names.index('Head'))
        for name, row in fit_expected.items():
            if actual.get(name) != row:
                raise ValueError(f'{name}: mapped fit table differs from source and origin')
        fit_count = len(fit_expected)
    known = expected.keys() | (fit_expected.keys() if fits_path is not None else set())
    unexpected = actual.keys() - known
    if any(not name.startswith('hand.') for name in unexpected):
        raise ValueError(f'unexpected native arrays: {sorted(unexpected)}')
    return frames, len(expected) + fit_count, row_count


if __name__ == '__main__':
    if len(sys.argv) not in (3, 5):
        raise SystemExit('usage: rig_check.py RIG.bin poses.plist [FIT_DIR ORIGIN.i4]')
    frames, arrays, rows = compare(sys.argv[1], sys.argv[2], *sys.argv[3:])
    suffix = f'; 12 mapped fit tables with {rows} rows each' if rows else ''
    print(f'{arrays} arrays byte-match the Harbor District source{suffix}; ' + ', '.join(f'{name} {count} frames' for name, count in frames.items()))
