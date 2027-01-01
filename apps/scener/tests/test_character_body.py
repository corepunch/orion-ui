#!/usr/bin/env python3
"""Compare the bodies that the character plugin builds with basemesh's Python, step by step.

    cd BASEMESH; python UI/apps/scener/tests/test_character_body.py record        a minute or two: Python's result after every step
    cd BASEMESH; python UI/apps/scener/tests/test_character_body.py PART [NAME...]
    cd BASEMESH; python UI/apps/scener/tests/test_character_body.py damaged       broken specifications and base files, under sanitizers

PART is one of picture sections cuts portrait skull ears simplify loops torso stance measure apply follow hair wear, or `all` for
the whole way from the base body to the curls. Those depend on the chart, which the plugin does not lay out yet. Every other part starts from what Python had before it. The records lie in basemesh's build/characters.
"""
import json, math, os, random, subprocess, sys, tempfile
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from dataclasses import asdict
from pathlib import Path

sys.path.insert(0, os.getcwd())
sys.dont_write_bytecode = True
import numpy as np
from tools.characters import bodyfile as base, specs

UI = Path(__file__).resolve().parents[3]
STATES = specs.ROOT/'build'/'characters'/'states'
WORKERS = 3
# Scener builds many characters in one process, so nothing may rely on fresh memory being empty.
os.environ['ASAN_OPTIONS'] = 'max_malloc_fill_size=2000000000:malloc_fill_byte=190'
FRAMES = dict(idle=(0, 40), walk=range(38), jump=(0, 30))
# The step whose result a part starts from, and what it is compared in.
BEFORE = dict(picture='base', sections='base', cuts='base', portrait='base', skull='portrait', ears='skull', simplify='ears', loops='apply', torso='apply',
              stance='apply', measure='simplify', apply='simplify', follow='apply', hair='relax', wear='relax', all='base')
PLACE, SHARE, TEXEL = 1e-6, 2e-6, 1e-4   # metres, weights and directions, texels
LOOSE = {'picture.filled': 2e-2, 'mesh.normal': 2e-4, 'mesh.chart': TEXEL, 'wear.normal': 1e-4}
DOME = .0611                             # metres under the top of the head, see landmarks.crown_uv
SPOILT = 240
GROUPS = 'torso', 'trousers', 'service-arm', 'ankle', 'shoe', 'sole', 'cuff', 'hand', 'head', 'neck'


def state(skin, tracks, weld=None, groups=None, chart=None, anchors=None, **more):
    """Everything about a mesh and its skeleton, as the plugin reads and writes it."""
    points, normals = skin.pose('bind')
    out = dict(base.skeleton(tracks), **base.records(skin.weights, 'body.'))
    out.update({'mesh.points': np.array(points), 'mesh.normals': np.array(normals), 'mesh.shade': np.frombuffer(skin.model['colors'], '<f4').reshape(-1, 4)[:, 0]})
    out['mesh.chart'] = np.zeros((len(points), 2)) if chart is None else np.asarray(chart, float)
    if weld is not None:
        out['mesh.weld'] = np.asarray(weld).astype('i4')
    out.update(base.lists('faces.', groups or {}))
    out.update(base.lists('section.', skin.model['sections']))
    out.update(base.lists('anchor.', anchors or {}))
    return {**out, **more}


def spy(module, name, calls):
    """Keep the arguments and the result of every call of a function."""
    plain = getattr(module, name)
    def watched(*args, **named):
        args = [list(a) if hasattr(a, '__next__') else a for a in args]
        found = plain(*args, **named)
        found = list(found) if hasattr(found, '__next__') else found
        # Python goes on writing into some of the tables it gets back.
        calls.setdefault(name, []).append((args, named, dict(found) if isinstance(found, dict) else found))
        return found
    setattr(module, name, watched)


def placed(prefix, table):
    return {prefix+'.at': np.array(list(table), 'i4'), prefix+'.place': np.array(list(table.values()), float)}


