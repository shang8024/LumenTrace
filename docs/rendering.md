# Rendering

The [README](../README.md#options) lists the options. This page says what the
lighting methods, the strategies and the samplers do, how to make the pictures,
and how fast the program is.

## Lighting methods

The `ambient` integrator gives each surface one flat colour. `whitted` adds
diffuse light, highlights and shadows from the scene's lights, and mirrors
and glass, which `--max-depth 0` turns off. `normals` shows the direction
each surface faces as a colour, which makes mistakes in the geometry easy to
see.

`path` is a path tracer. It follows light from the viewer back to one
surface after another, so surfaces light each other, which `whitted` leaves
out. Light comes from the surfaces that give it off, such as area lights,
from point lights, and from the background, which it takes to be all around
the scene like a sky. Surfaces scatter that light evenly, mirrors and glass
send it on as in `whitted`, and it goes through the holes of an alpha map.
Where a surface is in part mirror or glass, chance decides for each path
which part it meets. A highlight (`specular` and `shininess`) is a blurred
reflection of what is around the mirror direction, and not of lamps alone.
Ambient light is not used. It lights a scene by the laws of physics, which
`whitted` does not: a point light is weaker the farther away it is, by the
square of the distance, and a lamp is as bright as it is large. So one
scene file is not equally bright with both. A picture is noisy unless
`--pixel-samples` is high.

After three bounces a path that has little light left to bring is ended by
chance, and the paths that go on count for more, which keeps the picture as
bright as it was (Russian roulette). So a high `--max-depth` costs little.

With `whitted`, `--max-depth` counts the mirrors and glass surfaces in a row that
a ray can go on from. With `path` it counts surfaces of any kind.

## Looking for light

A surface gets more light from straight above it than from the side. So a
path goes on more often in a direction near the normal, as often as that
direction counts, and for a highlight near the mirror direction
(`--strategy cosine`). With `--strategy uniform` every direction is as
likely as any other. Both give the same picture in the end, but the first
has less noise for as many samples.

A path seldom runs into a small lamp, and never into a point light, which
has no size. So each surface that scatters a path also looks straight at a
lamp: chance picks one and a point on it, and its light counts if nothing
is in the way. Every strategy finds point lights so. `--strategy lights`
finds the objects that give off light in the same way, and their light then
counts there and not again when a path runs into them. The picture is the
same in the end, with far less noise when lamps are small. Light that
reaches a surface by way of a mirror or through glass still comes only with
the paths that run into the lamp.

When there are several lamps, the brighter a lamp seems to make a surface,
the more often the surface picks it. That goes by the lamp's strength, its
distance and the angle its light comes from. In `christmas`, which has
eleven lamps, the picture has as little noise as with six times as many
paths that pick each lamp as often as any other.

Neither way to find a lamp is good everywhere. Right next to a lamp, the
point that a surface aims at can be very close, a few paths bring back far
too much light, and they show as bright specks. And a narrow highlight
shows only a small part of a large lamp, which aiming seldom picks. In both
places a path that runs into the lamp does better. `--strategy mis`, the
default, does both at each surface and shares the lamp's light between
them: each way counts the more, the likelier it was to find the lamp in
that direction. This is multiple importance sampling with the power
heuristic. No place in the picture then does much worse than with the
better of the two ways alone, however badly the other one does there.

The scene `highlights` shows this. Its lamps are equally strong, but some
are small and some are large, and its boards are the smoother the farther
back they are. With `cosine`, few paths run into the small lamps. With
`lights`, the smooth boards fail to show the large lamps. With `mis` all of
them are there, for the same 16 paths in a pixel. The scene is modelled on
one in the paper that introduced the method, Veach and Guibas, "Optimally
Combining Sampling Techniques for Monte Carlo Rendering" (1995).

| `--strategy cosine` | `--strategy lights` | `--strategy mis` |
| --- | --- | --- |
| ![Four lamps over four boards, with specks nearly everywhere](images/strategy-cosine.png) | ![The same with specks where a smooth board shows a large lamp](images/strategy-lights.png) | ![The same with few specks](images/strategy-mis.png) |

```sh
lumentrace --scene scenes/highlights.json --integrator path --strategy mis --width 360 --height 240 --pixel-samples 16 --sampler sobol --max-depth 10 --output strategy-mis.png
```

## Samplers

Where the samples of a lamp go makes a difference, as the scene `soft-shadows`
shows. At the same 16 for each point, a grid draws the shadow's edge in steps. Random places turn the steps into
noise, and one random place in each cell of the grid keeps the noise low.

| `--sampler grid` | `--sampler jittered` | `--sampler random` |
| --- | --- | --- |
| ![Shadows with steps](images/sampler-grid.png) | ![Shadows with a little noise](images/sampler-jittered.png) | ![Shadows with more noise](images/sampler-random.png) |

```sh
lumentrace --scene scenes/soft-shadows.json --width 360 --height 240 --sampler grid --output sampler-grid.png
```

Random numbers decide a path: which point of a lamp a surface aims at, and
which way the path goes on. When each path of a pixel draws them alone,
some of the paths aim at nearly the same point and none at another part of
the lamp. With `--sampler sobol` the paths of a pixel share them out. What
each path needs at one step comes from one Sobol sequence, whose points are
spread evenly however many are taken, and each step has a sequence of its
own. Each sequence is put in a random order and scrambled anew for each
pixel (Owen scrambling, with the hash of Burley's "Practical Hash-based
Owen Scrambling"). So one path alone is as random as before and the picture
is the same in the end, with less noise for as many paths.

## Scenes

The folder `scenes` has the scenes. `sphere.json` is one white sphere on
black. `shapes.json` is a tilted ellipsoid and a sphere above a square
floor. `primitives.json` is a sphere, a cylinder and an ellipsoid standing
on a floor. `lights.json` puts two point lights over the same objects.
`mirror.json` stands them on a mirror floor and makes the sphere a mirror
too. `cornell.json` is the Cornell box, a room with a red and a green wall
and a lamp in the ceiling. `christmas.json` is a snow globe with a snowman and
a house in it, among lanterns. `highlights.json` is four boards, from smooth to
rough, under four lamps. The lamps of these three are as strong as `path` needs
them, and far too strong for `whitted`. The others are for the
[pictures](#pictures).

## Pictures

These commands make the pictures in the README. The first three take minutes.

```sh
lumentrace --scene scenes/christmas.json --integrator path --width 1200 --height 800 --pixel-samples 1024 --sampler sobol --max-depth 10 --output christmas.png
lumentrace --scene scenes/cornell.json --integrator path --size 800 --pixel-samples 1024 --sampler sobol --max-depth 10 --output cornell.png
lumentrace --scene scenes/highlights.json --integrator path --width 1200 --height 800 --pixel-samples 256 --sampler sobol --max-depth 10 --output highlights.png
lumentrace --scene scenes/glass.json --width 720 --height 480 --pixel-samples 16 --max-depth 8 --output glass.png
lumentrace --scene scenes/maps.json --width 720 --height 480 --pixel-samples 16 --output maps.png
lumentrace --scene scenes/textures.json --width 960 --height 640 --pixel-samples 16 --output textures.png
lumentrace --scene scenes/soft-shadows.json --width 720 --height 480 --pixel-samples 16 --output soft-shadows.png
lumentrace --scene scenes/depth-of-field.json --width 720 --height 480 --pixel-samples 64 --output depth-of-field.png
```

## Speed

Each thread renders a tile of 16 by 16 pixels at a time. When no tile is left, it
helps the others with the pixels of theirs, so a tile that takes long does not
keep the rest waiting. The image does not depend on the number of threads.

This is how long the picture with the soft shadows takes on a laptop with an
Intel Core i9-13900H, built with Visual Studio 2022:

| Threads | Time | Speed-up |
| ---: | ---: | ---: |
| 1 | 14.5 s | 1.0 |
| 2 | 7.2 s | 2.0 |
| 4 | 3.6 s | 4.0 |
| 6 | 2.4 s | 6.0 |
| 14 | 1.7 s | 8.7 |
| 20 | 1.5 s | 9.6 |

The processor has 6 fast cores and 8 slower ones, and each fast core runs two
threads. So the speed-up follows the number of threads up to 6, and grows more
slowly from there.

A scene with more than a few objects gets a bounding volume hierarchy (BVH), a
tree of boxes. Each box holds the two below it, down to boxes around single
objects. A ray that misses a box misses all that is in it, so it needs to be
tried on only a few of the objects. Where to split a box in two is decided by
the surface area heuristic: the larger the surface of a box, the more rays enter
it, so a large box should have few objects in it. The tree cuts the time for
`christmas`, which has 121 objects, to a third.

The more objects there are, the more it helps. `lumentrace_benchmark_bvh`, which
`-DLUMENTRACE_BUILD_BENCHMARKS=ON` adds to the build, measures how long a picture
of 64 by 64 pixels takes on one thread. It shows balls all over a cube:

| Balls | Without the tree | With the tree | Speed-up |
| ---: | ---: | ---: | ---: |
| 10 | 1.7 ms | 0.9 ms | 2.0 |
| 100 | 17.5 ms | 3.0 ms | 5.8 |
| 1,000 | 271 ms | 8.5 ms | 32 |
| 10,000 | 3.5 s | 17.4 ms | 204 |
| 100,000 | 43.3 s | 29.1 ms | 1,490 |
