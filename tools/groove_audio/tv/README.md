# Jamsheet on Apple TV

Run these commands from the repository root on macOS. The capture driver uses
the desktop build of the TV form, remote accelerators and the Groove mixer.
It runs in a hidden graphics window with no audio device. Rendering needs
hardware graphics access. Encoding uses FFmpeg with libx264. The screenshot
layouts use Pillow and the system Avenir Next typeface.

```sh
make -j4 -f Makefile -f tools/groove_audio/tv/capture.mk build/bin/groove-tv-capture
tools/groove_audio/tv/test.sh build/bin/groove-tv-capture
out=build/groove-tv-media
bash tools/groove_audio/tv/render.sh build/bin/groove-tv-capture "$out" en-US de-DE es-ES fr-FR it pt-BR ru
python3 tools/groove_audio/tv/screenshots.py "$out"
```

Choose a fresh output directory for each run. Each language gets one
18-second video and three numbered store screenshots. Only the files in
each locale's `screenshots` folder are upload screenshots. The top-level
contact sheet shows the video poster at 00:00:05:01 followed by these files.

The driver opens Victory Lights and copies a piano riff during playback.
Its `--stills DIR` mode separately tests the edit, paste and sound browser.
For motion, `--audio FILE` writes 1,470 stereo signed 16-bit PCM frames at
44.1 kHz per video frame. Pipe standard output directly into the encoder
to avoid storing raw 1920×1080 RGBA frames. Use `--frames N` to limit a run.
