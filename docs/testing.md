# Tests

`ctest` runs the unit tests, compares a picture of every scene with the
one that Blender made of it, and then runs the program itself.

## Unit tests

A unit test checks one function.

- Ray and shape tests compare hit distances, hit points and normals with
  values worked out by hand. They cover rays that start inside a shape,
  rays along an edge, and shapes that are stretched, sheared or mirrored.
- Normals on a sheared ellipsoid and on a tilted, stretched cylinder are
  compared with the gradient of the surface's equation, which the tests
  work out on their own.
- Camera tests check the position, the view direction, the up direction,
  the field of view and the aspect ratio one at a time.
- More than 300,000 rays are sent off the surfaces of a sphere, a cylinder
  and a square, and none may hit the surface it starts from.
- A shape must fill the box around it and stay inside, however it is placed.
  The tree of these boxes must find all that a ray goes through, also when the
  boxes are flat, all in one place or of very different sizes. A ray must hit
  the same with the tree as without.
- The points that are spread over a shape when it is a light must lie
  where a ray meets the shape, and be as close together as its area says,
  also when the shape is stretched unevenly.
- Shading tests compare diffuse light and highlights with the Phong
  formula worked out by hand, for lamps in front of a surface and behind
  it.
- The edge of a ball's shadow must lie within 0.000001 of where geometry
  puts it. The soft edge of the shadow of a wall in front of an area light
  must have the width that geometry gives it.
- Mirror tests check where a flat mirror shows an object, how a mirror
  mixes its own colour with what it shows, and how many times a ray
  bounces between two mirrors.
- Layers that let part of the light through must dim what is behind them, and
  the light that falls through them, by the product of their shares.
- A normal map must turn the normal of a surface to the side it says, however
  the surface is placed.
- Glass is compared with Snell's law and Fresnel's equations. A glass ball
  must bend light to its focus, and it must be invisible when everything
  around it has one colour, because no light may be lost.
- The path tracer is tried on cases that a formula answers. A ball in even
  light must be as bright as its albedo. In a closed room whose walls give
  off light, each bounce must add the share that the formula gives, and with
  no limit to the bounces the light must add up to the sum of that series.
  The mean of 40,000 paths must be within four standard errors of the answer,
  with every strategy. In even light every path of the cosine strategy must
  bring back the same, and a mirror ball and a clear glass ball must send on
  all the light that meets them. A pane of glass must reflect as many paths
  as Fresnel's equations say. A highlight must send on the share of even
  light, and of the light of a round lamp, that its formula gives.
- Lamps are tried in the same way. A point light must light a floor by the
  formula for its distance and angle, with no noise at all, and a screen
  with holes must let its share of that light past. A square lamp, a
  stretched ball and a can over a floor must each light it by what they take
  up of the view, whether paths run into the lamp or aim at it, and only
  from the front. A lamp must count once: in a room with mirrors, behind
  clear glass, and when its shape cannot be aimed at. Paths that aim at a
  small lamp must be far closer to each other than paths that find it by
  chance, and so must paths that aim at the bright ones among many lamps more
  often. When both ways to find a lamp share its light, paths must be far
  closer to each other than with the worse way alone, and what the sharing
  costs against the better way must be a small part of the light itself:
  for a small lamp, for a large lamp in a narrow highlight, and for a lamp
  right over a surface.
- The first points of the Sobol sequence are compared with the sequence
  itself, and the scrambling with the values printed in the paper. However
  the points are scrambled, each run of 16, 64 or 256 must have one point in
  each cell of every grid of that many cells, and so must the samples of a
  pixel and the samples that each of them takes of a lamp. Pixels whose
  paths get their numbers this way must have the same mean as with random
  numbers and be far less off.
- Scene files with a mistake of each kind must be refused with the place
  of the mistake.
- PNG files are written and read back for every value a byte can have, and
  the reader is given a file made by another program and damaged files.
- An image must be the same on any number of threads.

The same tests pass under AddressSanitizer, UndefinedBehaviorSanitizer and
ThreadSanitizer.

## Pictures compared with Blender

Whether a whole picture is right is for the render test to say.
[Blender](https://www.blender.org) 5.3 rendered every scene in `scenes` with
Cycles, and its pictures are in `tests/reference`. The test renders each scene
with this program, at the same size, and compares the two pictures.

Cycles is a path tracer too. So `christmas`, `cornell` and `highlights` are
rendered with `path`, and Blender gets the same surfaces and the same lamps, with
nothing added to make the pictures match. This is what both make of `cornell`
with 4096 paths for each pixel:

![The Cornell box as LumenTrace renders it and as Blender does, and the difference between the two](images/cornell-comparison.png)

The other scenes are rendered with `whitted`, whose light is simpler than that
of Cycles. It does not fade with distance, a highlight follows the Phong
formula, and ambient light stands in for the light that surfaces send to each
other. So `tools/blender_reference.py` builds each of these out of Cycles'
shader nodes, and its first lines say how.

![Three scenes as LumenTrace renders them and as Blender does, and the difference between the two](images/blender-comparison.png)

This makes Blender's pictures again, in a few minutes:

```sh
blender -b --factory-startup -P tools/blender_reference.py
```

A pixel differs by as much as its channel that differs most, with channels
from 0 to 1 as the PNG files hold them. The test measures the mean of that
over the picture, and the share of the pixels that differ by more than 0.05.
It sends 64 rays through each pixel with `whitted`. With `path` it follows 256
paths, which leaves more noise, so each square of 4 by 4 pixels then counts as
one pixel of their mean colour.

| Scene | Mean difference | Pixels more than 0.05 off |
| --- | ---: | ---: |
| `christmas` | 0.0040 | none |
| `cornell` | 0.0026 | none |
| `highlights` | 0.0020 | none |
| `sphere` | 0.0001 | 0.04% |
| `shapes` | 0.0001 | 0.03% |
| `primitives` | 0.0001 | none |
| `lights` | 0.0002 | none |
| `mirror` | 0.0006 | none |
| `textures` | 0.0017 | none |
| `glass` | 0.0015 | 0.08% |
| `soft-shadows` | 0.0011 | 0.01% |
| `depth-of-field` | 0.0038 | 0.01% |
| `maps` | 0.0032 | 0.04% |

A scene fails when one of its numbers is more than about twice what the table
shows, and no scene's limits are less than 0.0005 and 0.1%. That is tight
enough to fail a ball that has moved by one pixel or a lamp that is 5% weaker.
A highlight covers few pixels, so a small change to a highlight alone can pass.

Most of what the table shows is noise, because both programs send random
rays, and the edges of balls and cylinders, which Blender draws as meshes with
256 faces around. In `cornell` it is noise alone: it shrinks as either program
follows more paths, and over the whole picture the two are equally bright to
within 0.02%. `christmas` has more noise, because much of its light comes through
glass, where no path can aim at a lamp. With 4096 paths for each pixel its
difference is 0.0023. In two places the programs go different ways:

- Blender dims light that grazes a surface with a normal map, which softens
  the edge where such a surface turns away from the light. This program does
  not, so the paving in `maps` is a little brighter here.
- In `glass.json` the bottom of the amber cylinder lies exactly on the floor,
  so rounding decides which of the two a ray meets first. The two programs
  differ in a small patch at the cylinder's base.

Only an optimised build runs the render test, as `ctest -C Release` does. A
debug build would take minutes to render the scenes.
