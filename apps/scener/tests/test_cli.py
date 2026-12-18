#!/usr/bin/env python3
"""Exercise the deployed Scener CLI and actual JPEG/PNG outputs."""
import argparse
import json
import shutil
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib


def dimensions(path):
    data = path.read_bytes()
    if data.startswith(b'\x89PNG\r\n\x1a\n'):
        return struct.unpack('>II', data[16:24])
    assert data[:2] == b'\xff\xd8', f'not JPEG: {path}'
    i = 2
    while i < len(data):
        assert data[i] == 255
        marker = data[i + 1]
        length = int.from_bytes(data[i + 2:i + 4], 'big')
        if marker in (0xc0, 0xc1, 0xc2):
            h, w = struct.unpack('>HH', data[i + 5:i + 9])
            return w, h
        i += length + 2
    raise AssertionError('JPEG dimensions missing')


def png_rows(path):
    data = path.read_bytes()
    width, height = struct.unpack('>II', data[16:24])
    assert data[24] == 8 and data[25] in (2, 6)
    channels = 4 if data[25] == 6 else 3
    compressed = bytearray()
    offset = 8
    while offset < len(data):
        length = int.from_bytes(data[offset:offset + 4], 'big')
        if data[offset + 4:offset + 8] == b'IDAT':
            compressed.extend(data[offset + 8:offset + 8 + length])
        offset += length + 12
    decoded = zlib.decompress(compressed)
    stride = width * channels
    previous = bytearray(stride)
    rows = []
    for y in range(height):
        base = y * (stride + 1)
        kind = decoded[base]
        row = bytearray(decoded[base + 1:base + 1 + stride])
        for x in range(stride):
            left = row[x - channels] if x >= channels else 0
            above = previous[x]
            corner = previous[x - channels] if x >= channels else 0
            if kind == 1:
                predictor = left
            elif kind == 2:
                predictor = above
            elif kind == 3:
                predictor = (left + above) // 2
            elif kind == 4:
                estimate = left + above - corner
                distances = [abs(estimate - value) for value in (left, above, corner)]
                predictor = (left, above, corner)[distances.index(min(distances))]
            else:
                assert kind == 0
                predictor = 0
            row[x] = (row[x] + predictor) & 255
        rows.append(row)
        previous = row
    return rows, channels