def drawn_parts(name):
    """What the picture and the sections of the drawn body hold."""
    from tools.characters import sheets, skull
    from tools.characters.measurements import drawing
    from tools.characters.sections import sections
    art, (body, arm) = sheets.sheet(name), sections(name)
    spots = np.random.default_rng(3).uniform((-3, -3), (art.width+3, art.height+3), (400, 2))
    soft = {f'picture.blur.{k}': np.stack([art.sample(x, y, blur=k)[0] for x, y in spots]) for k in range(4)}
    picture = {'picture.covered': art.covered, 'picture.solid': art.solid, 'picture.rgb': art.rgb[::5, ::7].copy(), 'picture.filled': art.filled[::5, ::7].astype('f4'), 'in.spots': spots, **soft}
    from PIL import Image, ImageFilter
    grey = art.image.convert('L').filter(ImageFilter.GaussianBlur(.8))
    picture['picture.grey'] = np.asarray(grey)
    heights = np.linspace(0, drawing(name).stature*1.02, 120)
    stations = np.linspace(0, 2, 41)
    def sections_of(read):
        return np.array([np.r_[c, o, w, d] for c, o, w, d in (arm.section(t, read(t)) for t in stations)])
    lines = {'trunk.heights': body.heights, 'trunk.trunk': body.trunk_line, 'trunk.arm': body.arm_line, 'trunk.outer': body.outer_line,
             'in.heights': heights, 'trunk.half': [body.trunk(h) for h in heights], 'trunk.ridge': [body.ridge(h/4) for h in heights],
             'trunk.moved.front': [body.moved('front', k) for k in ('neck', 'armpit', 'chest', 'waist', 'hips')],
             'trunk.moved.side': [body.moved('side', k+e) for k in ('chest', 'waist', 'hips') for e in ('Front', 'Back')],
             'arm.numbers': [arm.armpit, arm.spread, arm.radius, arm.start, arm.top, arm.shoulder, *arm.stops], 'arm.side': np.asarray(arm.side),
             'in.stations': stations, 'arm.sections': sections_of(lambda t: None), 'arm.read': sections_of(lambda t: (t+.3) % 2),
             'arm.hem': [arm.hem(), *arm.hem_reach()], 'arm.hems': np.concatenate([[len(v), *v] for v in arm._hems()])}
    head = skull.Drawn(name, 1.)
    points = np.random.default_rng(4).uniform((-.5, -.2, -.6), (.5, 1.2, .6), (60, 3))
    drawn = {'skull.numbers': [*head.crowns, head.chin, head.scale, head.factor, *head.ear], 'skull.outer': head.outer, 'skull.half': head.half,
             'skull.front': head.front, 'skull.back': head.back, 'skull.rows': np.asarray(head.rows), 'in.points': points,
             'skull.places': np.stack([np.stack(p, -1) for p in head.places(points)], 1)}
    return picture, lines, drawn


