#!/usr/bin/env python3
"""Compare what the character plugin reads from drawings and specifications with basemesh's Python, number by number.

    cd BASEMESH; python UI/apps/scener/tests/test_character_measurements.py [spec|sheet|drawing|all]

Needs a C compiler and basemesh's requirements (numpy, Pillow). Runs for every character of basemesh.
"""
import copy, math, os, random, subprocess, sys, tempfile, types, zlib
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from pathlib import Path

from character_spec_xml import write_spec

sys.path.insert(0, os.getcwd())
sys.dont_write_bytecode = True
import numpy as np
from tools.characters import measurements, sheets, silhouettes, specs

UI = Path(__file__).resolve().parents[3]
PART = sys.argv[1] if len(sys.argv) > 1 else 'all'
CLOSE = 1e-9     # of a value, or of one pixel or metre
WORKERS = 4      # of about 200 MB each


def build(out):
    parts = next(l for l in (UI/'Makefile').read_text().splitlines() if l.startswith('JPEG_COMPONENTS = ')).split()[2:]
    flags = ['-std=c11', '-O2', '-g', '-fsanitize=address,undefined,float-cast-overflow', '-fno-sanitize-recover=all', f'-I{UI}/orion/user/image_deps_config', f'-I{UI}/vendor/libjpeg']
    source = str(UI/'apps/scener/tests/character/measurements.c')
    if PART == 'spec':
        jpeg = []
    else:
        def one(p):
            o = f'{out}-{p}.o'
            subprocess.run(['cc', '-c', '-w', '-O2', *flags[5:], f'{UI}/vendor/libjpeg/{p}.c', '-o', o], check=True)
            return o
        with ThreadPoolExecutor(4) as pool:
            jpeg = list(pool.map(one, parts))
    define = {'spec': ['-DPART_SPEC'], 'sheet': ['-DPART_SHEET'], 'drawing': ['-DPART_DRAWING']}.get(PART, [])
    subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', *flags, *define, source, *jpeg, '-o', str(out), '-lm', *subprocess.check_output(['pkg-config', '--cflags', '--libs', 'libxml-2.0'], text=True).split()], check=True)


def flat(*values):
    return [math.nan if v is None else float(v) for v in values]


def outline(spec, art, view):
    """The drawn half of silhouettes._View, which also poses a model."""
    left, top, right, bottom = art.body[view]
    x0, y0 = max(0, left-silhouettes.MARGIN), max(0, top-silhouettes.MARGIN)
    v = types.SimpleNamespace(floor=bottom-y0, top=y0, tall=bottom-top)
    v.figure = art.figure[y0:min(art.height, bottom+silhouettes.MARGIN), x0:min(art.width, right+silhouettes.MARGIN)].copy()
    v.figure[:, :left-x0] = v.figure[:, right-x0:] = False
    v.figure[:top-y0] = v.figure[v.floor:] = False
    v.body = v.arms = v.whole = np.zeros_like(v.figure)
    v.drawnAxis = silhouettes._ankle(v.figure, v.floor, v.tall) if view == 'side' else spec['body']['axes'][view]-x0
    yield f'outline.axis.{view}', [v.drawnAxis+x0]
    for i in range(10, 191):
        row, _ = silhouettes._View.row(v, spec, view, i*.005)
        yield f'outline.{view}.{i}', flat(*(row.get(k) for k in ('width', 'left', 'right', 'leg', 'total', 'gap', 'depth', 'front', 'back')))


