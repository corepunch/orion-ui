# Steve Jobs vs. Bill Gates: Who Gets to Set the Rules?

An original 15:00 historical explainer in Orion Scener. Open [the native reel](jobs-gates.reel) with Scener's reel CLI. The graphics, cameras, illustrations and transitions are editable. [Narration](narration.md) is the timed reading copy; [timeline.json](timeline.json) pairs every spoken beat with a picture cue. [Sources and direction](sources.md) explains what comes from the historical record and what is an illustrative reconstruction.

The film opens on an empty video wall in Boston, cuts through the front rows to the lectern, and reveals Gates first in the wide shot, then on the wall. It returns to the same stage from behind the lectern with a different understanding of the deal. The workbench sequence moves from the doorway to the desk to a close overhead of the circuit board. The Mac gets a low-angle product reveal, a wide and a screen insert. The boardroom and NeXT workstation have their own push-ins and detail cuts. The hardware and characters are stylized illustrations, not archival footage. Jobs uses the existing Joe-derived Kit rig and Gates uses the fuller Otto rig. Their calibrated torso, shoulder and limb geometry are unchanged; costume colors, glasses, hair, and poses distinguish the two.

The live Boston shots use a native `<screen scene="gates-feed.blks" camera="Portrait">` rather than a screen-space overlay.

The picture alternates full-bleed, letterboxed 3D scenes with flat editorial diagrams. The diagrams explain the differences the camera can't show: complete computer versus portable software, why the same DOS software reached different brands, what a GUI changes, how buying and building reinforce each other, and what the 1997 agreement actually promised. Apple and Microsoft have stable amber and teal accents when they are contrasted; violet and rose are supporting categories. No chart is a market-share estimate.

| Start | Chapter | Picture focus |
| --- | --- | --- |
| 00:00 | The rival on the screen | Boston hall, lectern, remote video wall |
| 01:00 | What can a computer be? | Altair switches, BASIC and Wozniak's Apple I board |
| 02:10 | From hobby to business | Apple II, a changing spreadsheet and BASIC on multiple machines |
| 03:25 | The deal that scaled | IBM PC and the compatibility loop |
| 04:45 | The desktop before the Mac | Alto, mouse, windows and commercialization |
| 06:05 | The computer that spoke | Macintosh reveal, MacPaint and apps |
| 07:20 | Two graphical bets | Windows announcement versus release, layout comparison and dispute |
| 08:50 | Jobs loses the company | Boardroom, departure, NeXT and Pixar |
| 10:05 | The network takes over | Windows 3.0, Windows 95 and developer/customer loop |
| 11:25 | The return begins | NeXT workstation, acquisition and the Office dependency |
| 12:35 | The deal behind the screen | Reverse angle at Boston, agreement cards, money and credibility |
| 14:00 | Who won? | The two platforms side by side and the workbench reprise |

## Edit and preview

From the Orion UI repository root:

```sh
src=apps/scener/scenes/infographics/jobs-gates
python3 -B "$src/design.py"
mkdir -p build/video/jobs-gates
build/bin/scener --reel "$src/jobs-gates.reel" --output build/video/jobs-gates/poster.png --time 16
```

[beats.py](beats.py) contains the visual cues; changing their boundaries must match the narration timeline. [design.py](design.py) emits native XML, it does not render pixels. Frame cuts within a cue live in `CINEMATIC`. The <code>sets/</code> folder contains the editable geometry and camera keys. Scener samples the cameras at shot-local time. The short `--opening` generator option writes `.opening.reel` beside the master to preserve relative asset paths.

To render the complete **silent** 1920 × 1080, 24 fps picture for recording and editing:

```sh
src=apps/scener/scenes/infographics/jobs-gates
build/bin/scener --reel "$src/jobs-gates.reel" --output build/video/jobs-gates/picture.mp4
```

Use a GPU-enabled session for the shadowed 3D cuts. Record English narration to the numbered cues and match the actual read to picture before adding music or exporting a narrated master. The 15:00 target is a picture timeline, not a measured voice recording.