def record(name, out=STATES):
    """Run basemesh's own steps and save what each leaves behind."""
    import contextlib, io
    from dataclasses import replace
    from src.harbor_district import pipeline
    from src.harbor_district.wardrobe import Wardrobe
    from tools.characters.sections import sections as body_sections
    from tools.characters import accessories, chart_relax, cuts, ears, fitting, hair, heads, landmarks, outline, skull, torso, yoke
    folder, calls = Path(out)/name, {}
    folder.mkdir(parents=True, exist_ok=True)
    def save(step, values):
        base.write(folder/f'{step}.bin', values)
    spec = specs.load(name)
    for part, values in zip(('picture', 'sections', 'drawn'), drawn_parts(name)):
        save(part, values)
    for module, function in ((yoke, 'holds'), (yoke, 'rings'), (torso, 'rings'), (torso, 'sleeve'), (torso, 'stance')):
        spy(module, function, calls.setdefault(module.__name__.split('.')[-1], {}))
    tracks = pipeline.poses('male')
    with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
        work = Path(tmp)
        character = base._prepared(Wardrobe(work, joined_hands=True), tracks, spec['garment'])
        character.material.skin = cuts.cut(character.skin, tracks, name)
        face = heads.portrait(name, work, character.panels)
        skin, _, weld, groups, chart = character.pixels(256, master=work/'Source.png', work=work, portrait=face)
    skin, anchors = landmarks.depth(character, skin, face, spec['head']['side']['ear'][0], {})
    skin, weld, chart = landmarks.close_lips(skin, tracks, groups, weld, chart, anchors)
    skin, weld, chart = landmarks.crease_edges(skin, tracks, groups, weld, chart, anchors)
    tracks = dict(tracks, clips={k: dict(tracks['clips'][k], frames=[tracks['clips'][k]['frames'][i] for i in v]) for k, v in FRAMES.items()})
    from src.harbor_district import rig
    skin = rig.Skin(skin.model, tracks)
    now = lambda **more: state(skin, tracks, weld, groups, chart, anchors, **more)
    save('portrait', now(**{'in.hem': np.array([float(body_sections(name)[1].hem())])}))
    rim = ears.rims(skin)
    skin = skull.shape(name, skin, tracks, {'portrait': {}}, anchors)
    save('skull', now(**{'in.rim': rim, 'ears.rim': rim}))
    if spec['head']['side'].get('behindEar', ears.HAIR) == ears.HAIR:
        skin, weld, chart = ears.cover(skin, tracks, groups, weld, chart, anchors, rim)
    save('ears', now())
    skin, weld, chart = yoke.simplify(skin, tracks, groups, weld, chart, anchors)
    build = fitting.measure(name, skin, {})
    flat = np.hstack([np.ravel(v) for v in asdict(build).values()])
    save('simplify', now(**{'build': flat}))
    skin, tracks = fitting._apply(skin, tracks, build)
    (yoked, turned), hair_height = (calls['yoke'], calls['torso']), build.height-build.crown
    applied = now(**{'in.hair': [hair_height]})
    skin, tracks = outline.follow(skin, tracks, name, hair_height)
    (body, arm, flat_points, _, collar, middle), _, loops = yoked['rings'][-1]
    (_, points, _, _), _, trunk = turned['rings'][-1]
    (_, _, _, _, joints), _, sleeve = turned['sleeve'][-1]
    (hold_points, *_), _, holds = yoked['holds'][-1]
    applied.update({'in.flat': flat_points, 'in.collar': np.array(collar), 'in.middle': [middle], 'in.points': points, 'in.joints': joints, 'in.holdPoints': hold_points})
    applied.update({'loops.levels': yoke.levels(body, arm), **placed('loops', loops), **placed('torso', trunk), **placed('sleeve', sleeve)})
    applied.update({'holds.at': np.array(list(holds), 'i4'), 'holds.shares': np.array([(*[x for s in h for x in s], *[-1, 0]*(3-len(h))) for h in holds.values()], float)})
    (frames, _, names, _, _, mid, nose, crown, *tips), named, stood = next(c for c in turned['stance'] if len(c[0][0]) > 1)
    tips = (tips or [named.get('tips')])[0] or {}
    four = lambda frames: np.concatenate([np.asarray(f) for f in frames])
    applied.update({'in.frames': four(frames), 'in.stance': [mid, nose, crown], 'stance.frames': four(stood)})
    if tips:
        applied['in.tips'] = np.array([tips[s] for s in ('Left', 'Right')])
    save('apply', applied)
    save('follow', now())
    chart = yoke.unfold(skin, groups, weld, chart)
    skin, chart = chart_relax.body(skin, tracks, groups, chart, anchors['chin'])
    save('relax', now())
    props = accessories.parts(skin, name, anchors['chin'])
    worn = {'wear.count': [len(props)]}
    for i, p in enumerate(props):
        worn.update({f'wear.{i}.joint': [tracks['names'].index(p.joint)], f'wear.{i}.point': np.asarray(p.positions), f'wear.{i}.normal': np.asarray(p.normals),
                     f'wear.{i}.tex': np.asarray(p.uv), f'wear.{i}.face': np.asarray(p.faces).astype('i4')})
    save('wear', worn)
    skin, weld, chart = hair.grow(name, skin, tracks, groups, weld, chart, anchors)
    save('hair', now())


def program(part, out, checked=True):
    """Compile the driver with only the modules this part needs."""
    jpeg = next(l for l in (UI/'Makefile').read_text().splitlines() if l.startswith('JPEG_COMPONENTS = ')).split()[2:]
    include = [f'-I{UI}/orion/user/image_deps_config', f'-I{UI}/vendor/libjpeg']
    def one(p):
        o = f'{out}-{p}.o'
        subprocess.run(['cc', '-c', '-w', '-O2', *include, f'{UI}/vendor/libjpeg/{p}.c', '-o', o], check=True)
        return o
    with ThreadPoolExecutor(4) as pool:
        jpeg = list(pool.map(one, jpeg))
    care = ['-fsanitize=address,undefined,float-cast-overflow', '-fno-sanitize-recover=all', '-ftrivial-auto-var-init=pattern'] if checked else []
    subprocess.run(['cc', '-std=c11', '-O2', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-Wno-undefined-internal', *care, *include, f'-DPART_{part.upper()}',
                    str(UI/'apps/scener/tests/character/body.c'), *jpeg, '-o', str(out), '-lm'], check=True)


EXPECTED = dict(picture='picture', sections='sections', cuts='portrait', portrait='portrait', skull='skull', ears='ears', simplify='simplify', loops='apply', torso='apply',
                stance='apply', measure='simplify', apply='apply', follow='follow', hair='hair', wear='wear', all='relax')
KEYS = dict(picture=('picture.',), sections=('trunk.', 'arm.'), loops=('loops.', 'holds.'), torso=('torso.', 'sleeve.'), stance=('stance.',), measure=('build',), wear=('wear.',))


