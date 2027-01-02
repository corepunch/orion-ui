## Project files

| File | Purpose |
|------|---------|
| `main.c` | Orion application entry point, CLI batch/capture, camera selection and GPU-backend checks |
| `simplegl.h` | Shared declarations for all modules |
| `math.c` | Camera projection using [Orion 3D math](../../../../orion/math/math3d.h) and shared [geometry](../../../../orion/math/geometry.h) |
| `mesh.c` | `Mesh` (verts, tris, edges), primitive generators, **modifiers** (taper, twist, bend, stretch, skew) |
| `model.c`, `model.h`, `scene_model.h` | glTF/GLB loading through `vendor/cgltf`, base colour images, joints, clips and posing, and the `<model>` element |
| [`sdk/`](../../sdk/README.md) | What plugins include and link: interfaces, meshes, schemas, generated reference |
| `model_build.h`, `plugins/models/` | Model plugins: the builder behind the interface, the bundled `box` and `humanoid` |
| `plugins/models/character/` | The [character plugin](../character-plugin.md), body, clothes, head and weights; no texture or clips yet |
| `win_panels.c`, `plugins/panels/` | Command panel plugins: host and pages, the bundled `clips` and `parameters` |
| `plugin_registry.c`, `plugin_registry.h` | Finds plugin libraries and the exporters, generators, models and panels in them |
| `motion.c` | Pose blending and gait curves using [Orion quaternions](../../../../orion/math/quaternion.h) |
| `mocap.c` | BVH motion capture loading and forward kinematics |
| `mocap/`, `tools/fetch_cmu_mocap.py`, `tools/render_mocap_videos.py` | CMU clips (fetched), batch mocap videos |
| `mocap_fbx.c`, `tools/mixamo_fbx_to_bvh.py`, `scenes/mixamo_study.blks` | Native Mixamo FBX playback, BVH export and batch conversion |
| `reel.h`, `reel.c`, `reel_expr.c`, `reel_draw.c`, `reel_video.c` | Reels: XML motion graphics, expression compiler/VM, GL 2D renderer with SDF text, H.264 MP4 writer |
| `docs/reels.md`, `docs/infographic-studio.md`, `scenes/infographics/` | Reel reference, infographic direction, IK/FK example reel |
| `scene_motion.h`, `scene_capture.h` | Private timeline/gait and capture-profile/contact implementation included by scene.c |
| `scene_expr.h`, `scene_inspect.h` | Private `<let>`/`{expr}` resolution and `--check`/`--query` geometry diagnostics and JSON, included by scene.c |
| `scene.c` | Tiny XML parser, scene loading, named cameras, modifier dispatch, **prefab loading** |
| `render.c` | OpenGL core-profile renderer: front end (cull, batch, build), back end (instanced draws, stencil shadows) |
| `vertex_cache.c`, `vertex_cache.h` | GPU storage: models and shadow indices as ranges of a few large buffers |
| `shadow.c` | Stencil shadow volume construction (silhouette detection, index lists) |
| `scene_define.h` | `<define>`/`<include>` utilities expanded at load |
| `tests/scener_input_test.c` | Focused document, tool command and scene-axis tests |
| `tests/test_cli.py`, `tests/test_shadow_backend.py` | Deployed CLI, backend rejection and GPU pixel regressions |
| `shader.c` | PBR mesh shader and material/light uniforms |
| `CLI.md`, `deploy.py` | Current batch/capture interface and bundled macOS deployment |
| `win_viewport.c` | Editor viewport, navigation, rendering and picking |
| `skills/populate-simplegl-scenes/` | Scene population workflow and format reference |
| `skills/populate-scener-characters/` | Ellipsoid character, pose and animation authoring workflow |
| `prefabs/characters/presets/` | Quadruped scaffold; the old biped path is only a compatibility alias to the Ecstatica II slender villager |
| `scenes/` | Runnable and diagnostic scene files (`*.blks`) |
| `prefabs/` | Reusable object files (`chair.blk`, `sofa.blk`, etc.) |
