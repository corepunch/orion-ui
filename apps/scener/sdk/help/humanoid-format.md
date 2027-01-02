# The humanoid file

Made from the plugin's schema by `make scener-docs`. Do not edit.

## character

A human figure. Centimetres, Y up, front +Z, its left at +X. Only the left side is written; the right mirrors it.

| Attribute | Value | Default | |
|---|---|---|---|
| `name` | text | none | Whose body it is |
| `height` | number, 0 to 300 | 0 | Scales the whole figure to this, cm. 0 leaves it as its sections make it |
| `color` | `#rrggbb` | required | Of the skin |

## character / torso

The trunk. Each arm grows out of it between the sections `armpit` and `shoulders`, which it must have.

Holds 2 to 24 `<section>`. From the crotch up to the neck.

## character / torso / joints

Where its bones start.

| Attribute | Value | Default | |
|---|---|---|---|
| `hips` | three numbers | required | x y z, cm |
| `spine` | three numbers | required | Above the hips |
| `chest` | three numbers | required | Above the spine |
| `neck` | three numbers | required | Above the chest |

## character / torso / section

A cross-section.

| Attribute | Value | Default | |
|---|---|---|---|
| `id` | text | none | Its name |
| `y` | number, 0 to 250 | required | Height above the floor, cm |
| `width` | number, 0.5 to 80 | required | From side to side, cm |
| `depth` | number, 0.5 to 80 | required | From front to back, cm |
| `z` | number, -30 to 30 | 0 | How far its middle lies forward, cm |
| `round` | number, 0 to 1 | 1 | 1 is an ellipse, 0 a box |

## character / arm

The left arm.

Holds 2 to 24 `<section>`. From the shoulder to the wrist.

## character / arm / joints

Where its bones start.

| Attribute | Value | Default | |
|---|---|---|---|
| `collar` | three numbers | required | x y z of the left side, cm |
| `shoulder` | three numbers | required |  |
| `elbow` | three numbers | required |  |
| `wrist` | three numbers | required |  |

## character / arm / section

A cross-section.

| Attribute | Value | Default | |
|---|---|---|---|
| `id` | text | none | Its name |
| `at` | number, 0 to 2 | required | Place on the limb, in joints: 0 shoulder or hip, 1 elbow or knee, 2 wrist or ankle |
| `width` | number, 0.5 to 80 | required | From side to side, cm |
| `depth` | number, 0.5 to 80 | required | From front to back, cm |
| `z` | number, -30 to 30 | 0 | How far its middle lies forward, cm |
| `round` | number, 0 to 1 | 1 | 1 is an ellipse, 0 a box |

## character / hand

The left hand.

| Attribute | Value | Default | |
|---|---|---|---|
| `length` | number, 1 to 40 | required | From the wrist to the fingertips, cm |

Holds 2 to 24 `<section>`. From the wrist to the fingertips.

## character / hand / section

A cross-section.

| Attribute | Value | Default | |
|---|---|---|---|
| `id` | text | none | Its name |
| `at` | number, 0 to 1 | required | 0 at the wrist, 1 at the fingertips |
| `width` | number, 0.5 to 80 | required | From side to side, cm |
| `depth` | number, 0.5 to 80 | required | From front to back, cm |
| `z` | number, -30 to 30 | 0 | How far its middle lies forward, cm |
| `round` | number, 0 to 1 | 1 | 1 is an ellipse, 0 a box |

## character / leg

The left leg.

Holds 2 to 24 `<section>`. From the hip to the ankle.

## character / leg / joints

Where its bones start.

| Attribute | Value | Default | |
|---|---|---|---|
| `hip` | three numbers | required | x y z of the left side, cm |
| `knee` | three numbers | required |  |
| `ankle` | three numbers | required |  |
| `toe` | three numbers | required | Where the foot bends |

## character / leg / section

A cross-section.

| Attribute | Value | Default | |
|---|---|---|---|
| `id` | text | none | Its name |
| `at` | number, 0 to 2 | required | Place on the limb, in joints: 0 shoulder or hip, 1 elbow or knee, 2 wrist or ankle |
| `width` | number, 0.5 to 80 | required | From side to side, cm |
| `depth` | number, 0.5 to 80 | required | From front to back, cm |
| `z` | number, -30 to 30 | 0 | How far its middle lies forward, cm |
| `round` | number, 0 to 1 | 1 | 1 is an ellipse, 0 a box |

## character / foot

The left foot.

Holds 2 to 24 `<section>`. From the ankle down to the sole. z counts from the ankle.

## character / foot / section

A cross-section.

| Attribute | Value | Default | |
|---|---|---|---|
| `id` | text | none | Its name |
| `y` | number, 0 to 250 | required | Height above the floor, cm |
| `width` | number, 0.5 to 80 | required | From side to side, cm |
| `depth` | number, 0.5 to 80 | required | From front to back, cm |
| `z` | number, -30 to 30 | 0 | How far its middle lies forward, cm |
| `round` | number, 0 to 1 | 1 | 1 is an ellipse, 0 a box |

## character / head

The head, which is a finished mesh.

| Attribute | Value | Default | |
|---|---|---|---|
| `y` | number, 20 to 250 | required | Height of the chin, cm |
| `z` | number, -30 to 30 | 0 | How far it lies forward, cm |
| `scale` | number, 0.3 to 3 | 1 | 1 is 28 cm from chin to crown |
