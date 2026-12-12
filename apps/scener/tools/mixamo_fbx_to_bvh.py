#!/usr/bin/env python3
"""Batch export Mixamo animations using the same native reader as Scener."""

import argparse
from pathlib import Path
import shutil
import subprocess


def main():
    binary = Path(__file__).resolve().parents[3] / 'build/bin/scener'
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('inputs', nargs='+', type=Path, help='INPUT.fbx [OUTPUT.bvh] or several FBX files')
    parser.add_argument('--scener', default=binary if binary.is_file() else shutil.which('scener'))
    parser.add_argument('--output-dir', type=Path, help='write one BVH per input in this folder')
    parser.add_argument('--fps', type=float, help='resample at this rate (default is the source rate)')
    parser.add_argument('--scale', type=float, help='units per metre (default 100)')
    args = parser.parse_args()
    if not args.scener:
        parser.error('build Scener with make build/bin/scener or pass --scener PATH')
    if args.output_dir:
        jobs = [(src, args.output_dir / (src.stem + '.bvh')) for src in args.inputs]
    elif len(args.inputs) == 1:
        jobs = [(args.inputs[0], args.inputs[0].with_suffix('.bvh'))]
    elif len(args.inputs) == 2 and args.inputs[1].suffix.lower() == '.bvh':
        jobs = [tuple(args.inputs)]
    else:
        parser.error('use --output-dir for multiple FBX inputs')
    options = []
    for option in ('fps', 'scale'):
        value = getattr(args, option)
        if value is not None:
            options.extend(['--' + option, str(value)])
    for src, dst in jobs:
        dst.parent.mkdir(parents=True, exist_ok=True)
        result = subprocess.run([args.scener, '--convert-mocap', src, '--output', dst, *options])
        if result.returncode:
            raise SystemExit(result.returncode)


if __name__ == '__main__':
    main()
