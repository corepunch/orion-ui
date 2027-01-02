#!/usr/bin/env python3
"""Model and panel plugins: the bundled ones work; missing, outdated and broken ones give a message and nothing worse.

    python3 apps/scener/tests/test_plugins.py scener-binary build/scener-plugins [--no-render]

Needs a C compiler. Panels open the editor, so they need a graphical session.
"""
import json, os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

BIN, PLUGINS = (str(Path(p).resolve()) for p in sys.argv[1:3])
RENDER = '--no-render' not in sys.argv
APP = Path(__file__).resolve().parent.parent
EXT = '.dylib' if sys.platform == 'darwin' else '.so'
HEAD = '<camera name="C" pos="0 100 400" look="0 90 0"/><sun dir="0 -1 -1"/>'
JOINT = 'b->joint(b->context,&(scener_model_joint_t){-1,{0,0,0},{0,0,0,1},{1,1,1},0});'
PART = ('static scener_model_vertex_t v[4]={{{0,0,0},{0,0,1},{0,0},1,{0},{1}},{{1,0,0},{0,0,1},{0,0},1,{0},{1}},{{0,1,0},{0,0,1},{0,0},1,{0},{1}},{{0,0,-1},{0,0,1},{0,0},1,{0},{1}}};'
        'static uint32_t t[12]={0,1,2,0,2,3,0,3,1,1,3,2}; scener_model_part_t p={v,t,4,4,-1,{1,1,1},1,0,0,0};')
GOOD = JOINT + PART + 'b->part(b->context,&p);'
folder = tempfile.TemporaryDirectory()
ROOT = Path(folder.name)


def library(where, name, source, *flags):
    where.mkdir(exist_ok=True)
    c = where / f'{name}.c'
    c.write_text(source)
    subprocess.run(['cc', '-std=c11', '-fPIC', '-dynamiclib' if sys.platform == 'darwin' else '-shared', f'-I{APP}/sdk/include', *flags, str(c), '-o', str(where / (name + EXT))], check=True)


def model_source(body, ident='t', abi='SCENER_MODEL_ABI', build='build'):
    return (f'#include <scener/model.h>\n#include <math.h>\nstatic const char *build(const scener_model_builder_t *b){{(void)b;{body} return 0;}}\n'
            f'static const scener_model_plugin_t p={{{abi},{ident},{build}}};\nSCENER_LIBRARY({{SCENER_MODEL,&p}})\n')


def run(*args, plugins=PLUGINS):
    r = subprocess.run([BIN, *map(str, args)], capture_output=True, text=True, env=dict(os.environ, SCENER_PLUGIN_PATH=str(plugins)))
    assert r.returncode >= 0, f'{args}: crashed with signal {-r.returncode}\n{r.stderr}'
    return r.returncode, r.stdout + r.stderr


def scene(name, body):
    path = ROOT / f'{name}.blks'
    path.write_text(f'<scene>{HEAD}{body}</scene>')
    return path


# The bundled model: attributes reach it, clips move it, elements that agree share one build, unread attributes are reported.
box = scene('box', '<model name="a" plugin="box" size="60 180 40"/>')
rc, out = run('--check', box, '--strict')
assert rc == 0, out
size = lambda path, *args: json.loads(run('--query', path, *args)[1])['bounds']
assert [round(v) for v in size(box)['min'] + size(box)['max']] == [-30, 0, -20, 30, 180, 20], size(box)
bent = scene('bent', '<model name="a" plugin="box" size="60 180 40" clip="bend"/>')
assert size(bent, '--time', '0.5')['min'][0] < -60 and round(size(bent, '--time', '1')['min'][0]) == -30
assert size(bent, '--time', '1.5')['max'][0] > 60
for text, body in {"no clip 'fly'; it has bend, nod": 'plugin="box" clip="fly"', 'size needs three positive lengths': 'plugin="box" size="1 2"',
                   "no model plugin 'none' is installed": 'plugin="none"', 'needs the path of a .glb': ''}.items():
    rc, out = run('--check', scene('bad', f'<model name="a" {body}/>'))
    assert rc == 1 and text in out, f'{text}: {out}'
rc, out = run('--check', scene('typo', '<model name="a" plugin="box" sise="1 1 1"/>'))
assert "'sise'" in out, out
rc, out = run('--check', scene('long', f'<model name="a" plugin="{"x" * 300}"/>'), '--time', '1')
assert rc == 1 and 'is installed' in out, out

