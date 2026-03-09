# Development

## Build

The project is built and tested with Visual Studio 2022 (MSVC 19.39), MinGW-w64
GCC 14 and GCC 11 on Linux. With Ninja or Make, add `-DCMAKE_BUILD_TYPE=Release`
to the first command.

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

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
| `docs` | These pages and their pictures |

Everything except `main` is in the library `lumentrace_core`, so the
tests link the same code the program runs. A folder uses only the
folders above it in the table.

[Tests](testing.md) says what the tests check.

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
  [Rendering](rendering.md#lighting-methods).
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
