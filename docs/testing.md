# Tests

`ctest` runs unit and CLI tests. Release builds also compare renders with Blender Cycles.

## Unit tests

- Camera rays, intersections, transformed normals and BVH results against linear traversal.
- Phong shading, shadows, Fresnel reflection, refraction and texture maps.
- Path estimates against analytic scenes, including white-furnace tests and checks for light sampling and MIS.
- Sample distributions, Sobol scrambling and deterministic renders across thread counts.
- Scene and PNG parsing, output encoding and CLI errors.

## Pictures compared with Blender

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