# The character needs basemesh's files. Without them it says what is missing.
if (Path(PLUGINS) / f'model_character{EXT}').exists():
    for text, body in {'character needs the name': '', 'nobody.xml': 'character="nobody"', 'without a path': 'character="../nobody"',
                       'atlas is 256 or 512': 'character="nobody" atlas="256px"'}.items():
        rc, out = run('--check', scene('nobody', f'<model name="a" plugin="character" {body}/>'))
        assert rc == 1 and text in out, f'{text}: {out}'
    for invalid in ('../escape/1', 'cast/0', 'cast/1/extra', 'cast', '/1'):
        rc, out = run('--check', scene('badpack', f'<model name="a" plugin="character" characters="pack:{invalid}" character="a"/>'))
        assert rc == 1 and 'Invalid character folder' in out, out
    if os.environ.get('BASEMESH'):
        from xml.sax.saxutils import quoteattr
        characters = Path(os.environ['BASEMESH']).resolve() / 'characters'
        sys.path.insert(0, str(APP / 'tools/character'))
        import pack
        archive = ROOT / 'cast.scenerpack'
        pack.build(characters.parent, 'cast', 1, archive)
        os.environ['SCENER_ASSET_ROOT'] = str(ROOT / 'asset library')
        installed = pack.unpack(archive, Path(os.environ['SCENER_ASSET_ROOT']))
        specs = sorted(characters.glob('*.xml'))
        assert specs and all((installed / 'characters' / spec.name).read_bytes() == spec.read_bytes() for spec in specs)
        for source in (str(characters), 'pack:cast/1'):
            for width in (256, 512):
                cast = ''.join(f'<model name="c{i}" plugin="character" pos="{300*i} 0 0" '
                               f'characters={quoteattr(source)} character={quoteattr(spec.stem)} atlas="{width}"/>'
                               for i, spec in enumerate(specs))
                rc, out = run('--check', scene('cast', cast))
                assert rc == 0, out

# Plugins that cannot be used are named and skipped; the good one beside them still works.
bad = ROOT / 'models'
library(bad, 'a_good', model_source(GOOD, '"good"'))
library(bad, 'b_old', model_source(GOOD, '"old"', abi='0'))
library(bad, 'c_new', model_source(GOOD, '"new"', abi='SCENER_MODEL_ABI+1'))
library(bad, 'd_empty', 'int nothing;')
library(bad, 'e_null', '#include <scener/model.h>\nSCENER_EXPORT const scener_library_t *scener_get_library(void){return 0;}')
library(bad, 'f_nameless', model_source(GOOD, '0'))
library(bad, 'g_buildless', model_source(GOOD, '"less"', build='0'))
library(bad, 'h_twice', model_source(GOOD, '"good"'))
(bad / f'i_text{EXT}').write_text('not a library')
rc, out = run('--check', scene('good', '<model name="a" plugin="good"/>'), plugins=bad)
assert rc == 0, out
for name, text in dict(b_old='was built for ABI 0', c_new='rebuild it', d_empty='exports no', e_null='exports no', f_nameless='no id', g_buildless='build function',
                       h_twice='repeats the id', i_text='cannot load').items():
    assert any(name in line and text in line for line in out.splitlines()), f'{name}: {text}\n{out}'
rc, out = run('--check', scene('old', '<model name="a" plugin="old"/>'), plugins=bad)
assert rc == 1 and "no model plugin 'old'" in out, out

# One library can hold several plugins. One that cannot be used leaves the others.
two = model_source(GOOD, '"one"').replace('SCENER_LIBRARY(', 'static const scener_model_plugin_t q={SCENER_MODEL_ABI,"two",build}, r={0,"three",build};\nSCENER_LIBRARY({(scener_kind_t)9,&q},{SCENER_MODEL,&r},{SCENER_MODEL,0},{SCENER_MODEL,&q},')
library(ROOT / 'two', 'two', two)
library(ROOT / 'two', 'late', '#include <scener/plugin.h>\nSCENER_EXPORT const scener_library_t *scener_get_library(void){static const scener_library_t l={SCENER_LIBRARY_ABI+1,1,0};return &l;}')
rc, out = run('--check', scene('two', '<model name="a" plugin="one"/><model name="b" plugin="two"/>'), plugins=ROOT / 'two')
assert rc == 0 and all(text in out for text in ('unknown kind, 9', 'was built for ABI 0', 'describes nothing', 'built for library ABI 2')), out