def expected(name):
    """{name of a line: numbers} from Python."""
    spec = specs.read(name)
    art = sheets.Sheet(spec, specs.drawing(name))
    out = {'sheet.size': [art.width, art.height], 'sheet.rgb': [zlib.adler32(np.asarray(art.image).tobytes())],
           'sheet.figure': [zlib.adler32(art.figure.astype(np.uint8).tobytes())]}
    for view in sheets.VIEWS:
        out[f'sheet.body.{view}'], out[f'sheet.heads.{view}'] = art.body[view], art.heads[view]
        middle = (art.body[view][0]+art.body[view][2])/2
        out[f'sheet.left.{view}'], out[f'sheet.right.{view}'] = art.edges(middle+.5, 128)
        out[f'sheet.span-.{view}'], out[f'sheet.span+.{view}'] = art.span(middle, 200, -1), art.span(middle, 60.5, 1)
    for row in (200, 400, 600):
        out[f'sheet.ridge.{row}'] = art.ridge(row)
    if PART == 'sheet':
        return out
    d, keys = measurements.Drawing(art), specs.MEASUREMENTS
    out.update({'drawing.scale': [d.scale[v] for v in sheets.VIEWS], 'drawing.floor': [d.floor[v] for v in sheets.VIEWS], 'drawing.spread': [d.spread_arms],
                'drawing.read': [d.read[k] for k in keys], 'drawing.pixels': [d.pixels[k] for k in keys], 'drawing.rows': [d.shoulder_row, d.neck_row],
                'drawing.tip': d.tip, 'drawing.hem': d.shorts_hem if spec['garment']['shorts'] else [math.nan]*2})
    out.update({f'drawing.metres.{k}': [d.metres(k)] for k in keys})
    for i in range(191):
        h = i*.005*d.stature
        out[f'drawing.at.{i}'] = flat(d._girth(h), d.trunk(h), *d.leg(h), *d._profile(h), *d.profile(h), d.reach(h), d.row('back', h), d.height(h*300))
    for i in range(31):
        out[f'drawing.limb.{i}'] = [d.limb(i*.1)]
    out['drawing.single'] = flat(*d.fingertip(), *d.shoe(), d.sleeve_end(), d.head(), d.stance(), d.fork(), d.ahead(700.5))
    for i, (view, key, a, b) in enumerate(d.bars()):
        out[f'drawing.bar.{i}'] = flat(sheets.VIEWS.index(view), keys.index(key), *a, *b)
    if PART != 'drawing':
        for view in sheets.VIEWS:
            out.update(outline(spec, art, view))
    return out


def varied(folder, names):
    """Valid specifications with other numbers than anybody has written: moved and absent points, stated measurements, other arms."""
    rng, out = random.Random(1), []
    for i, name in enumerate(names):
        spec = specs.read(name)
        points = spec['body']['points']
        for view in points:
            for key in list(points[view]):
                if rng.random() < .25:
                    del points[view][key]
                else:
                    points[view][key] = [v+rng.uniform(-9, 9) for v in points[view][key]]
        spec['measurements'].update({k: round(rng.uniform(20, 300), 1) for k in ('head', 'shoulders', 'arms', 'legs', 'feet') if rng.random() < .5})
        for arm in ('arm', 'sideArm'):
            for station in spec['body'][arm].values():
                station[:] = [v+rng.uniform(-2, 2) for v in station]
        for view in spec['body']['axes']:
            spec['body']['axes'][view] += rng.uniform(-2, 2)
        spec['garment']['shorts'] = {} if i % 3 == 0 else {'varied': 1}
        write_spec(folder/f'{name}Varied.xml', spec)
        (folder/f'{name}Varied.jpg').symlink_to(specs.drawing(name))
        out.append(f'{name}Varied')
    return out


def damaged(tool, folder, names):
    """No file may crash the reader, whatever it holds. Every message or measurement is fine."""
    rng, bad = random.Random(2), []
    junk = [None, True, -1, 0, 1e9, -1e9, 1e300, 3.5, '', 'x', [], [1], [1, 2, 3], [[1, 2], [3, 4]], {}, {'a': 1}]
    groups = {name: [] for name in names[::5]}
    def keep(source, spec):
        name = f'damaged{sum(map(len, groups.values()))}'
        write_spec(folder/f'{name}.xml', spec)
        (folder/f'{name}.jpg').symlink_to(specs.drawing(source))
        groups[source].append(name)
    def places(at, way=()):
        for key, value in at.items() if isinstance(at, dict) else enumerate(at):
            if isinstance(value, (dict, list)):
                yield from places(value, (*way, key))
            elif isinstance(value, (int, float)):
                yield (*way, key)
    for i, source in enumerate(groups):
        # Every number that is measured with, far outside the drawing and where others lie.
        for k, way in enumerate(places({'body': specs.read(source)['body']})):
            spec = specs.read(source)
            at = spec
            for key in way[:-1]:
                at = at[key]
            at[way[-1]] = (1e300, -1e300, 0, 1e9)[(i+k) % 4]
            keep(source, spec)
        for _ in range(40):
            spec = specs.read(source)
            for _ in range(rng.choice((1, 1, 2, 6))):
                at = spec
                while keys := list(at) if isinstance(at, dict) else list(range(len(at))):
                    key = rng.choice(keys)
                    if isinstance(at[key], (dict, list)) and at[key] and rng.random() < .85:
                        at = at[key]
                        continue
                    if rng.random() < .2:
                        del at[key]
                    else:
                        at[key] = copy.deepcopy(rng.choice(junk))
                    break
            keep(source, spec)
    made = sum(groups.values(), [])
    def one(job):
        r = subprocess.run([tool, job[0], str(folder), *job[1]], capture_output=True, text=True)
        return [] if r.returncode == 0 else [f'{job[1][r.stdout.count("# ")-1]}: exit {r.returncode}\n{r.stderr[:900]}']
    jobs = [('spec', made)] * (PART == 'all') + [('same', g[i::2]) for g in groups.values() for i in range(2)]
    with ThreadPoolExecutor(WORKERS) as pool:
        for wrong in pool.map(one, jobs):
            bad += wrong
    print(f'{len(made)} damaged specifications, {len(bad)} crashes')
    return bad


