# Scener

## Scene XML authoring

[`skills/populate-simplegl-scenes/references/scene-format.md`](skills/populate-simplegl-scenes/references/scene-format.md)
is the canonical reference for `.blks` scene roots, `.blk` prefab roots, every
supported element and attribute, defaults, units, and CLI validation. Read the relevant entries
before editing scene XML. Follow
[`skills/populate-simplegl-scenes/SKILL.md`](skills/populate-simplegl-scenes/SKILL.md)
for placement, composition, lighting, camera, and rendered-review requirements.
For character geometry or posing, also follow
[`skills/populate-scener-characters/SKILL.md`](skills/populate-scener-characters/SKILL.md).
For a human character, pick the closest calibrated **Ecstatica II actor**
by build and silhouette before touching the face or wardrobe. There is no
generic production human body; do not treat the compatibility alias as a template. Keep the chosen actor's torso, shoulder
attachment and limb proportions. If the head is too big, resize the complete
head assembly about its neck joint; don't broaden the shoulders to compensate.

For scene-only work (including prefabs, character assets, reels and content
generators), use the existing Scener binary and review only the affected
camera or animation frames. Do not run tests, build, deploy, run validation
sweeps or encode full videos unless the user asks. Regenerate only the
affected content. If no binary exists, build just Scener for the preview.

## On-demand guides

- [Build, tests and deployment](docs/agents/build.md) for engine changes
- [Source map](docs/agents/files.md) to locate a subsystem
- [Renderer rules](docs/agents/renderer.md) for lighting, shadows, culling or GPU storage
- [Reels and 3D infographics](docs/agents/reels.md)
- [Code conventions and scene parser dispatch](docs/agents/implementation.md)
