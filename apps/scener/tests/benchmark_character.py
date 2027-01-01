#!/usr/bin/env python3
"""Serial BaseMesh Python / Scener C character construction benchmark.

Run from the BaseMesh checkout. Each implementation runs in one
fresh process and reports elapsed wall time and peak resident set size.
"""
from __future__ import annotations
import contextlib, io, resource, subprocess, sys, tempfile, time
from pathlib import Path

sys.dont_write_bytecode = True

UI = Path(__file__).resolve().parents[3]


def python_run(root, names):
    sys.path.insert(0, str(root))
    from tools.characters import bodyfile, specs, cuts, heads, landmarks, ears, skull, accessories, hair, yoke, fitting, chart_relax, garments
    from src.harbor_district import pipeline
    from src.harbor_district.wardrobe import Wardrobe
    from PIL import Image

    def build(name):
        tracks = pipeline.poses('male')
        spec = specs.load(name)
        with tempfile.TemporaryDirectory(prefix='character-bench-') as td, contextlib.redirect_stdout(io.StringIO()):
            work = Path(td)
            character = bodyfile._prepared(Wardrobe(work, joined_hands=True), tracks, spec['garment'])
            character.material.skin = cuts.cut(character.skin, tracks, name)
            face = heads.portrait(name, work, character.panels)
            skin, _, weld, groups, chart = character.pixels(256, master=work/'Source.png', work=work, portrait=face)
            measurements = {}
            skin, anchors = landmarks.depth(character, skin, face, spec['head']['side']['ear'][0], measurements)
            skin, weld, chart = landmarks.close_lips(skin, tracks, groups, weld, chart, anchors)
            skin, weld, chart = landmarks.crease_edges(skin, tracks, groups, weld, chart, anchors)
            rim = ears.rims(skin)
            skin = skull.shape(name, skin, tracks, measurements, anchors)
            if spec['head']['side'].get('behindEar', ears.HAIR) == ears.HAIR:
                skin, weld, chart = ears.cover(skin, tracks, groups, weld, chart, anchors, rim)
            skin, weld, chart = yoke.simplify(skin, tracks, groups, weld, chart, anchors)
            skin, poses = fitting.fit(skin, tracks, name, measurements)
            chart = yoke.unfold(skin, groups, weld, chart)
            skin, chart = chart_relax.body(skin, poses, groups, chart, anchors['chin'])
            accessories.parts(skin, name, anchors['chin'])
            # Match export.make's final 256-pixel repaint on the fitted chart,
            # while omitting its 512 master and GLB export.
            (work/'layers').mkdir()
            image = Image.open(work/'pixels.png').convert('RGB')
            garments.paint(name, skin, groups, image)
            heads.paint(name, skin, groups, image, anchors['chin'])
            accessories.paint(name, skin, groups, image, work/'layers')
            skin, weld, chart = hair.grow(name, skin, poses, groups, weld, chart, anchors)



    for name in names:
        start = time.perf_counter()
        build(name)
        print(f'{name} {time.perf_counter() - start:.4f}', flush=True)
    print(resource.getrusage(resource.RUSAGE_SELF).ru_maxrss)


def timed(label, command):
    start = time.perf_counter()
    result = subprocess.run(command, check=True, stdout=subprocess.PIPE, text=True)
    elapsed = time.perf_counter() - start
    *rows, rss = result.stdout.splitlines()
    mib = int(rss) / (1048576 if sys.platform == 'darwin' else 1024)
    print(f'{label}: {elapsed:.3f} s, peak RSS {mib:.2f} MiB', flush=True)
    return dict(row.rsplit(' ', 1) for row in rows)


def main():
    root = Path.cwd()
    if sys.argv[1:2] == ['--worker-python']:
        python_run(root, sys.argv[2:])
        return
    sys.path.insert(0, str(root))
    from tools.characters import specs
    names = specs.names()
    if sys.argv[1:] == ['--smoke']:
        names = names[:1]
    elif sys.argv[1:] or not names:
        raise SystemExit('Run from BaseMesh with no arguments or --smoke')
    base = root/'build/characters/base.bin'
    if not base.is_file():
        raise SystemExit('Run python -m tools.characters base first')
    print(f'{len(names)} characters, serial, 256 x 256, no GLB export. C reads {base}.', flush=True)
    with tempfile.TemporaryDirectory() as td:
        exe = Path(td)/'character-bench'
        parts = next(line.split()[2:] for line in (UI/'Makefile').read_text().splitlines()
                     if line.startswith('JPEG_COMPONENTS = '))
        objects = [f'build/image-deps/jpeg/{part}.o' for part in parts]
        subprocess.run(['make', '-s', *objects], cwd=UI, check=True)
        subprocess.run(['cc', '-std=c11', '-O2', '-Iorion/user/image_deps_config', '-Ivendor/libjpeg',
                        'apps/scener/tests/character/benchmark.c', *objects, '-lm', '-o', exe], cwd=UI, check=True)
        c = timed('C', [exe, specs.FOLDER, base, *names])
        py = timed('Python', [sys.executable, '-B', Path(__file__).resolve(), '--worker-python', *names])
    print('Character                 C (s)   Python (s)')
    for name in names:
        print(f'{name:22} {c[name]:>8} {py[name]:>12}')


if __name__ == '__main__':
    main()