def compare(tool, folder, name):
    specs.FOLDER = Path(folder)
    r = subprocess.run([tool, 'all', folder, name], capture_output=True, text=True)
    if r.returncode or '\nerror' in r.stdout:
        return name, 0, [r.stderr[-1500:] or r.stdout.splitlines()[-1]]
    ours = {k: [float(v) for v in vs] for k, *vs in (l.split() for l in r.stdout.splitlines() if l[0] != '#')}
    theirs, bad, count = expected(name), [], 0
    for key in [*theirs, *(k for k in ours if k not in theirs)]:
        a, b = [float(v) for v in theirs.get(key, ())], ours.get(key, [])
        count += len(a)
        if len(a) != len(b):
            bad.append(f'{key}: Python has {len(a)} numbers, C has {len(b)}')
        for i, (x, y) in enumerate(zip(a, b)):
            if math.isnan(x) != math.isnan(y) or abs(x-y) > CLOSE*max(1, abs(x)):
                bad.append(f'{key}[{i}]: Python {x!r}, C {y!r}')
                break
    return name, count, bad


def broken(spec):
    """Specifications with one thing wrong each."""
    def put(path, value):
        new = copy.deepcopy(spec)
        *way, last = path
        at = new
        for key in way:
            at = at[key]
        if value is KeyError:
            del at[last]
        else:
            at[last] = value
        return new
    for section in specs.SECTIONS:
        yield put([section], KeyError)
    for key in ('iris', 'chin'):
        yield put(['head', 'landmarks', key], KeyError)
        yield put(['head', 'landmarks', key], None)
    for path, value in {
        'head.landmarks.mouth': [0, 2000], 'head.landmarks.browPeak': [36, 955], 'head.landmarks.iris': [90, 829], 'head.front.eyeY': 700, 'head.front.half': 'middle',
        'body.levels.knee': 420.5, 'body.levels.hem': 90, 'body.arm.elbow': [1, 2], 'body.arm.wrist': [262.4, 500, 12.8], 'body.sideArm.sleeve': [780, 300, 30],
        'body.points.front.neck': [900, 95], 'body.points.front.chest': [1, 2, 3], 'body.points.front.hips': ['a', 2], 'body.points.side.waistBack': [813.5, 'b'],
        'body.points.front.knees': [1, 2], 'body.points.top': {'x': [1, 2]}, 'body.points.side': {}, 'body.points': {}, 'body.knot': [[[1, 2, 3], [2, 3, 4]]],
        'body.tie': [[1, 2], [3, 4], [5, 6]], 'props': ['tie', 'sword', 'axe'], 'paint.edges': [{'view': 'side', 'path': [[1, 2], [1, 3]]}], 'paint.bands': [{'side': [1, 2]}],
        'paint.covers': [{'area': [[1, 2], [2, 3]], 'what': 'x'}], 'paint.accents': [[1, 2, 3]]*3, 'paint.extra': 1, 'paint.another': 1,
        'paint.stripe': {'inset': [3, 30], 'path': [[1, 5], [1, 5]], 'half': 31}, 'measurements.height': 4, 'measurements.chest': 100, 'measurements.ears': 3,
        'measurements.legs': -1, 'measurements.arms': 'long', 'head.side.behindEar': 'hat', 'garment.sleeve.kind': 'puffy', 'garment.sleeve.armpit': .07,
        'head.hair': {'wig': 1, 'afro': 2, 'fullness': 9, 'curls': {'count': 90, 'height': .1}, 'locks': [{'view': 'top', 'root': [1, 2], 'tip': [1, 2]}], 'bun': {'side': [1, 2]},
                      'tresses': [[[1, 2, 3, 4, 5], [1, 2, 3, 4, 0]]]},
        'head.hatBrim': {'front': [5, 900], 'side': [[600, 700], [700, 710]], 'thickness': 3, 'cloth': [300, 700]}, 'drawingSHA256': None, 'measurements.height ': True,
    }.items():
        yield put([k.strip() for k in path.split('.')], value)
    for key in specs.PAINT:
        yield put(['paint', key], KeyError)
    brim = {'front': [5, 900], 'side': [[600, 700], [700, 710]], 'thickness': 3, 'cloth': [300, 700]}
    for change in ({}, {'front': [900, 5]}, {'front': [5., 900]}, {'thickness': 0}, {'cloth': [1, 700]}, {'side': [[600, 700]]}, {'more': 1}):
        new = put(['props'], ['hatBrim'])
        new['head']['hatBrim'] = dict(brim, **change)
        yield new
    for props, body in ((['tie'], dict(tie=[[1, 2]])), (['bag'], {}), (['waistKnot'], dict(knot=[[[1, 2, 3]]])), (['waistKnot'], dict(knot=[[[1, 2, 3], [1, 3, 3]]]*3)), (['waistKnot'], dict(knot=[]))):
        new = put(['props'], props)
        new['body'].update(body)
        yield new


