# LumenTrace

<p align="center">
  <img src="docs/images/christmas.png" width="36.8%" alt="A snow globe with a snowman and a house in it, among lanterns with holes like snowflakes">
  <img src="docs/images/halloween.png" width="36.8%" alt="A cracked crystal ball with a graveyard, a spider and a full moon in it, among carved pumpkins and candles">
  <img src="docs/images/cornell.png" width="24.5%" alt="The Cornell box, a room with a red wall, a green wall and two white blocks">
</p>

A CPU ray tracer and path tracer in C++20.

[Browser demo](https://www.jiale.ca/lumentrace/)

- Path tracing with multiple importance sampling and Sobol samples
- Mirrors, clear and coloured glass, soft shadows and depth of field
- Textures, normal maps and alpha maps
- Multithreaded rendering and BVH acceleration
- [Reference renders from Blender Cycles](docs/testing.md#pictures-compared-with-blender)

## Gallery

| | |
| :---: | :---: |
| ![Four glowing balls over four dark boards that reflect them](docs/images/highlights.png)<br>Four lamps reflected in boards from smooth to rough | ![A clear glass ball, a teal glass ball and an amber glass cylinder](docs/images/glass.png)<br>Clear and coloured glass |
| ![A copper lantern with holes like flowers and a dented mirror ball in front of a brick wall](docs/images/maps.png)<br>Normal maps and alpha maps on smooth shapes | ![A globe, a can with a label and a mirror ball on a chequered floor](docs/images/textures.png)<br>Textures and a mirror |
| ![Shadows of a pole, a cylinder and two balls in a bright room](docs/images/soft-shadows.png)<br>Soft shadows of a square lamp | ![Six coloured balls in a row on a chequered floor](docs/images/depth-of-field.png)<br>A lens that is in focus on the yellow ball |

[Gallery render commands](docs/rendering.md#pictures)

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

See the [JSON format and example](docs/scene-files.md) or browse [sample scenes](scenes).

## Documentation

- [Integrators, sampling and benchmarks](docs/rendering.md)
- [Unit tests and reference renders](docs/testing.md)
- [Build options and source layout](docs/development.md)