## Three-minute edition

[`jobs-gates-3min.reel`](jobs-gates-3min.reel) is the independent 1280 × 720,
24 fps edit. The Boston stage uses the existing 3D wall feed and calibrated
Ecstatica II-derived actors. The three-minute cut’s fourteen explanatory beats
now use native 3D dioramas, with lit props, moving cameras, physical routes,
animated group transforms and scene-anchored typography. The long cut is
unchanged. [Timed narration](three-minute-narration.md) and
[cue data](three-minute-timeline.json) are separate from the long edit.

From the Orion UI repository root on macOS, with a working GPU Scener build:

```sh
src=apps/scener/scenes/infographics/jobs-gates
out=build/video/jobs-gates-current
mkdir -p "$out"
python3 -B "$src/design_short.py"
scener --reel "$src/jobs-gates-3min.reel" --check
scener --reel "$src/jobs-gates-3min.reel" --output "$out/picture.mp4" --ssao
piper_python="$HOME/Developer/blocks/.build/blocks-dorf/tts/bin/python"
model="$HOME/Library/Caches/Piper/voices/en_US-libritts_r-medium.onnx"
"$piper_python" -B "$src/record_piper.py" --model "$model" --speaker 104 --output "$out/voice.wav"
python3 -B "$src/mix_short.py" "$out/voice.wav" "$out/mix.wav"
afconvert -f m4af -d aac -b 96000 "$out/mix.wav" "$out/mix.m4a"
clang -fobjc-arc -Wno-deprecated-declarations -framework AVFoundation \
  -framework Foundation -framework CoreMedia -framework CoreVideo \
  -framework AudioToolbox "$src/finish_short.m" -o "$out/finish_short"
"$out/finish_short" "$out/picture.mp4" "$out/mix.m4a" "$out/Jobs-vs-Gates-Master.mp4"
"$out/finish_short" --compact "$out/Jobs-vs-Gates-Master.mp4" "$out/Jobs-vs-Gates.mp4"
"$out/finish_short" --check "$out/Jobs-vs-Gates.mp4"
```

The current narration runs offline using Piper 1.8 and the English
LibriTTS-R medium model (speaker 104). It does not imitate either subject.
Use any Python environment with Piper and NumPy installed, and keep the
model's matching `.onnx.json` next to the weights. `record_short.py` is the
original macOS scratch read, not the current narration. The mixer
synthesizes an original quiet electronic bed. The master mux keeps Scener's picture intact;
the compact copy is for chat delivery.

[design_spatial.py](design_spatial.py) writes the editable `sets/spatial*.blks`
stages. To see the loop, render at 74 s; to see the new [IBM 5150
model](sets/pc5150.md) in the hardware close-up, render at 51 s. All graph
labels are overlaid from named scene locators; no card backgrounds or static
rendered images stand in for the geometry.

### Reusable 3D desktop windows

Include `apps/scener/scenes/os-windows.xml` with a path relative to the
scene. Both desktop shots use the same size-aware window shell:

```xml
<include src="../../../os-windows.xml"/>
<os-window title="Your documents" width="119" height="69" depth="6"
           pos="62 -19 42" barColor="0.96 0.68 0.38">
  <decal text="3 items" pos="-28 -.09 -27" rot="90 0 0"
         size="49 8" fontSize="4.5" align="left"/>
</os-window>
<group name="Pointer track" pos="30 -70 43">
  <transform-key t="0"/>
  <transform-key t="1" pos="15 0 0" ease="inOutCubic"/>
  <os-pointer scale=".83 .83 .83"/>
</group>
```

The window is centered in X/Z, faces −Y, and measures centimetres.
The content face is at local Y=0, with its top strip held for the title
and close glyph. Place labels just in front of it and keep icon relief
shallow so the front-facing key casts short contact shadows. The cursor
tip is its origin, so the animation keys describe the click point. This
is a scene template, not an interactive window manager. Use the same
chrome for other windows; change the palette and content, not their layout.