def write_solid_png(path, rgba):
    def chunk(kind, payload):
        return struct.pack('>I', len(payload)) + kind + payload + struct.pack('>I', zlib.crc32(kind + payload))
    data = b'\x89PNG\r\n\x1a\n'
    data += chunk(b'IHDR', struct.pack('>IIBBBBB', 1, 1, 8, 6, 0, 0, 0))
    data += chunk(b'IDAT', zlib.compress(b'\0' + bytes(rgba)))
    data += chunk(b'IEND', b'')
    path.write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scener', type=Path)
    args = parser.parse_args()
    executable = str(args.scener.resolve())
    with tempfile.TemporaryDirectory(prefix='scener-cli-') as directory:
        work = Path(directory)
        scene = work / 'test.blks'
        scene.write_text('''<scene up="z" ambient="0.3 0.3 0.34">
<camera name="front" pos="400 -600 400" look="0 0 90" fov="50"/>
<camera name="side" pos="-400 -500 260" look="0 0 80" fov="50"/>
<box size="600 600 12" pos="0 0 -6" color="0.7 0.7 0.7"/>
<box size="100 80 200" pos="0 0 100" color="0.8 0.3 0.1"/>
<light pos="-200 -200 400" color="1 0.8 0.6" intensity="2" castShadows="1"/>
</scene>''')
        def run(*arguments, success=True):
            result = subprocess.run([executable, *map(str, arguments)], cwd=work, capture_output=True, text=True, timeout=120)
            assert (result.returncode == 0) == success, result.stdout + result.stderr
            return result
        assert 'scener' in run('--version').stdout
        plant = work / 'plant.blk'
        model = work / 'plant.obj'
        def generate(species, detail, seed):
            params = f'plugin="foliage" species="{species}" detail="{detail}" seed="{seed}"'
            wood = '' if species == 'bush' else f'<generator {params} name="wood" part="wood"/>'
            plant.write_text(f'<prefab up="y">{wood}<generator {params} name="leaves" '
                             'part="leaves" castShadow="0"/></prefab>')
            run('--check', plant, '--strict')
            run('--export', model, plant)
            lines = model.read_text().splitlines()
            normals = [line for line in lines[lines.index('o leaves'):] if line.startswith('vn ')]
            assert len(set(normals[:4])) > 1, 'flat leaf lighting'
            return lines, sum(line.startswith('f ') for line in lines)
        for species in ('tree', 'palm', 'bush'):
            near = generate(species, 'near', 7)
            far = generate(species, 'far', 7)
            assert near[1] > far[1] > 0
            assert near == generate(species, 'near', 7)
            assert near != generate(species, 'near', 8)
        for attributes in ('plugin="missing"', 'plugin="foliage" height="nan"',
                           'plugin="foliage" species="bush" part="wood"'):
            plant.write_text(f'<prefab up="y"><generator {attributes}/></prefab>')
            result = run('--check', plant, success=False)
            assert 'generator' in result.stderr + result.stdout

        step = Path(__file__).with_name('mixamo_step.fbx').resolve()
        converted = work / 'step.bvh'
        run('--convert-mocap', step, '--output', converted, '--fps', '15')
        data = converted.read_text()
        assert data.startswith('HIERARCHY\nROOT mixamorig:Hips\n')
        assert 'Frames: 2\n' in data
        assert list(map(float, data.splitlines()[-1].split()[:3])) == [0, -10, 0]
        run('--convert-mocap', step, '--output', converted, success=False)
        assert converted.read_text() == data
        run('--convert-mocap', step, '--output', 'bad.bvh', '--fps', '0', success=False)
        assert not (work / 'bad.bvh').exists()
        help_text = run('--help').stdout
        assert '--render' in help_text
        assert any(line.startswith('  --ssao ') and 'off by default' in line
                   for line in help_text.splitlines())
        assert run('--list-cameras', scene).stdout.splitlines() == ['front', 'side']
        for arguments in [('--bogus',), ('--render',), ('--render', scene, '--format', 'gif'), ('--render', scene, '--size', '0x100'), ('--render', scene, '--supersample', '5'), ('--render', scene, '--camera', 'absent')]:
            run(*arguments, success=False)
        first = subprocess.run([executable, '--render', str(scene), '--size', '160x120', '--format', 'jpg', '--output-dir', 'jpg'], cwd=work, capture_output=True, text=True, timeout=120)
        software = 'Apple Software Renderer' in first.stderr
        extra = ['-no-shadows'] if software else []
        if software:
            assert first.returncode != 0 and 'shadow export rejected' in first.stderr
            assert not (work / 'jpg').exists()
            run('--render', scene, '--size', '160x120', '--format', 'jpg', '--output-dir', 'jpg', *extra)
        else:
            assert first.returncode == 0, first.stderr
        assert sorted(p.name for p in (work / 'jpg').iterdir()) == ['front.jpg', 'side.jpg']
        for path in (work / 'jpg').iterdir():
            assert dimensions(path) == (160, 120)
        run('--render', scene, '--camera', 'side', '--size', '160x120', '--format', 'png', '--output-dir', 'png', *extra)
        assert sorted(p.name for p in (work / 'png').iterdir()) == ['side.png']
        assert dimensions(work / 'png/side.png') == (160, 120)
        rows, channels = png_rows(work / 'png/side.png')
        assert min(rows[0][(160 - 1) * channels:(160 - 1) * channels + 3]) > 0, 'supersampled framebuffer is only partially filled'
        run('--render', scene, '--camera', 'side', '--size', '160x120', '--format', 'png', '--output-dir', 'no-shadows', '-no-shadows')
        no_shadow_rows, _ = png_rows(work / 'no-shadows/side.png')
        if not software:
            assert sum(a != b for lit, unshadowed in zip(rows, no_shadow_rows) for a, b in zip(lit, unshadowed)) > 100, 'default render has no cast shadows'

        ao_scene = work / 'occlusion.blks'
        ao_scene.write_text("""<scene up="z" ambient="0.65 0.65 0.65" background="0.1 0.2 0.3">
<camera name="perspective" pos="140 -240 160" look="0 0 25" fov="56"/>
<camera name="orthographic" pos="140 -240 160" look="0 0 25" ortho="250"/>
<box size="240 200 10" pos="0 0 -5" color="0.8 0.8 0.8"/>
<box size="60 60 75" pos="0 10 37.5" color="0.8 0.8 0.8"/>
<box size="24 24 20" pos="55 -25 10" color="0.2 0.9 0.2" unlit="1"/>
</scene>""")
        ao_args = ('--render', ao_scene, '--size', '241x181', '--supersample', '1',
                   '--format', 'png', '-no-shadows')
        run(*ao_args, '--output-dir', 'ao-off')
        result = run(*ao_args, '--output-dir', 'ao-on', '--ssao')
        assert 'SSAO depth framebuffer' not in result.stderr, result.stderr
        for camera in ('perspective', 'orthographic'):
            off, stride = png_rows(work / f'ao-off/{camera}.png')
            on, _ = png_rows(work / f'ao-on/{camera}.png')
            assert off[0][:stride] == on[0][:stride], f'{camera}: SSAO changed the background'
            changed = 0
            unlit = 0
            for before, after in zip(off, on):
                assert before[3::stride] == after[3::stride], f'{camera}: SSAO changed coverage'
                changed += sum(a - b > 6 for a, b in zip(before[0::stride], after[0::stride]))
                for x in range(0, len(before), stride):
                    if before[x + 1] > 2 * before[x]:
                        unlit += 1
                        assert before[x:x + stride] == after[x:x + stride], f'{camera}: SSAO changed an unlit object'
            assert unlit > 50
            assert changed > 35, f'{camera}: SSAO did not darken contacts'
        run(*ao_args, '--camera', 'perspective', '--transparent', '--ssao', '--output-dir', 'ao-alpha')
        alpha, stride = png_rows(work / 'ao-alpha/perspective.png')
        assert stride == 4 and alpha[0][3] == 0 and alpha[90][120 * stride + 3] == 255

        run('--layout', scene, '--scale', '0.2', '--format', 'jpg', '--output-dir', 'layout')
        assert all(value > 0 for value in dimensions(work / 'layout/layout.jpg'))
        run(scene, '--screenshot', 'legacy.png', '--cam', 'front', '--size', '160x120', '-wireframe')
        assert dimensions(work / 'legacy.png') == (160, 120)

        (work / 'prefabs/devices').mkdir(parents=True)
        (work / 'prefabs/devices/swatch.blk').write_text('<prefab><screen size="100 100 1" image="red.png" color="1 1 1"/></prefab>')
        write_solid_png(work / 'red.png', (255, 0, 0, 255))
        write_solid_png(work / 'blue.png', (0, 0, 255, 255))
        textured = work / 'textured.blks'
        textured.write_text('''<scene background="black">
<camera name="front" pos="0 0 300" look="0 0 0" fov="60"/>
<prefab source="devices/swatch" pos="-80 0 0"/>
<prefab source="devices/swatch" pos="80 0 0" screenImage="blue.png"/>
</scene>''')
        run('--render', textured, '--camera', 'front', '--size', '256x128', '--format', 'png', '--output-dir', 'textures', '-no-shadows')
        pixels, channels = png_rows(work / 'textures/front.png')
        left = pixels[64][98 * channels:98 * channels + 3]
        right = pixels[64][158 * channels:158 * channels + 3]
        assert left[0] > 180 and left[1] < 50 and left[2] < 50, f'left screen lost red image: {left}'
        assert right[2] > 180 and right[0] < 50 and right[1] < 50, f'instance screenImage override failed: {right}'
        missing = work / 'missing.blks'
        missing.write_text('<scene><screen image="absent.png"/></scene>')
        assert 'cannot load screen image' in run('--list-cameras', missing, success=False).stderr

        feed = work / 'feed.blks'
        feed.write_text('''<scene background="0.13 0.21 0.34">
<camera name="Feed" pos="0 0 300" look="0 0 0" ortho="100">
  <key t="0"/><key t="1" pos="0 100 300" look="0 100 0"/>
</camera>
<box pos="0 25 0" size="100 50 1" color="1 0 0" unlit="1"/>
<box pos="0 -25 0" size="100 50 1" color="0 1 0" unlit="1"/>
<sun intensity="1" dir="0 -1 -1"/>
</scene>''')
        screens = work / 'scene-screens.blks'
        screens.write_text('''<scene background="black">
<camera name="front" pos="0 0 300" look="0 0 0" ortho="160"/>
<camera name="back" pos="0 0 -300" look="0 0 0" ortho="160"/>
<screen pos="-65 0 0" size="100 100 1" scene="feed.blks" camera="Feed" resolution="128 128"/>
<screen pos="65 0 0" size="100 100 1" scene="feed.blks" camera="Feed" resolution="128 128" sceneTime="0"/>
<box pos="-65 0 40" size="18 24 6" color="1 1 0" unlit="1"/>
<sun intensity="1" dir="0 -1 -1"/>
</scene>''')
        def feed_pixels(camera, when, folder):
            run('--render', screens, '--camera', camera, '--time', when, '--size', '256x128',
                '--format', 'png', '--output-dir', folder, '-no-shadows')
            rows, stride = png_rows(work / folder / f'{camera}.png')
            return lambda x, y: tuple(rows[y][x * stride:x * stride + 3])
        first = feed_pixels('front', '0', 'feed-first')
        last = feed_pixels('front', '1', 'feed-last')
        back = feed_pixels('back', '0', 'feed-back')
        assert first(61, 49) == (255, 0, 0) and first(61, 79) == (0, 255, 0), 'feed must be right side up'
        assert first(76, 64) == (255, 255, 0), 'a foreground object must occlude the feed'
        run('--render', feed, '--camera', 'Feed', '--time', '1', '--size', '128x128',
            '--format', 'png', '--output-dir', 'feed-direct', '-no-shadows')
        direct, stride = png_rows(work / 'feed-direct/Feed.png')
        source_color = tuple(direct[64][64 * stride:64 * stride + 3])
        assert last(61, 49) == source_color and last(61, 49) != first(61, 49), 'feed must follow the scene clock in sRGB'
        assert last(180, 49) == first(180, 49) == (255, 0, 0), 'fixed-time feed should not move'
        assert max(back(76, 49)) < 75 and max(back(180, 49)) < 75, 'video must not play through the back'
        invalid_feed = work / 'invalid-feed.blks'
        for attrs, error in (
            ('scene="absent.blks" camera="Feed"', 'cannot load screen scene'),
            ('scene="feed.blks" camera="Absent"', "camera 'Absent' not found"),
            ('scene="feed.blks" camera="Feed" resolution="2049 128"', 'resolution in 1..2048'),
            ('scene="feed.blks" camera="Feed" sceneTime="nan"', 'nonnegative sceneTime'),
            ('scene="feed.blks" image="red.png" camera="Feed"', 'either image or scene'),
            ('scene="invalid-feed.blks" camera="Feed"', 'scene-backed screens cannot be nested'),
        ):
            invalid_feed.write_text(f'<scene><screen size="100 100 1" {attrs}/></scene>')
            assert error in run('--list-cameras', invalid_feed, success=False).stderr
        screen_reel = work / 'scene-screens.reel'
        screen_reel.write_text('''<reel width="256" height="128" fps="2" duration="1.5">
  <scene src="scene-screens.blks" camera="front"/>
</reel>''')
        run('--reel', screen_reel, '--output-dir', 'screen-reel', '-no-shadows')
        for frame, expected in ((0, first(61, 49)), (2, last(61, 49))):
            rows, stride = png_rows(work / 'screen-reel' / f'frame_{frame:04d}.png')
            actual = tuple(rows[49][61 * stride:61 * stride + 3])
            assert max(abs(a - b) for a, b in zip(actual, expected)) <= 2, 'reel must refresh the live scene texture as time advances'

        reel = work / 'test.reel'
        reel.write_text('''<reel width="200" height="120" fps="10" duration="0.5" background="#000000">
<style name="label" size="18" color="#FFFFFF"/>
<scene src="test.blks" camera="front" x="100" y="0" width="100" height="120"/>
<rect x="10" y="10" width="40" height="30" radius="4" color="#FF0000"/>
<rect x="10" y="60" width="80 * t" height="20" color="#00FF00"/>
<text style="label" x="10" y="110">t={t:%.1f}</text>
<check name="time stays in range" value="t" min="0" max="0.5"/>
</reel>''')
        for arguments in [('--reel', reel), ('--reel', reel, '--check', '--output', 'x.png'), ('--json', scene), ('--check', scene, '--query'), ('--strict', '--reel', reel, '--check')]:
            run(*arguments, success=False)
        assert 'check time stays in range' in run('--reel', reel, '--check').stdout
        run('--reel', reel, '--output', 'reel.png', '--time', '0.4', *extra)
        assert dimensions(work / 'reel.png') == (200, 120)
        pixels, channels = png_rows(work / 'reel.png')
        red, green, scene_pixel = pixels[25][30 * channels:30 * channels + 3], pixels[70][40 * channels:40 * channels + 3], pixels[60][150 * channels:150 * channels + 3]
        assert red[0] > 240 and red[1] < 20 and red[2] < 20, f'reel rect lost its colour: {red}'
        assert green[1] > 240 and green[0] < 20, f'time expression did not size the bar: {green}'
        assert max(scene_pixel) > 30, f'scene layer did not render: {scene_pixel}'
        run('--reel', reel, '--output-dir', 'reel-frames', *extra)
        assert sorted(p.name for p in (work / 'reel-frames').iterdir()) == [f'frame_{i:04d}.png' for i in range(5)]
        encodes = sys.platform == 'darwin' or shutil.which('ffmpeg') is not None
        video = run('--reel', reel, '--output', 'reel.mp4', *extra, success=encodes)
        if encodes:
            data = (work / 'reel.mp4').read_bytes()
            assert data[4:8] == b'ftyp' and b'avcC' in data and b'moov' in data, 'reel MP4 is incomplete'
            run('--render', scene, '--camera', 'front', '--frames', '0:0.5:10', '--size', '160x120', '--output', 'render.mp4', *extra)
            assert b'avcC' in (work / 'render.mp4').read_bytes()
        else:
            assert 'ffmpeg' in video.stderr
        failing = work / 'failing.reel'
        failing.write_text('<reel fps="10" duration="1"><check name="early" value="t" max="0.5"/></reel>')
        assert 'check early failed' in run('--reel', failing, '--check', success=False).stderr
        assert not (work / 'never.png').exists() and run('--reel', failing, '--output', 'never.png', success=False)

        assert 'check' in run('--check', scene).stdout
        report = json.loads(run('--check', scene, '--json').stdout)
        assert report['errors'] == 0 and report['issues'] == [], report
        (work / 'prefabs/furniture').mkdir(parents=True)
        (work / 'prefabs/furniture/stool.blk').write_text('''<!-- stool: seat top at z=45 -->
<prefab up="z" front="-y">
<let name="seat" value="45"/>
<attach name="seat" pos="0 0 {seat}"/>
<box pos="0 0 {seat - 2}" size="40 40 4" material="wood"/>
<box pos="0 0 {(seat - 4) / 2}" size="6 6 {seat - 4}" material="wood"/>
</prefab>''')
        room = work / 'room.blks'
        room.write_text('''<scene up="z">
<let name="W" value="300"/>
<camera name="Main" pos="0 {-W} 150" look="0 0 50"/>
<light pos="0 0 250" radius="{W * 3}"/>
<box pos="0 0 -5" size="{W} {W} 10" material="floor"/>
<prefab name="stool" source="furniture/stool" pos="50 0 0" rot="0 0 90"/>
<box attach="stool:seat" pos="0 0 5" size="10 10 10" material="wood"/>
<box pos="-100 0 80" size="10 10 10"/>
<box pos="100 100 10" size="20 20 20" material="metal"/>
<box pos="110 100 10" size="20 20 20" material="metal"/>
</scene>''')
        report = json.loads(run('--check', room, '--json').stdout)
        kinds = sorted(issue['kind'] for issue in report['issues'])
        assert report['errors'] == 0 and kinds == ['coplanar', 'floating', 'intersection'], report
        floating = next(issue for issue in report['issues'] if issue['kind'] == 'floating')
        assert floating['line'] == 8 and floating['file'] == str(room), floating
        run('--check', room, '--strict', success=False)
        query = json.loads(run('--query', room).stdout)
        assert query['up'] == 'z' and query['cameras'][0]['pos'] == [0, -300, 150]
        stool = next(node for node in query['nodes'] if node.get('name') == 'stool')
        assert stool['source'] == 'furniture/stool' and stool['line'] == 6, stool
        assert stool['attach']['seat'] == [50, 0, 45] and stool['front'] == [1, 0, 0], stool
        assert stool['bounds']['max'][2] == 45, stool
        assert query['prefabs']['furniture/stool']['description'] == 'stool: seat top at z=45'
        info = json.loads(run('--prefab-info', 'furniture/stool').stdout)
        assert info['kind'] == 'prefab' and info['front'] == '-y' and info['attach'] == {'seat': [0, 0, 45]}, info
        assert info['bounds']['size'] == [40, 40, 45], info
        staged = work / 'staged.blks'
        staged.write_text('''<scene up="z">
<camera name="rest" pos="0 -300 150" look="0 0 50"/>
<camera name="lifted" pos="0 -300 150" look="0 0 50"><transform target="crate" pos="0 0 60"/></camera>
<light pos="0 0 250" radius="900"/>
<box pos="0 0 -5" size="300 300 10" material="floor"/>
<box name="crate" pos="0 0 10" size="20 20 20" material="wood"/>
</scene>''')
        assert json.loads(run('--check', staged, '--json').stdout)['warnings'] == 0
        lifted = json.loads(run('--check', staged, '--camera', 'lifted', '--json').stdout)
        assert [(i['kind'], i['camera']) for i in lifted['issues']] == [('floating', 'lifted')], lifted
        every = json.loads(run('--check', staged, '--all-cameras', '--json').stdout)
        assert [(i['kind'], i['camera']) for i in every['issues']] == [('floating', 'lifted')], every
        run('--check', staged, '--all-cameras', '--camera', 'rest', success=False)
        run('--check', staged, '--camera', 'absent', success=False)
        moved = json.loads(run('--query', staged, '--camera', 'lifted').stdout)
        assert next(n for n in moved['nodes'] if n.get('name') == 'crate')['bounds']['min'][2] == 60, moved
        broken = work / 'broken.blks'
        broken.write_text('<scene><light pos="0 0 1"/><box size="{W} 1 1" colour="1 0 0"/><prefab source="nowhere"/></scene>')
        report = json.loads(run('--check', broken, '--json', success=False).stdout)
        assert sorted(issue['kind'] for issue in report['issues']) == ['attribute', 'expression', 'prefab'], report
        run('--prefab-info', 'furniture/absent', success=False)
        # Bundled content stays clean; mocap clips are fetched separately and retargeting is approximate.
        content = Path(__file__).resolve().parents[1]
        villager = content / 'characters/villager-slim/prefabs/character.blk'
        public_actors = content / 'prefabs/characters'
        assert (public_actors / 'ecstatica2-villager.blk').read_bytes() == villager.read_bytes()
        assert (public_actors / 'presets/biped.blk').read_bytes() == villager.read_bytes()
        for bundled in sorted((content / 'scenes').rglob('*.blks')):
            # the kit-generated building scenes overlap their decorations by design
            if bundled.name in ('mocap_study.blks', 'mixamo_study.blks', 'nile_buildings.blks', 'mini_forest_buildings.blks', 'christmas_market_buildings.blks'):
                continue
            report = json.loads(run('--check', bundled, '--json').stdout)
            assert report['errors'] == 0 and report['warnings'] == 0, report
        for prefab in sorted((content / 'prefabs').rglob('*.blk')):
            report = json.loads(run('--check', prefab, '--json').stdout)
            assert report['errors'] == 0 and report['warnings'] == 0, report
        print('PASS: CLI help and errors, cameras, SSAO, JPEG/PNG encoding, output dimensions, batch, selection, layout, legacy screenshot, reels, check, per-camera check, query, prefab info')


if __name__ == '__main__':
    main()
