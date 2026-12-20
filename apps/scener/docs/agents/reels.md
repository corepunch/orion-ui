## Reels and 3D infographics

Motion graphics and infographics are `.reel` XML documents rendered entirely
by Scener (`scener --reel`); read [docs/reels.md](../reels.md). Do not add
external overlay compositors, Swift/Python renderers or per-example image
pipelines: extend the reel elements, expression functions or renderer in C
instead, document the addition in docs/reels.md and cover it in
`tests/scener_reel_test.c`. For reel engine changes, validate motion with `<check>` rules and
`scener --reel FILE --check`. Keep the per-frame path allocation-light: a
reel should render a 1080p frame in tens of milliseconds.
