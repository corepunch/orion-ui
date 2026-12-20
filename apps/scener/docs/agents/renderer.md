## Renderer rules (Doom 3 model)

The renderer is modelled on Doom 3 BFG; [ARCHITECTURE.md](../../ARCHITECTURE.md#the-renderer-follows-doom-3) maps
each part to the Doom 3 source (`~/Developer/idTech/DOOM-3-BFG-master/neo/renderer` on this machine). Before
changing lighting, shadows, culling or GPU storage, read the Doom 3 code it names and do it the same way unless
there is a measured reason not to. Rules that follow from it:

- **Never create a GL buffer per object, per mesh or per shadow volume.** Allocate ranges through
  `vertex_cache.c`. One buffer each cost over a gigabyte of driver memory on macOS.
- **No uploads in the back end.** Everything a frame needs is prepared in the front end and sent by one
  `vcache_flush()` before the first draw; an upload between draws ends the driver's render pass.
- **A shared model is immutable.** Objects differ by `SceneObj.model`; move an object by changing its matrix
  (`scene_obj_set_matrix` in `scene.c`). For world-space triangles call `scene_obj_world_mesh()` and free the copy.
- **Draw in batches.** Per-object values go into the instance buffer (`shader_fill_instance`), not into
  uniforms set per object.
- **Lights need a range to be culled.** `<light>` gets one from `LIGHT_CUTOFF`; do not hand out fixed ranges in
  generators.
- **Measure before and after**: time with `sample <pid>`, memory with `footprint -p <pid>` (peak, and which
  category), and compare images pixel by pixel. Record dead ends in ARCHITECTURE.md so they are not retried.
