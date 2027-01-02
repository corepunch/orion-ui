# Mesh generator plugins

Run `make scener` to build the host, generators and exporters. Run `make scener-plugins`
to rebuild just the plugins. A scene selects a registered ID.
Install only trusted native plugins. Scener searches `SCENER_PLUGIN_PATH`,
the installed plugins directory and the user's settings. The macOS deployment
helper bundles the plugins. Restart Scener after replacing a loaded library.

## Foliage

Save this as `shade.blk`. Commands such as `scener --check shade.blk` and
`scener --export shade.obj shade.blk` use the same generator as the viewport.

```xml
<prefab up="y" front="+z">
  <generator plugin="foliage" species="tree" seed="9" height="520" spread="430"
             part="wood" name="trunk" color="0.35 0.25 0.19"/>
  <generator plugin="foliage" species="tree" seed="9" height="520" spread="430"
             part="leaves" name="canopy" color="0.39 0.56 0.28" castShadow="0"/>
</prefab>
```

Use one node with `part="whole"` for a single mesh. Split wood and leaves to
assign separate materials. Reuse the same parameters for both and change
only `detail` from `near` to `far` to simplify the model. All lengths are
nominal centimetres. Height and spread each accept 1 to 10,000. Seed is
an integer from 0 to 16,777,215 and defaults to 1.

| Species | Height | Spread | Parts |
|---|---:|---:|---|
| tree (default) | 540 | 410 | whole, wood, leaves |
| palm | 750 | 620 | whole, wood, leaves |
| bush | 82 | 125 | whole, leaves |

The local origin is the root and +Y is up. Leaves use open sheets with
UVs from 0 to 1, with V increasing toward the tips. The viewport shows
the support geometry in the assigned material. The consuming renderer
binds the cutout image and draws both sides. Crown normals follow an
ellipsoid with smaller clusters at branch tips. Palm normals follow
the bent midrib. Preserve these normals when importing.

## Add a generator

Create `plugins/generators/NAME/generate_NAME.c` under `apps/scener`. Include
[`scener/generator.h`](../sdk/include/scener/generator.h) and describe it in a static
`scener_generator_t` with the current ABI, a unique ID and a build function.
End the file with `SCENER_LIBRARY({SCENER_GENERATOR, &plugin})`.
Read resolved XML attributes through `attribute` so unused parameters still
report errors. Emit local positions in metres, normals and UVs using
`vertex`. Use the returned zero-based indices for counterclockwise
`triangle` calls. Keep callbacks within the invocation. Return NULL on
success or a static error message. Scener owns the buffers, checks the
indices and applies modifiers and the node transform.
