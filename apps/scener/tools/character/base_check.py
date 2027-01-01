#!/usr/bin/env python3
"""Validate the self-contained native Scener character base store."""
from __future__ import annotations

import math
import struct
import sys
from pathlib import Path

from rig_check import store


GROUPS = ('ankle', 'cuff', 'hand', 'head', 'neck', 'service-arm', 'shoe', 'sole', 'torso', 'trousers')
FITS = tuple(f'{style}-{hem}' for style in ('jacket', 'suit', 'coverall', 'bomber')
             for hem in ('regular', 'relaxed', 'oversize'))
CLIPS = ('idle', 'walk', 'run', 'jump', 'jump-running')


def fail(message: str) -> None:
    raise ValueError(message)


def integers(row: tuple[str, int, bytes]) -> tuple[int, ...]:
    kind, count, data = row
    if kind != 'i4':
        fail(f'expected i4 array, got {kind}')
    return struct.unpack(f'<{count}i', data)


def validate(path: Path) -> int:
    arrays = store(path)
    required = {'rig.names', 'rig.parents', 'rig.bind', 'mesh.chart', 'mesh.shade', 'mesh.crease'}
    required.update(f'rig.take.{clip}' for clip in CLIPS)
    required.update(f'rig.fps.{clip}' for clip in CLIPS)
    required.update(f'rig.loop.{clip}' for clip in CLIPS)
    required.update(f'rig.includesLoopEnd.{clip}' for clip in CLIPS)
    required.update(f'faces.{group}' for group in GROUPS)
    required.update(f'hand.{profile}.{size}' for profile in ('suit-blue', 'blazer') for size in (256, 512))
    required.update(f'head.panel.{profile}' for profile in ('suit-blue', 'blazer'))
    for fit in FITS:
        required.update(f'{fit}.{field}' for field in ('starts', 'joint', 'weight', 'point', 'normal', 'uv'))
    missing = required - arrays.keys()
    if missing:
        fail(f'missing base arrays: {sorted(missing)}')

    joints = len(arrays['rig.parents'][2]) // 4
    if arrays['rig.parents'][0] != 'i4' or joints < 1 or joints > 256:
        fail('invalid rig parent array')
    for clip in CLIPS:
        fps = arrays[f'rig.fps.{clip}']
        if fps[0] != 'f8' or fps[1] != 1 or not 1 <= struct.unpack('<d', fps[2])[0] <= 240:
            fail(f'{clip}: invalid frame rate')
        frames = arrays[f'rig.take.{clip}']
        if frames[0] != 'f8' or frames[1] == 0 or frames[1] % (joints * 16):
            fail(f'{clip}: invalid joint take shape')
        for suffix in ('loop', 'includesLoopEnd'):
            flag = arrays[f'rig.{suffix}.{clip}']
            if flag[0] != 'i4' or flag[1] != 1 or struct.unpack('<i', flag[2])[0] not in (0, 1):
                fail(f'{clip}: invalid {suffix} flag')

    vertices = arrays['mesh.shade'][1]
    chart = arrays['mesh.chart']
    if chart[0] != 'f8' or chart[1] != vertices * 2 or not all(math.isfinite(x) for x in struct.unpack(f'<{chart[1]}d', chart[2])):
        fail('invalid mesh chart')
    indexed_heads = {'head.faces', 'head.front', 'head.seam', 'head.chin', 'head.forehead', 'head.ear'}
    for name, row in arrays.items():
        if name.startswith('faces.') or name.startswith('section.') or name.startswith('anchor.') or name.startswith('head.pin.') or name in indexed_heads:
            if row[0] == 'i4' and any(v < 0 or v >= vertices for v in integers(row)):
                fail(f'{name}: index outside mesh')

    for fit in FITS:
        starts = integers(arrays[f'{fit}.starts'])
        influence_joints = integers(arrays[f'{fit}.joint'])
        weight_row = arrays[f'{fit}.weight']
        if weight_row[0] != 'f4':
            fail(f'{fit}: weights must be f4')
        weights = struct.unpack(f'<{weight_row[1]}f', weight_row[2])
        if len(starts) != vertices + 1 or not starts or starts[0] != 0 or starts[-1] != len(weights) or len(weights) != len(influence_joints):
            fail(f'{fit}: invalid influence table offsets')
        for v, (begin, end) in enumerate(zip(starts, starts[1:])):
            if not 1 <= end - begin <= 3:
                fail(f'{fit}: vertex {v} has {end - begin} influences')
            if any(j < 0 or j >= joints for j in influence_joints[begin:end]):
                fail(f'{fit}: vertex {v} references an invalid joint')
            if abs(sum(weights[begin:end]) - 1.) > 2e-6:
                fail(f'{fit}: vertex {v} weights are not normalized')
    return len(arrays)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('usage: base_check.py BASE.bin')
    print(f'{validate(Path(sys.argv[1]))} arrays structurally valid')
