# LumenTrace

<p align="center">
  <img src="docs/images/christmas.png" width="59%" alt="A snow globe with a snowman and a house in it, among lanterns with holes like snowflakes">
  <img src="docs/images/cornell.png" width="39.3%" alt="The Cornell box, a room with a red wall, a green wall and two white blocks">
</p>

LumenTrace is a CPU ray tracer and path tracer written in C++20.
**[Try it in your browser](https://www.jiale.ca/lumentrace/)**

- Path tracing with multiple importance sampling and Sobol samples
- Mirrors, clear and coloured glass, soft shadows and depth of field
- Textures, normal maps and alpha maps
- Many threads, and a bounding volume hierarchy for scenes with many objects
- Every scene is [compared with Blender's picture of it](docs/testing.md#pictures-compared-with-blender)

## Gallery

| | |
| :---: | :---: |
| ![Four glowing balls over four dark boards that reflect them](docs/images/highlights.png)<br>Four lamps reflected in boards from smooth to rough | ![A clear glass ball, a teal glass ball and an amber glass cylinder](docs/images/glass.png)<br>Clear and coloured glass |
| ![A copper lantern with holes like flowers and a dented mirror ball in front of a brick wall](docs/images/maps.png)<br>Normal maps and alpha maps on smooth shapes | ![A globe, a can with a label and a mirror ball on a chequered floor](docs/images/textures.png)<br>Textures and a mirror |
| ![Shadows of a pole, a cylinder and two balls in a bright room](docs/images/soft-shadows.png)<br>Soft shadows of a square lamp | ![Six coloured balls in a row on a chequered floor](docs/images/depth-of-field.png)<br>A lens that is in focus on the yellow ball |

[The commands](docs/rendering.md#pictures) that make these pictures.

## Build

Install CMake 3.24 or later and a C++20 compiler.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The program is `build/lumentrace`, or `build/Release/lumentrace.exe` with Visual
Studio.

## Use

```sh
lumentrace --scene scenes/mirror.json --output mirror.png
lumentrace --scene scenes/cornell.json --integrator path --pixel-samples 256 --sampler sobol --output cornell.png
```

### Options

| Option | Meaning | Default |
| --- | --- | --- |
| `--scene FILE` | Scene to render, a `.json` file | |
| `--output FILE` | Image to write, a `.png` file | |
| `--width N`, `--height N` | Image size in pixels | 512 |
| `--size N` | Sets the width and the height together | |
| `--integrator NAME` | [Lighting method](docs/rendering.md#lighting-methods): `path` for path tracing, `whitted` for classic ray tracing, `normals` or `ambient` | `whitted` |
| `--pixel-samples N` | Rays through each pixel, a square number up to 65536. More give smoother edges and less noise | 1 |
| `--light-samples N` | Rays to each area light with `whitted`, a square number up to 65536. More give smoother shadows | 16 |
| `--max-depth N` | How often a ray can bounce, from 0 to 64 | 5 |
| `--sampler NAME` | [Where samples go](docs/rendering.md#samplers): `grid`, `jittered`, `random` or `sobol` | `jittered` |
| `--strategy NAME` | [How `path` looks for light](docs/rendering.md#looking-for-light): `uniform`, `cosine`, `lights` or `mis` | `mis` |
| `--accel NAME` | How to find what a ray hits: `bvh`, or `none` to try every object | `bvh` |
| `--seed N` | Chooses other random numbers | 0 |
| `--threads N` | Threads to render on, up to 256 | all |
| `--help` | Shows the options | |

The exit status is 0 on success, 2 if the command line is wrong and 1 if anything
else fails.

## Scene files

A scene is a JSON file with a camera, materials, lights and objects:

```json
{
  "version": 1,
  "camera": { "position": [0, 2, 6], "look_at": [0, 0.5, 0], "fov": 40 },
  "background": [0.3, 0.5, 0.7],
  "materials": {
    "floor": { "color": [0.6, 0.6, 0.6], "ambient": 0.1, "diffuse": 0.8 },
    "ball": { "color": [0.9, 0.4, 0.1], "ambient": 0.1, "diffuse": 0.7, "specular": 0.5 }
  },
  "lights": [{ "type": "point", "position": [-3, 5, 3] }],
  "objects": [
    { "shape": "quad", "material": "floor", "transform": [{ "scale": 4 }, { "rotate_x": -90 }] },
    { "shape": "sphere", "material": "ball", "transform": [{ "scale": 0.5 }, { "translate": [0, 0.5, 0] }] }
  ]
}
```

| Part | Keys |
| --- | --- |
| `camera` | `position`, `look_at`, `fov`, `up`, `lens_radius`, `focus_distance` |
| `materials` | `color`, `ambient`, `diffuse`, `specular`, `shininess`, `reflectivity`, `transparency`, `ior`, `emission`, `texture`, `normal_map`, `alpha_map` |
| `textures` | `type` (`checkerboard` or `image`), `colors`, `squares`, `file`, `repeat`, `encoding` |
| `lights` | `type` (`point` or `area`), `position`, `transform`, `intensity`, `texture` |
| `objects` | `shape` (`sphere`, `cylinder` or `quad`), `material`, `transform` |
| `transform` | A list of `translate`, `scale`, `rotate_x`, `rotate_y`, `rotate_z` and `axes`, applied in order |

[Scene files](docs/scene-files.md) explains every key. The folder
[`scenes`](scenes) has more examples.

## Documentation

- [Rendering](docs/rendering.md): the lighting methods, the samplers and the speed
- [Scene files](docs/scene-files.md): the whole format
- [Tests](docs/testing.md): what is tested, and the comparison with Blender
- [Development](docs/development.md): other builds, the source layout and the conventions
