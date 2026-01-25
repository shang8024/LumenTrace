# LumenTrace

![A globe, a can with a label and a mirror ball on a chequered floor](docs/images/textures.png)

LumenTrace is a CPU ray tracer written in C++20. It grows one feature at
a time, and each feature comes with tests that check it against results
worked out by hand.

The project is under development. Today it renders spheres, ellipsoids,
cylinders and parallelograms placed by affine transforms. Surfaces are
lit by ambient light, by point lights with sharp shadows and by area
lights with soft ones. They can be mirrors or glass, and they can have
holes. Images or checkerboards can cover them, and normal maps can make
them look rough. The camera can blur what is out of focus.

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

## Render

```sh
lumentrace --scene scenes/textures.json --width 960 --height 640 --pixel-samples 16 --output textures.png
lumentrace --scene mirror --output mirror.png
lumentrace --scene sphere --size 256 --output sphere.png
lumentrace --scene primitives --integrator normals --width 640 --height 360 --output normals.png
```

| Option | Meaning |
| --- | --- |
| `--scene SCENE` | Scene to render: a [scene file](#scene-files), or a built-in scene: `sphere`, `shapes`, `primitives`, `lights` or `mirror` |
| `--output FILE` | Image file to write. The name ends in `.png`, or in `.ppm` for linear values |
| `--width N`, `--height N` | Image size in pixels. Both are 512 by default |
| `--size N` | Sets the width and the height together |
| `--pixel-samples N` | Anti-aliasing: how many rays go through each pixel, a square number from 1 to 65536. More give smoother edges and take longer. The default is 1, which is no anti-aliasing |
| `--light-samples N` | Soft shadows: how many rays go to each area light, a square number from 1 to 65536. More give smoother shadows and take longer. The default is 16 |
| `--sampler NAME` | Where these rays go: `grid` spaces them evenly, `jittered` (default) puts one at a random place in each cell of a grid, and `random` puts them anywhere |
| `--seed N` | Chooses other random numbers. The same seed always gives the same image. The default is 0 |
| `--integrator NAME` | Lighting method: `ambient`, `normals`, `phong` or `whitted` (default) |
| `--max-depth N` | How many mirrors and glass surfaces in a row a ray can go on from with `whitted`, from 0 to 64. The default is 5 |
| `--threads N` | How many threads render the image, from 1 to 256. The image is the same with any number. The default is as many as the processor runs at once |
| `--help` | Shows the options |

The built-in scene `sphere` is one white sphere on black. `shapes` is a
tilted ellipsoid and a sphere above a square floor. `primitives` is a
sphere, a cylinder and an ellipsoid standing on a floor. `lights` puts two
point lights over the same objects. `mirror` stands them on a mirror floor
and makes the sphere a mirror too.

The `ambient` integrator gives each surface one flat colour. `phong` adds
diffuse light, highlights and shadows from the scene's lights.
`whitted` is `phong` with mirrors and glass. `normals` shows the direction each
surface faces as a colour, which makes mistakes in the geometry easy to
see.

The first command above makes the picture at the top of this page.
[Pictures](#pictures) has more.

The exit status is 0 on success, 2 if the command line is wrong and 1 if
anything else fails. The output file is written only after rendering
succeeds.

## Pictures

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

## Scene files

A scene file is a JSON file. It describes what there is to see, and the
[options](#render) say how to render it. The folder `scenes` has one file for
each built-in scene, and more for the [pictures](#pictures).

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
| A texture | `type`, which is `checkerboard` or `image`. A checkerboard has two `colors`, the first for the lower left corner, and `squares`, how many there are across and up. An image has `file`, a PNG or PPM file named from the scene file's folder. `repeat`, how many times it fits across and up, is `[1, 1]` if left out. `encoding` says what a PNG file holds: colours on the sRGB curve with `srgb` (default), or values as they are with `linear`, for alpha maps and normal maps |
| A material | `color` (white), `texture`, the name of one that filters the colour (none), `alpha_map`, the name of a texture whose red says how much of the surface there is at each place, from 0 for a hole to 1 (none), `normal_map`, the name of a texture that says where the surface seems to face at each place (none), `ambient` (1), `diffuse` (0), `specular` (0), `shininess` (32), `reflectivity` (0), `transparency` (0) and `ior`, the index of refraction (1.5). Each can be left out, and then has the value given here |
| A light | `type`, which is `point` or `area`. A point light has `position`. An area light is a panel that shines from its front. It starts out as a `quad` does, and `transform` places it. `texture` names one that filters its light (none). For both, `intensity` is white if left out |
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

`ctest` runs the unit tests and then runs the program itself.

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
- Shading tests compare diffuse light and highlights with the Phong
  formula worked out by hand, for lamps in front of a surface and behind
  it.
- The edge of a ball's shadow must lie within 0.000001 of where geometry
  puts it. The soft edge of the shadow of a wall in front of an area light
  must have the width that geometry gives it.
- A ball that is out of focus must be blurred over as many pixels as
  geometry predicts, and one that is in focus must stay sharp.
- Mirror tests check where a flat mirror shows an object, how a mirror
  mixes its own colour with what it shows, and how many times a ray
  bounces between two mirrors.
- A square with an image on it that fills the view must give the same image
  back.
- Layers that let part of the light through must dim what is behind them, and
  the light that falls through them, by the product of their shares.
- A normal map must turn the normal of a surface to the side it says, however
  the surface is placed.
- Glass is compared with Snell's law and Fresnel's equations. A glass ball
  must bend light to its focus, and it must be invisible when everything
  around it has one colour, because no light may be lost.
- Render tests count the pixels a sphere, a cylinder or a shadow covers
  and compare the count with the size geometry predicts.
- Scene files with a mistake of each kind must be refused with the place
  of the mistake. The files for the built-in scenes must give the same
  images as the scenes themselves.
- PNG files are written and read back for every value a byte can have, and
  the reader is given a file made by another program and damaged files.
- With several samples to a pixel, a pixel that an edge crosses must get the
  share of it that is covered, within the error that the number of samples
  allows.
- An image must be the same on any number of threads.
- The reference images in `tests/golden` must match byte for byte. They
  match on all three compilers listed above.

The same tests pass under AddressSanitizer, UndefinedBehaviorSanitizer and
ThreadSanitizer.

`tools/mutation_check.py` checks the tests themselves. It puts one small
bug at a time into a copy of the code, such as a flipped sign or an
ignored camera setting, and reports any bug that no test notices. The
tests catch all 462 bugs on its list.

```sh
python tools/mutation_check.py
```

## Source layout

| Folder | Contents |
| --- | --- |
| `src/math` | Vectors, colours, rays, affine transforms and the laws of refraction |
| `src/sampling` | Random numbers and sample patterns |
| `src/image` | The image buffer and the sRGB curve |
| `src/geometry` | The `Shape` interface and the shapes: sphere, cylinder and quad |
| `src/scene` | Camera, lights, textures, materials, the scene and the built-in scenes |
| `src/render` | Shading, the integrators and the render loop, which runs on several threads |
| `src/io` | Image files and scene files |
| `src/app` | The command line |
| `scenes` | Scene files, and images made for them |
| `tests` | Unit tests, a small test harness and the reference images |
| `tools` | The mutation check, and the script that makes the maps for `scenes/maps.json` |
| `cmake` | The libraries the build downloads |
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
- In a normal map red, green and blue from 0 to 1 stand for -1 to 1 to where
  `u` grows, to where `v` grows and out of the surface. So (0.5, 0.5, 1)
  leaves the normal as it is.
- Light does not fade with distance, and highlights take the colour of the
  light, as in the classic Phong model. An area light is many small point
  lights.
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
  PPM files hold them as they are, for the tests.
