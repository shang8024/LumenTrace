# LumenTrace

<p align="center">
  <img src="docs/images/christmas.png" width="59%" alt="A snow globe with a snowman and a house in it, among lanterns with holes like snowflakes">
  <img src="docs/images/cornell.png" width="39.3%" alt="The Cornell box, a room with a red wall, a green wall and two white blocks">
</p>

LumenTrace is a CPU ray tracer written in C++20. It grows one feature at
a time, and each feature comes with tests that check it against results
worked out by hand. Its picture of every scene is compared with the one
that Blender makes of the same scene.

The project is under development. Today it renders spheres, ellipsoids,
cylinders and parallelograms placed by affine transforms. Surfaces are
lit by ambient light, by point lights with sharp shadows and by area
lights with soft ones. They can be mirrors or glass, and they can have
holes. Images or checkerboards can cover them, and normal maps can make
them look rough. The camera can blur what is out of focus. A path tracer,
which made the pictures above, also follows the light that surfaces send to
each other.

## Build

Install CMake 3.24 or later and a C++20 compiler. The project is built
and tested with Visual Studio 2022 (MSVC 19.39), MinGW-w64 GCC 14 and
GCC 11 on Linux.

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

With Visual Studio the program is `build/Release/lumentrace.exe`. With
Ninja or Make, add `-DCMAKE_BUILD_TYPE=Release` to the first command.
The program is then `build/lumentrace`.