def far(key, want, got, part):
    """How far two arrays lie apart against what is allowed. Above one they differ."""
    want, got = np.asarray(want, float), np.asarray(got, float)
    if want.shape != got.shape:
        return math.inf
    if not want.size:
        return 0.
    exact = key.startswith(('faces.', 'section.', 'anchor.', 'mesh.weld', 'picture.solid', 'picture.covered', 'picture.grey', 'ears.', 'trunk.moved')) or key.endswith(('.at', '.count', '.joint', '.face'))
    usual = SHARE if key in ('body.weight', 'mesh.shade', 'build', 'holds.shares') else 1e-3 if key.startswith('picture') else 1e-7 if key.startswith(('trunk', 'arm', 'skull')) else PLACE
    allowed = 0 if exact else LOOSE.get(key.replace('normals', 'normal'), LOOSE.get(key[:5]+key[6:] if key[:5] == 'wear.' else key, usual))
    if key.startswith('wear.') and key.endswith('normal'):
        allowed = LOOSE['wear.normal']
    apart = np.nan_to_num(np.abs(want-got), nan=math.inf if (np.isnan(want) != np.isnan(got)).any() else 0.).max()
    return 0. if apart <= allowed else apart/max(allowed, 1e-300) if allowed else math.inf


def compare(part, want, got):
    """Lines about everything that differs, and how many numbers were compared."""
    prefixes = KEYS.get(part, ('mesh.', 'faces.', 'section.', 'anchor.', 'rig.', 'body.starts', 'body.joint', 'body.weight', *(('skull.',) if part == 'skull' else ()), *(('wear.', ) if part == 'all' else ())))
    bad, seen = [], 0
    worn = None
    if part in ('cuts', 'portrait'):
        head = np.unique(np.concatenate([want['faces.head'], want['faces.neck']]))
        worn = np.setdiff1d(np.arange(len(want['mesh.weld'])), head)
        # Python also evens out the chart of the dome here. In the plugin that belongs to the charts of the whole body.
        height = want['mesh.points'].reshape(-1, 3)[:, 1]
        low = head[height[head] < height.max()-DOME]
    for key in sorted(k for k in want if k.startswith(prefixes)):
        if key not in got:
            bad.append(f'{key} is missing')
            continue
        a, b = want[key], got[key]
        # Only the body is finished by the cuts. The head gets its normals from the skull, and the clothes their chart later on.
        if worn is not None and key in ('mesh.points', 'mesh.normals', 'mesh.chart') and a.size == b.size:
            rows = worn if part == 'cuts' or key == 'mesh.normals' else low if key == 'mesh.chart' else np.arange(len(want['mesh.weld']))
            a, b = a.reshape(len(want['mesh.weld']), -1)[rows], b.reshape(len(want['mesh.weld']), -1)[rows]
        # The records keep a few frames of every take.
        take = key.removeprefix('rig.take.')
        if BEFORE[part] == 'base' and take in FRAMES:
            frames = np.asarray(FRAMES[take])
            b = b.reshape(-1, a.size//len(frames))[frames].ravel()
        if part == 'cuts' and key == 'mesh.chart' or part == 'all' and key in ('mesh.chart', 'mesh.weld'):
            continue
        seen += a.size
        apart = far(key, a, b, part)
        if apart > 0:
            where = int(np.nanargmax(np.abs(np.asarray(a, float)-np.asarray(b, float)))) if a.shape == b.shape else None
            detail = f'sizes {a.size} and {b.size}' if where is None else f'at {where} of {a.size}: Python {np.ravel(a)[where]:.9g}, C {np.ravel(b)[where]:.9g}, {int((np.abs(np.asarray(a, float)-np.asarray(b, float)) > 1e-5).sum())} by more than 1e-5'
            bad.append(f'{key}: {detail}')
    return bad, seen


def check(job):
    part, name, tool, folder = job
    before = base.PATH if BEFORE[part] == 'base' else STATES/name/f'{BEFORE[part]}.bin'
    extra = STATES/name/('drawn.bin' if part == 'skull' else f'{EXPECTED[part]}.bin')
    out = Path(folder)/f'{name}.bin'
    done = subprocess.run([tool, str(specs.FOLDER), name, str(before), str(extra), str(out)], capture_output=True, text=True)
    if done.returncode:
        return name, [f'the program stopped: {(done.stderr or done.stdout)[:3000]}'], 0
    want = base.read(STATES/name/f'{EXPECTED[part]}.bin')
    if part == 'skull':
        want.update(base.read(extra))
    if part == 'all':
        want.update(base.read(STATES/name/'wear.bin'))
    return name, *compare(part, want, base.read(out))


def junk_specs(folder, names):
    """Specifications with a few values replaced, moved far away or taken out."""
    rng = random.Random(7)
    junk = [None, True, -1, 0, 1e9, -1e300, 3.5, '', 'x', [], [1], [1, 2, 3], [[1, 2], [3, 4]], {}, {'a': 1}]
    for k in range(SPOILT):
        source = names[k % len(names)]
        spec = specs.read(source)
        for _ in range(rng.choice((1, 1, 1, 2, 5))):
            at = spec
            while keys := list(at) if isinstance(at, dict) else list(range(len(at))):
                key = rng.choice(keys)
                if isinstance(at[key], (dict, list)) and at[key] and rng.random() < .9:
                    at = at[key]
                    continue
                value = at[key]
                if isinstance(value, (int, float)) and not isinstance(value, bool) and rng.random() < .6:
                    at[key] = value+rng.choice((-1, 1))*rng.choice((.5, 3, 12, 60, 400))
                elif rng.random() < .15:
                    del at[key]
                else:
                    at[key] = rng.choice(junk)
                break
        name = f'spoilt{k}'
        (folder/f'{name}.json').write_text(json.dumps(spec))
        (folder/f'{name}.jpg').symlink_to(specs.drawing(source))
        yield folder, name, base.PATH


def junk_bases(folder, names):
    """Base files with wrong numbers, missing arrays or a missing end."""
    rng, whole = np.random.default_rng(8), base.read(base.PATH)
    keys = list(whole)
    for k in range(SPOILT//2):
        path, arrays = folder/f'base{k}.bin', dict(whole)
        for key in rng.choice(keys, int(rng.choice((1, 1, 3)))):
            array = whole[key].copy()
            if not array.size or rng.random() < .1:
                del arrays[key]
                continue
            spots = rng.integers(0, array.size, 1+array.size//50)
            array[spots] = rng.choice((-1, 7, 1000, 2**31-1)) if array.dtype.kind == 'i' else rng.choice((np.nan, np.inf, 0, 50.)) if array.dtype.kind == 'f' else 255
            arrays[key] = array[:max(1, array.size//2)] if rng.random() < .15 else array
        base.write(path, arrays)
        if k % 8 == 0:
            path.write_bytes(path.read_bytes()[:int(rng.integers(0, path.stat().st_size))])
        yield specs.FOLDER, names[k % len(names)], path


def damaged(folder, names):
    """Whatever the files hold, the plugin makes a body or says what is wrong. It never crashes, for scener would crash with it."""
    folder = Path(folder)
    program('all', folder/'body')
    def one(job):
        where, name, path = job
        r = subprocess.run([str(folder/'body'), str(where), name, str(path), str(path), os.devnull], capture_output=True, text=True, timeout=120)
        return '' if r.returncode in (0, 1) and 'Sanitizer' not in r.stderr and 'runtime error' not in r.stderr and (r.returncode == 0 or r.stderr.strip()) else f'{name} {path.name}: {r.returncode}\n{r.stderr[:1500]}', r.returncode
    with ThreadPoolExecutor(WORKERS) as pool:
        found = list(pool.map(one, [*junk_specs(folder, names), *junk_bases(folder, names)]))
    bad = [text for text, _ in found if text]
    print(*bad[:6], sep='\n')
    print(f'{len(found)} damaged files, {sum(code == 0 for _, code in found)} still made a body, {len(bad)} crashes')
    return int(bool(bad))


def main():
    part, names = (sys.argv+['all'])[1], sys.argv[2:] or specs.names()
    if part == 'record':
        base.build()
        with ProcessPoolExecutor(WORKERS) as pool:
            list(pool.map(record, names))
        return 0
    if part == 'damaged':
        with tempfile.TemporaryDirectory() as folder:
            return damaged(folder, names)
    with tempfile.TemporaryDirectory() as folder:
        tool = str(Path(folder)/'body')
        program(part, tool)
        with ThreadPoolExecutor(WORKERS) as pool:
            found = list(pool.map(check, [(part, n, tool, folder) for n in names]))
    for name, bad, _ in found:
        for line in bad[:12]:
            print(f'{name}: {line}')
    wrong = sum(bool(bad) for _, bad, _ in found)
    print(f'{part}: {sum(n for *_, n in found)} numbers for {len(found)} characters, {wrong} characters differ')
    return int(wrong > 0)


if __name__ == '__main__':
    sys.exit(main())
