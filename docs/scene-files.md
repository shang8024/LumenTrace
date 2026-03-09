# Scene files

A scene file is a JSON file. It describes what there is to see, and the
[options](../README.md#options) say how to render it. The folder `scenes` has the files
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
shape's x, y and z unit vectors move to. [Conventions](development.md#conventions) says
how each shape starts out.

A key that is not in the table is an error, so a misspelled key cannot go
unnoticed. An error message gives the place in the file, such as
`objects[1].transform[0].scale: expected 3 numbers`.
