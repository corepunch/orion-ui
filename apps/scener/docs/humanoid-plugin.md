# The humanoid plugin

`plugins/models/humanoid` lofts a closed, skinned body through the cross-sections of one XML file and puts the head of basemesh
on top. It reads no drawing and no generated file. It has no clothes, textures or clips.

```xml
<model name="human" plugin="humanoid" src="human.xml"/>
```

Start from [`human.xml`](../characters/humanoid/human.xml). [The format](../sdk/help/humanoid-format.md) is generated from the plugin's schema.
[`study.blks`](../characters/humanoid/study.blks) shows it from four sides.

- Add a `<section>` wherever the body needs more shape. Sections of a foot go down, all others go up or outwards.
- `<torso>` needs the sections `armpit` and `shoulders`: each arm grows out of the torso between them.
- `height` scales the whole figure. Without it the figure is as tall as its sections make it.
- Skin passes from bone to bone by itself, near each joint. The 21 joints have the names of Mixamo's rig.

**In Scener**, the Parameters page of the command panel edits the selected humanoid's file. Changes show at once; only
Save writes them. Comments stay, but the spacing between attributes does not.

**On the command line**, the same file becomes a rigged glTF file:

```sh
make humanoid
build/bin/humanoid apps/scener/characters/humanoid/human.xml human.glb
```

`scener --export` writes the posed shape without its skeleton.

Test with `python3 apps/scener/tests/test_humanoid.py build/bin/humanoid`.