def check_specs(tool, folder):
    """Valid files have no problems. Broken ones give the same words as in Python."""
    def ours(where, names):
        text = subprocess.run([tool, 'spec', str(where), *names], capture_output=True, text=True, check=True).stdout
        return {block.split('\n', 1)[0]: block.split('\n', 1)[1].splitlines() for block in text.split('# ')[1:]}
    bad = [f'{k}: {v}' for k, v in ours(specs.FOLDER, specs.names()).items() if v]
    count = 0
    want = {}
    here, sources = specs.FOLDER, specs.names()[::5]
    for source in sources:
        specs.FOLDER = here
        spec = specs.read(source)
        specs.FOLDER = folder
        for new in broken(spec):
            name, count = f'broken{count}', count+1
            write_spec(folder/f'{name}.xml', new)
            (folder/f'{name}.jpg').symlink_to(here/f'{source}.jpg')
            try:
                specs.load.__wrapped__(name)
                want[name] = []
            except specs.SpecError as e:
                want[name] = [p.replace('\n', ' ') for p in e.problems]
            except KeyError:   # load() looks for the hash even after it was found missing
                want[name] = specs.problems(new)
    got = ours(folder, want)
    specs.FOLDER = here
    for name in want:
        if got.get(name) != want[name]:
            bad.append(f'{name}:\n  Python {want[name]}\n  C      {got.get(name)}')
    malformed = (
        '', '<', '<array/>', '<character><a></character>',
        '<character><a type="number">oops</a></character>',
        '<character>' + '<a>' * 100000,
        '<character><name type="bool">maybe</name></character>',
        '<character/> trailing', '<character><paint type="string">x</paint></character>',
    )
    for text in malformed:
        (folder/'junk.xml').write_text(text)
        found = ours(folder, ['junk'])['junk']
        if not found:
            bad.append(f'no message for {text[:20]!r}')
    if not ours(folder, ['absent'])['absent']:
        bad.append('no message for a missing file')
    print(f'{len(want)} broken specifications, {sum(map(len, want.values()))} messages')
    return bad


def main():
    with tempfile.TemporaryDirectory() as folder:
        tool = Path(folder)/'tool'
        build(tool)
        bad = []
        if PART in ('spec', 'all'):
            (Path(folder)/'specs').mkdir()
            bad += check_specs(str(tool), Path(folder)/'specs')
        if PART != 'spec':
            total, where = 0, Path(folder)/'varied'
            where.mkdir()
            jobs = [(str(specs.FOLDER), n) for n in specs.names()]
            if PART != 'sheet':
                jobs += [(str(where), n) for n in varied(where, specs.names())]
                bad += damaged(str(tool), where, specs.names())
            with ProcessPoolExecutor(WORKERS) as pool:
                for name, count, wrong in pool.map(compare, [str(tool)]*len(jobs), *zip(*jobs)):
                    total += count
                    print(f'{name}: {count} numbers, {len(wrong)} lines differ')
                    bad += [f'{name} {w}' for w in wrong[:12]]
            print(f'{total} numbers compared')
        print('\n'.join(bad[:60]))
        sys.exit(bool(bad))


if __name__ == '__main__':
    main()