The first command downloads three libraries and checks that they are the
expected files: [libpng](http://www.libpng.org/pub/png/libpng.html) and
[zlib](https://zlib.net) for PNG files, and
[JSON for Modern C++](https://github.com/nlohmann/json) for scene files.

Add `-DLUMENTRACE_WARNINGS_AS_ERRORS=ON` to the first command to stop
the build on any compiler warning. Add `-DLUMENTRACE_LTO=OFF` to build
sooner after a change. The program is then slower, because release builds
no longer use link-time optimisation.

With [Emscripten](https://emscripten.org) the renderer becomes a module for
web pages, `build/web/web/lumentrace.js` and `lumentrace.wasm`. The comment
at the top of `web/engine.cpp` shows how a page uses it.

```sh
emcmake cmake -S . -B build/web -DCMAKE_BUILD_TYPE=Release
cmake --build build/web
```

## Render

```sh
lumentrace --scene scenes/mirror.json --output mirror.png
lumentrace --scene scenes/sphere.json --size 256 --output sphere.png
lumentrace --scene scenes/primitives.json --integrator normals --width 640 --height 360 --output normals.png
lumentrace --scene scenes/cornell.json --integrator path --size 800 --pixel-samples 1024 --sampler sobol --max-depth 10 --output cornell.png
lumentrace --scene scenes/christmas.json --integrator path --width 1200 --height 800 --pixel-samples 1024 --sampler sobol --max-depth 10 --output christmas.png
```

| Option | Meaning |
| --- | --- |
| `--scene FILE` | Scene to render: a [scene file](#scene-files), whose name ends in `.json` |
| `--output FILE` | Image file to write. The name ends in `.png` |
| `--width N`, `--height N` | Image size in pixels. Both are 512 by default |
| `--size N` | Sets the width and the height together |
| `--pixel-samples N` | Anti-aliasing: how many rays go through each pixel, a square number from 1 to 65536. More give smoother edges and take longer. With `path`, each ray is one path, and more give less noise. The default is 1, which is no anti-aliasing |
| `--light-samples N` | Soft shadows: how many rays go to each area light, a square number from 1 to 65536. More give smoother shadows and take longer. The default is 16. `path` does not use it |
| `--sampler NAME` | Where these rays go: `grid` spaces them evenly, `jittered` (default) puts one at a random place in each cell of a grid, and `random` puts them anywhere. `sobol` takes the points of a scrambled Sobol sequence, also for all that decides a path, which gives `path` less noise |
| `--seed N` | Chooses other random numbers. The same seed always gives the same image. The default is 0 |
| `--integrator NAME` | Lighting method: `ambient`, `normals`, `whitted` (default) or `path` |
| `--max-depth N` | How many mirrors and glass surfaces in a row a ray can go on from with `whitted`, from 0 to 64. 0 turns mirrors and glass off. With `path`, how many surfaces of any kind a path can bounce off. The default is 5 |
| `--strategy NAME` | How `path` looks for light from a surface. With `uniform` a path goes on in any direction. With `cosine` it goes on more often near the normal, and for a highlight near the mirror direction, which gives less noise. `lights` does the same and also looks straight at a lamp from each surface, which gives far less noise when lamps are small. `mis` (default) lets a lamp count both where a surface looks at it and where a path runs into it, each where it does well |
| `--accel NAME` | How to find what a ray hits. `bvh` (default) looks for it in a [tree of boxes](#speed), and `none` tries every object, which takes longer when there are many. The image is the same |
| `--threads N` | How many threads render the image, from 1 to 256. The image is the same with any number. The default is as many as the processor runs at once |
| `--help` | Shows the options |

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
| ![Four lamps over four boards, with specks nearly everywhere](docs/images/strategy-cosine.png) | ![The same with specks where a smooth board shows a large lamp](docs/images/strategy-lights.png) | ![The same with few specks](docs/images/strategy-mis.png) |

```sh
lumentrace --scene scenes/highlights.json --integrator path --strategy mis --width 360 --height 240 --pixel-samples 16 --sampler sobol --max-depth 10 --output strategy-mis.png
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

The last two of the commands above make the pictures at the top of this page,
which takes minutes. [Pictures](#pictures) has more.

The exit status is 0 on success, 2 if the command line is wrong and 1 if
anything else fails. The output file is written only after rendering
succeeds.

## Pictures

Images cover the wall, the globe and the can, and a checkerboard the floor. The
mirror ball shows them once more.

![A globe, a can with a label and a mirror ball on a chequered floor](docs/images/textures.png)

```sh
lumentrace --scene scenes/textures.json --width 960 --height 640 --pixel-samples 16 --output textures.png
```

Glass bends light and reflects some of it, the more the flatter the light
meets it. Coloured glass takes more out of the light the thicker it is.

![A clear glass ball, a teal glass ball and an amber glass cylinder](docs/images/glass.png)

```sh
lumentrace --scene scenes/glass.json --width 720 --height 480 --pixel-samples 16 --max-depth 8 --output glass.png
```

A square lamp on the left, which the mirror ball shows, casts soft shadows.
A shadow is sharp where the object stands and grows softer with distance.

![Shadows of a pole, a cylinder and two balls in a bright room](docs/images/soft-shadows.png)

```sh
lumentrace --scene scenes/soft-shadows.json --width 720 --height 480 --pixel-samples 16 --output soft-shadows.png
```

Where the samples of the lamp go makes a difference. At the same 16 for each
point, a grid draws the shadow's edge in steps. Random places turn the steps into
noise, and one random place in each cell of the grid keeps the noise low.

| `--sampler grid` | `--sampler jittered` | `--sampler random` |
| --- | --- | --- |
| ![Shadows with steps](docs/images/sampler-grid.png) | ![Shadows with a little noise](docs/images/sampler-jittered.png) | ![Shadows with more noise](docs/images/sampler-random.png) |

```sh
lumentrace --scene scenes/soft-shadows.json --width 360 --height 240 --sampler grid --output sampler-grid.png
```

A lens shows things sharp at one distance, here that of the yellow ball. The
closer or farther the others are, the more they are blurred.

![Six coloured balls in a row on a chequered floor](docs/images/depth-of-field.png)

```sh
lumentrace --scene scenes/depth-of-field.json --width 720 --height 480 --pixel-samples 64 --output depth-of-field.png
```

The wall, the ground and the mirror ball are smooth. Their grooves and dents come
from normal maps. The holes of the lantern come from an alpha map, and the lamp
inside shines through them.

![A copper lantern with holes like flowers and a dented mirror ball in front of a brick wall](docs/images/maps.png)

```sh
lumentrace --scene scenes/maps.json --width 720 --height 480 --pixel-samples 16 --output maps.png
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

## Scene files

A scene file is a JSON file. It describes what there is to see, and the
[options](#render) say how to render it. The folder `scenes` has the files
that come with the program.

```json
{
  "version": 1,
  "camera": { "position": [0, 2, 6], "look_at": [0, 0.5, 0], "fov": 40 },
  "background": [0.3, 0.5, 0.7],
  "textures": {
    "tiles": { "type": "checkerboard", "colors": [[1, 1, 1], [0.2, 0.2, 0.2]], "squares": [8, 8] }
  },
  "materials": {
    "floor": { "color": [0.6, 0.6, 0.6], "texture": "tiles", "ambient": 0.1, "diffuse": 0.8 },
    "ball": { "color": [0.9, 0.4, 0.1], "ambient": 0.1, "diffuse": 0.7, "specular": 0.5 }
  },
  "lights": [
    { "type": "point", "position": [-3, 5, 3] }
  ],
  "objects": [
    { "shape": "quad", "material": "floor", "transform": [{ "scale": 4 }, { "rotate_x": -90 }] },
    {
      "shape": "sphere",
      "material": "ball",
      "transform": [{ "scale": 0.5 }, { "translate": [0, 0.5, 0] }]
    }
  ]
}
```

| Part | Keys |
| --- | --- |
| The file | `version` (1), `camera` and `objects`. `background` (black), `ambient_light` (white), `textures`, `materials` and `lights` can be left out |
| `camera` | `position`, `look_at` and `fov`, the vertical field of view in degrees. `up` is +y if left out. `lens_radius` (0) blurs what is closer or farther than `focus_distance`, which is the distance of `look_at` if left out. It takes several `--pixel-samples` to see it |
| A texture | `type`, which is `checkerboard` or `image`. A checkerboard has two `colors`, the first for the lower left corner, and `squares`, how many there are across and up. An image has `file`, a PNG file named from the scene file's folder. `repeat`, how many times it fits across and up, is `[1, 1]` if left out. `encoding` says what a PNG file holds: colours on the sRGB curve with `srgb` (default), or values as they are with `linear`, for alpha maps and normal maps |
| A material | `color` (white), `texture`, the name of one that filters the colour (none), `alpha_map`, the name of a texture whose red says how much of the surface there is at each place, from 0 for a hole to 1 (none), `normal_map`, the name of a texture that says where the surface seems to face at each place (none), `ambient` (1), `diffuse` (0), `specular` (0), `shininess` (32), `reflectivity` (0), `transparency` (0), `ior`, the index of refraction (1.5), and `emission`, the light that the front of the surface gives off (black), which makes the object a light. Each can be left out, and then has the value given here |
| A light | `type`, which is `point` or `area`. A point light has `position`. An area light is a panel that shines from its front. It starts out as a `quad` does, and `transform` places it. `texture` names one that filters its light (none). For both, `intensity` is white if left out. A light of another shape is an object whose material has `emission` |
| An object | `shape`, which is `sphere`, `cylinder` or `quad`, and `material`, the name of one. `transform` places the shape in the world |

A transform is a list of steps, which apply in the order they are
written. A step is one of `translate`, `scale`, `rotate_x`, `rotate_y`
and `rotate_z` in degrees, or `axes`, which gives the points that the
shape's x, y and z unit vectors move to. [Conventions](#conventions) says
how each shape starts out.

A key that is not in the table is an error, so a misspelled key cannot go
unnoticed. An error message gives the place in the file, such as
`objects[1].transform[0].scale: expected 3 numbers`.

## Tests

`ctest` runs the unit tests, compares a picture of every scene with the
one that Blender made of it, and then runs the program itself.

### Unit tests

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

### Pictures compared with Blender

Whether a whole picture is right is for the render test to say.
[Blender](https://www.blender.org) 5.3 rendered every scene in `scenes` with
Cycles, and its pictures are in `tests/reference`. The test renders each scene
with this program, at the same size, and compares the two pictures.

Cycles is a path tracer too. So `christmas`, `cornell` and `highlights` are
rendered with `path`, and Blender gets the same surfaces and the same lamps, with
nothing added to make the pictures match. This is what both make of `cornell`
with 4096 paths for each pixel:

![The Cornell box as LumenTrace renders it and as Blender does, and the difference between the two](docs/images/cornell-comparison.png)

The other scenes are rendered with `whitted`, whose light is simpler than that
of Cycles. It does not fade with distance, a highlight follows the Phong
formula, and ambient light stands in for the light that surfaces send to each
other. So `tools/blender_reference.py` builds each of these out of Cycles'
shader nodes, and its first lines say how.

![Three scenes as LumenTrace renders them and as Blender does, and the difference between the two](docs/images/blender-comparison.png)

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

## Source layout

| Folder | Contents |
| --- | --- |
| `src/core` | Vectors, colours, rays, boxes, affine transforms, the laws of refraction, random numbers and sample patterns, and the image buffer with the sRGB curve |
| `src/scene` | The `Shape` interface and the shapes (sphere, cylinder and quad), the tree that finds what a ray hits, textures, the camera, materials, lights and the scene |
| `src/render` | Shading, the integrators and the render loop, which runs on several threads |
| `src/io` | Image files and scene files |
| `src/cli.*`, `src/main.cpp` | The command line |
| `scenes` | Scene files, and images made for them |
| `tests` | Unit tests, a small test harness, and the render test with Blender's pictures in `tests/reference` |
| `tools` | The scripts that make `scenes/christmas.json`, the maps for `scenes/maps.json` and Blender's pictures, and a program that measures the speed-up of the tree |
| `docs` | The pictures on this page |

Everything except `main` is in the library `lumentrace_core`, so the
tests link the same code the program runs. A folder uses only the
folders above it in the table.

## Conventions

- The world is right-handed. A camera that looks along -z with +y up has
  +x on its right.
- A world-space ray has a direction of length 1, so `t` is a distance.
- Each shape is defined in its own object space: a sphere of radius 1 at
  the origin, a cylinder of radius 1 around the y axis from y = -1 to
  y = 1, or a square from -1 to 1 in the plane z = 0. A `Transform` places
  it in the world. A ray is moved into object space to be tested, and
  keeps the same `t` there.
- A ray that starts on a surface is made by `spawn_ray`, which moves its
  origin off the surface by more than the rounding error.
- A normal is moved to world space with the inverse transpose of the
  transform. It always points out of the surface. `Hit::front_face` says
  which side the ray came from.
- Light sees `Hit::shading_normal`, which a normal map turns away from the
  true normal. The true one says which side a ray comes from and where the
  next one starts.
- A normal map can turn the normal so far that it faces away from the viewer.
  Diffuse light and highlights use it as it is. A mirror and glass turn it
  back until it just faces the viewer, because the laws of reflection and
  refraction need a normal that faces the ray.
- In a normal map red, green and blue from 0 to 1 stand for -1 to 1 to where
  `u` grows, to where `v` grows and out of the surface. So (0.5, 0.5, 1)
  leaves the normal as it is.
- Light does not fade with distance, and highlights take the colour of the
  light, as in the classic Phong model. An area light, like any object that
  gives off light, is many small point lights spread evenly over its
  surface, and its `intensity` or `emission` is that of all of them
  together. This is how `whitted` sees lights. `path` is described under
  [Render](#render).
- A hit has a place in the picture that covers the surface: `u` from 0 at
  the left to 1 at the right, and `v` from 0 at the bottom to 1 at the top.
  Seen from outside, the picture is not mirrored.
- The colours of an image on a surface are blended between the centres of
  its pixels.
- Glass has air around it. It must be a closed shape, so not a square, and
  two glass shapes must not overlap. Its `color` is what is left of white
  light after one unit of glass. Its shadow is as dark as any other.
- The random numbers depend only on the seed and the pixel, so neither the
  order of the pixels nor the number of threads matters.
- An image holds linear colour as floating point, with row 0 at the top.
  A value is clamped to the range 0 to 1 and rounded only when a file is
  written. PNG files hold the values on the sRGB curve, as viewers expect.
