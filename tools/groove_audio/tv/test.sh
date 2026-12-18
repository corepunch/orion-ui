#!/bin/sh
set -eu
binary=${1:?capture binary required}
test_root=$(dirname "$(dirname "$binary")")
tmp=$(mktemp -d "$test_root/test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
"$binary" --lang en --frames 2 --audio "$tmp/audio.pcm" > /dev/null
"$binary" --lang en --stills "$tmp"
python3 - "$tmp" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
audio = (p / 'audio.pcm').read_bytes()
assert len(audio) == 2 * 1470 * 2 * 2 and any(audio)
for name in ('overview', 'edit', 'paste', 'browse'):
    data = (p / (name + '.ppm')).read_bytes()
    assert data.startswith(b'P6\n1920 1080\n255\n')
    assert len(data) == len(b'P6\n1920 1080\n255\n') + 1920 * 1080 * 3
PY
