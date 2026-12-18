#!/usr/bin/env python3
"""Verify world-space textured labels, occlusion, and local-time texture changes."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from test_cli import png_rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scener', type=Path)
    args = parser.parse_args()
    scener = args.scener.resolve()
    with tempfile.TemporaryDirectory(prefix='scener-text-decals-') as directory:
        work = Path(directory)

        def run(*cmd, success=True):
            result = subprocess.run([scener, *map(str, cmd)], cwd=work, capture_output=True, text=True, timeout=100)
            assert (result.returncode == 0) == success, result.stdout + result.stderr
            return result

        def scene(file, cover):
            path = work / file
            path.write_text(f'''<scene background="0 0 0" duration="8">
  <camera name="Front" pos="0 0 250" look="0 0 0" ortho="80"/>
  <camera name="Angle" pos="110 25 218" look="0 0 0" fov="28"/>
  <sun dir="0 -1 -1"/>
  <group name="Sign assembly">
    <box size="88 42 1" color=".10 .24 .58" unlit="1"/>
    <decal pos="0 0 .58" size="83 37" text="I" font="sans-medium"
           fontSize="18" resolution="320 143" align="center">
      <variant at="6" text="WIDE"/>
    </decal>
  </group>
  {cover}
</scene>''')
            return path

        unobscured = scene('sign.blks', '')
        obscured = scene('sign-occluded.blks', '<box pos="0 0 15" size="12 28 1" color="1 1 0" unlit="1"/>')
        assert '"errors": 0' in run('--check', unobscured, '--json').stdout

        def pixels(input_scene, camera, time, name):
            run('--render', input_scene, '--camera', camera, '--time', time, '--size', '256x128',
                '--format', 'png', '--output-dir', name, '-no-shadows')
            rows, stride = png_rows(work / name / (camera+'.png'))
            return [[tuple(line[x:x+3]) for x in range(0,len(line),stride)] for line in rows]

        def white(pix):
            return {(x,y) for y,line in enumerate(pix) for x,(r,g,b) in enumerate(line) if min(r,g,b)>210}

        before = pixels(unobscured,'Front','5.99','before')
        after = pixels(unobscured,'Front','6','after')
        ink_before, ink_after = white(before), white(after)
        assert len(ink_before)>15 and len(ink_after)>3*len(ink_before), 'Text variant must change exactly at scene second six'
        assert before[41][108] == after[41][108] and after[41][108][2]>100, 'Decal transparency must preserve its backing'
        cover = pixels(obscured,'Front','6','covered')
        assert cover[64][128] == (255,255,0), 'Foreground geometry must occlude the decal'
        assert 0<len(white(cover))<len(ink_after), 'Text should remain visible only outside the occluder'
        oblique = white(pixels(unobscured,'Angle','6','angle'))
        assert len(oblique)>30 and oblique != ink_after, 'Decal must be visible from an oblique scene camera'

        reel = work / 'text.reel'
        reel.write_text('''<reel width="256" height="128" fps="4" duration="1.5">
  <scene src="sign.blks" camera="Front" time="t+5.25"/>
</reel>''')
        run('--reel', reel,'--output-dir','reel-frames','-no-shadows')
        # Both variants are selected within the same render, after scene view rebuilds.
        for frame, expected in ((2, len(ink_before)), (3, len(ink_after))):
            rows,stride=png_rows(work / 'reel-frames' / f'frame_{frame:04d}.png')
            actual=sum(min(line[x:x+3])>210 for line in rows for x in range(0,len(line),stride))
            assert abs(actual-expected)<max(16,expected*.35), (frame,actual,expected)

        invalid = work / 'invalid.blks'
        for node, diagnostic in [
            ('<decal image="a.png" text="A"/>','chooses either image or text'),
            ('<decal text="A" resolution="4096 128"/>','resolution needs two integers'),
            ('<decal text="A" size="83 37" fontSize="NaN"/>','fontSize in cm'),
            ('<decal text="A"><variant at="6" text="B"/><variant at="6" text="C"/></decal>','strictly increasing'),
            ('<decal text="A"><variant at="6" text=""/></decal>','nonempty'),
        ]:
            invalid.write_text(f'<scene><sun dir="0 -1 -1"/>{node}</scene>')
            result=run('--check',invalid,success=False)
            assert diagnostic in result.stdout+result.stderr, result.stdout+result.stderr


if __name__ == '__main__':
    main()