# What a plugin adds is checked, and the first mistake is the error.
TRACK = 'static float q[2]={0,1},w[8]={0,0,0,1,0,0,0,1}; scener_model_track_t k={0,0,SCENER_MODEL_TURN,2,q,w};'
mistakes = {
    'adds no parts': JOINT, 'out of gas': 'return "out of gas";',
    'invalid joint': 'b->joint(b->context,&(scener_model_joint_t){0,{0,0,0},{0,0,0,1},{1,1,1},0});' + GOOD,
    'invalid joint ': 'b->joint(b->context,&(scener_model_joint_t){-1,{NAN,0,0},{0,0,0,1},{1,1,1},0});' + GOOD,
    'no size': 'b->joint(b->context,&(scener_model_joint_t){-1,{0,0,0},{0,0,0,1},{0,0,0},0});' + GOOD,
    'joints after parts': GOOD + JOINT,
    'invalid vertex': PART + 'b->part(b->context,&p);', 'invalid vertex ': JOINT + PART + 'v[1].joint[0]=1;b->part(b->context,&p);',
    'weight or triangle': JOINT + PART + 'v[2].weight[0]=0;b->part(b->context,&p);', 'or triangle': JOINT + PART + 't[4]=4;b->part(b->context,&p);',
    'no triangles': JOINT + PART + 'for(int i=0;i<12;i++)t[i]=0;b->part(b->context,&p);',
    'invalid part': JOINT + PART + 'p.image=0;b->part(b->context,&p);', 'invalid part ': JOINT + 'b->part(b->context,0);',
    'invalid image': JOINT + 'b->image(b->context,&(scener_model_image_t){0,4,4,0,0});' + PART + 'b->part(b->context,&p);',
    'invalid track': GOOD + TRACK + 'b->track(b->context,&k);', 'invalid track ': GOOD + TRACK + 'b->clip(b->context,"a");k.joint=1;b->track(b->context,&k);',
    'out of order': GOOD + TRACK + 'b->clip(b->context,"a");q[0]=2;b->track(b->context,&k);',
    'one that is taken': GOOD + 'b->clip(b->context,"a");b->clip(b->context,"a");',
}
wrong = ROOT / 'wrong'
list(ThreadPoolExecutor(4).map(lambda i: library(wrong, f'm{i[0]}', model_source(i[1], f'"m{i[0]}"')), enumerate(mistakes.values())))
rc, out = run('--check', scene('wrong', ''.join(f'<model name="n{i}" plugin="m{i}"/>' for i in range(len(mistakes)))), plugins=wrong)
assert rc == 1, out
for i, text in enumerate(mistakes):
    assert any(f'plugin="m{i}"' in line and text.strip() in line for line in out.splitlines()), f'm{i}: {text}\n{out}'

# One build serves every element whose read attributes agree, and every moment.
library(ROOT / 'count', 'count', model_source('static int n; n++; char s[32]; b->attribute(b->context,"kind",""); snprintf(s,sizeof s,"build %d",n); b->warn(b->context,s);' + GOOD
        + TRACK + 'b->clip(b->context,"a");b->track(b->context,&k);', '"count"').replace('<math.h>', '<math.h>\n#include <stdio.h>'))
rc, out = run('--check', scene('count', ''.join(f'<model name="c{i}" plugin="count" kind="{i // 2}" clip="a" pos="{300 * i} 0 0"/>' for i in range(4))), '--time', '0.5', plugins=ROOT / 'count')
assert rc == 0 and 'build 2' in out and 'build 3' not in out, out

if RENDER:
    panels = ROOT / 'panels'
    page = ('#include <scener/panel.h>\nstatic window_t *create(window_t *tabs,const scener_panel_host_t *host){(void)tabs;(void)host;return 0;}\n'
            'static scener_panel_t p={%s,%s,"T",0,%s,create,0};\nSCENER_LIBRARY({SCENER_PANEL,&p})\n')
    include = f'-I{APP.parent.parent}'
    for name, source in dict(a_null=page % ('SCENER_PANEL_ABI', '"null"', 'SCENER_PANEL_UI'), b_old=page % ('SCENER_PANEL_ABI+1', '"old"', 'SCENER_PANEL_UI'),
                             c_orion=page % ('SCENER_PANEL_ABI', '"orion"', 'SCENER_PANEL_UI+1'), d_nameless=page % ('SCENER_PANEL_ABI', '""', 'SCENER_PANEL_UI'), e_empty='int nothing;').items():
        library(panels, name, source, include, '-w')
    (panels / f'f_text{EXT}').write_text('not a library')
    both = f'{panels}{os.pathsep}{PLUGINS}'
    shot = ROOT / 'ui.png'
    rc, out = run(box, '--ui-shot', shot, '--panel', 'clips', '--size', '1000x600', plugins=both)
    assert rc == 0 and shot.is_file(), out   # the good page still opens, and not one place further on
    for name, text in dict(b_old='was built for ABI 6', c_orion='another Orion', d_nameless='no id', e_empty='exports no', f_text='cannot load').items():
        assert any(name in line and text in line for line in out.splitlines()), f'{name}: {text}\n{out}'
    assert 'null made no page' in out, out
    rc, out = run(box, '--ui-shot', shot, '--panel', 'null', plugins=both)
    assert rc != 0 and "no panel plugin 'null'" in out, out
print('plugin tests passed')
