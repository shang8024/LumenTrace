"""Make scenes/christmas.json, a snow globe among lanterns, and the images it needs.

    python tools/make_christmas.py

The images go to scenes/textures. The script needs nothing but Python.
"""

import json
import math
import random

from make_maps import FOLDER, smooth_step, write_png

# The middle of the globe, whose radius is 1.
GLOBE = (0, 1.05, 0)

# The house: half its width, half its depth, how high the walls are and how much higher the
# roof is. The walls also go into the ground, which is not level.
WIDE, DEEP, HIGH, RISE, SUNK = 0.19, 0.165, 0.24, 0.19, 0.1


def add(a, b):
    return [x + y for x, y in zip(a, b)]


def in_globe(x, y, z):
    """A place, given from the middle of the globe."""
    return add(GLOBE, (x, y, z))


def turned(place, degrees):
    """A place after a turn around the y axis."""
    x, y, z = place
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    return [c * x + s * z, y, c * z - s * x]


# Objects


def item(shape, material, size, place, roll=0, tilt=0, turn=0):
    """An object that rolls around the z axis, tilts around x and turns around y, in degrees."""
    steps = [{"scale": size}]
    for step, degrees in (("rotate_z", roll), ("rotate_x", tilt), ("rotate_y", turn)):
        if degrees:
            steps.append({step: degrees})
    return {"shape": shape, "material": material, "transform": steps + [{"translate": place}]}


def ball(material, radius, place):
    """A ball, or an ellipsoid if there are three radii."""
    return item("sphere", material, radius, place)


def can(material, radius, height, place):
    """An upright cylinder that stands on a place."""
    return item("cylinder", material, [radius, height / 2, radius], add(place, (0, height / 2, 0)))


def stick(material, radius, start, end, shape="cylinder"):
    """A thin cylinder or ellipsoid from one place to another."""
    x, y, z = (b - a for a, b in zip(start, end))
    return item(shape, material, [radius, math.hypot(x, y, z) / 2, radius],
                [(a + b) / 2 for a, b in zip(start, end)],
                tilt=math.degrees(math.atan2(math.hypot(x, z), y)),
                turn=math.degrees(math.atan2(x, z)))


def panel(material, width, height, place, **angles):
    """A rectangle around a place. It faces +z, unless it is turned."""
    return item("quad", material, [width / 2, height / 2, 1], place, **angles)


def house(floor, turn):
    """A cottage whose door faces +z, unless it is turned."""

    def at(x, y, z):
        return add(floor, turned((x, y, z), turn))

    whole, side_wall = HIGH + RISE + SUNK, HIGH + SUNK
    parts = [
        panel("gable", 2 * WIDE, whole, at(0, whole / 2 - SUNK, DEEP), turn=turn),
        panel("gable", 2 * WIDE, whole, at(0, whole / 2 - SUNK, -DEEP), turn=turn),
        panel("wall", 2 * DEEP, side_wall, at(WIDE, side_wall / 2 - SUNK, 0), turn=turn + 90),
        panel("wall", 2 * DEEP, side_wall, at(-WIDE, side_wall / 2 - SUNK, 0), turn=turn - 90),
        panel("door", 0.086, 0.148, at(0, 0.074, DEEP + 0.004), turn=turn),
        panel("window", 0.07, 0.078, at(-0.117, 0.133, DEEP + 0.004), turn=turn),
        panel("window", 0.07, 0.078, at(0.117, 0.133, DEEP + 0.004), turn=turn),
        can("brick", 0.032, 0.2, at(0.095, HIGH + 0.05, -0.04)),
        can("snow", 0.037, 0.024, at(0.095, HIGH + 0.24, -0.04)),
    ]

    # The roof is a layer of snow that sticks out a little beyond the walls.
    thick, out = 0.026, 0.042
    angle = math.atan2(RISE, WIDE)
    pitch = math.degrees(angle)
    length, depth = math.hypot(RISE, WIDE) + out, 2 * (DEEP + out)

    def on_roof(side, down, up, z):
        """A place on the right or left half, some way down from the ridge and up from the
        roof."""
        return at(side * (down * math.cos(angle) + up * math.sin(angle)),
                  HIGH + RISE - down * math.sin(angle) + up * math.cos(angle), z)

    for side in (1, -1):
        parts += [
            # The top, and the edges along the eaves, the front and the back.
            panel("snow", depth, length, on_roof(side, length / 2, thick, 0),
                  tilt=pitch - 90, turn=turn + 90 * side),
            panel("snow", depth, thick, on_roof(side, length, thick / 2, 0),
                  tilt=pitch, turn=turn + 90 * side),
            panel("snow", length, thick, on_roof(side, length / 2, thick / 2, depth / 2),
                  roll=-side * pitch, turn=turn),
            panel("snow", length, thick, on_roof(side, length / 2, thick / 2, -depth / 2),
                  roll=-side * pitch, turn=turn),
        ]
    ridge, end = HIGH + RISE + 0.015, depth / 2 + 0.003
    parts.append(stick("snow", 0.024, at(0, ridge, -end), at(0, ridge, end)))
    return parts


def snowman(foot, turn):
    """A snowman that looks along +z, unless it is turned."""

    def at(x, y, z):
        return add(foot, turned((x, y, z), turn))

    parts = [
        ball("snow", 0.162, at(0, 0.138, 0)),
        ball("snow", 0.116, at(0, 0.356, 0)),
        ball("snow", 0.084, at(0, 0.518, 0)),
        can("scarf", 0.088, 0.032, at(0, 0.429, 0)),
        stick("scarf", 0.021, at(0.052, 0.437, 0.081), at(0.071, 0.314, 0.119)),
        can("black", 0.095, 0.013, at(0, 0.575, 0)),
        can("black", 0.063, 0.1, at(0, 0.581, 0)),
        can("scarf", 0.0645, 0.019, at(0, 0.591, 0)),
        stick("carrot", 0.0145, at(0, 0.518, 0.066), at(0, 0.51, 0.166), "sphere"),
        stick("bark", 0.0085, at(0.095, 0.38, 0.019), at(0.215, 0.42, 0.055)),
        stick("bark", 0.0085, at(-0.095, 0.38, 0.019), at(-0.228, 0.446, 0.057)),
    ]
    # Eyes and buttons.
    for x, y, z in ((-0.03, 0.539, 0.076), (0.03, 0.539, 0.076),
                    (0, 0.408, 0.103), (0, 0.366, 0.115), (0, 0.318, 0.11)):
        parts.append(ball("black", 0.0115, at(x, y, z)))
    return parts


def tree(foot, size):
    """A fir: four flat balls, each smaller than the one below it, with snow on them."""
    parts = [can("bark", 0.022 * size, 0.14 * size, foot)]
    for i in range(4):
        radius, y = size * (0.175 - 0.037 * i), size * (0.17 + 0.115 * i)
        parts.append(ball("fir", [radius, 0.095 * size, radius], add(foot, (0, y, 0))))
        parts.append(ball("snow", [0.86 * radius, 0.085 * size, 0.86 * radius],
                          add(foot, (0, y + 0.022 * size, 0))))
    return parts


def snowfall(count):
    """Flakes in the air of the globe, each as far as it can be from the others."""
    rng = random.Random(1)
    places = []
    while len(places) < count:
        choices = []
        while len(choices) < 12:
            x, y, z = (rng.uniform(-0.7, 0.7) for _ in range(3))
            # In the globe, above the house, not in front of the lamp and not near the light.
            if (math.hypot(x, y, z) < 0.7 and y > 0.4 * x and math.hypot(x, y - 0.09) > 0.2 and
                    math.dist((x, y, z), (0, 0.5, 0.5)) > 0.25):
                choices.append((x, y, z))
        places.append(max(choices, key=lambda one: min(
            (math.dist(one, other) for other in places), default=0)))
    return [ball("snow", rng.uniform(0.009, 0.016), in_globe(*place)) for place in places]


def lantern(x, z, height):
    return [can("wood", 0.29, 0.03, (x, 0, z)),
            can("shade", 0.27, height, (x, 0.02, z)),
            can("wood", 0.285, 0.035, (x, height + 0.01, z))]


def make_scene():
    def on_snow(x, z):
        """A place a little under the snow in the globe."""
        return in_globe(x, 0.24 * math.sqrt(1 - (x * x + z * z) / 0.77 ** 2) - 0.63, z)

    objects = [
        panel("floor", 12, 12, (0, 0, 0.5), tilt=-90),
        panel("room", 12, 4.8, (0, 2.4, -2.9)),
        panel("room", 12, 4.8, (-3.6, 2.4, 0.5), turn=90),
        panel("room", 12, 4.8, (3.6, 2.4, 0.5), turn=-90),
        can("wood", 1.12, 0.16, (0, 0, 0)),
        can("wood", 0.97, 0.26, (0, 0.16, 0)),
        ball("globe", 1, GLOBE),
        ball("snow", [0.77, 0.24, 0.77], in_globe(0, -0.62, 0)),
        can("black", 0.045, 0.035, in_globe(0, -0.395, 0)),
        can("black", 0.016, 0.37, in_globe(0, -0.39, 0)),
        ball("lamp", 0.135, in_globe(0, 0.09, 0)),
    ]
    objects += house(add(on_snow(0.345, -0.06), (0, -0.015, 0)), -28)
    objects += snowman(on_snow(-0.36, 0.16), 18)
    for x, z, size in ((-0.27, -0.4, 1.25), (0.02, -0.52, 1), (-0.52, -0.22, 0.75)):
        objects += tree(on_snow(x, z), size)
    objects += snowfall(30)

    lights = [
        # In the globe, because little of the light outside gets through the glass.
        {"type": "point", "position": in_globe(0, 0.5, 0.5), "intensity": [1.4, 1.15, 0.82]},
        # High up on the left.
        {"type": "area", "intensity": [6, 7, 8],
         "transform": [{"scale": [0.6, 0.7, 1]}, {"rotate_x": 45}, {"rotate_y": 72},
                       {"translate": [-2.7, 3.9, -0.9]}]},
    ]
    for x, z, height in ((-1.78, 0.5, 0.95), (1.85, 0.2, 0.95), (-1.35, -1.55, 1.15),
                         (1.5, -1.65, 1.15), (-2, 2.6, 0.95), (2.1, 2.5, 0.95)):
        objects += lantern(x, z, height)
        lights.append({"type": "point", "position": [x, height / 2, z], "intensity": [8, 5.8, 3.4]})

    return {
        "version": 1,
        "camera": {"position": [0, 1.95, 6.3], "look_at": [0, 0.97, 0], "fov": 27.5},
        "background": [0.22, 0.3, 0.54],
        "textures": {
            "snowflakes": {"type": "image", "file": "textures/snowflakes-alpha.png",
                           "encoding": "linear"},
            "gable": {"type": "image", "file": "textures/gable-alpha.png", "encoding": "linear"},
            "wood": {"type": "image", "file": "textures/wood.png", "repeat": [2, 1]},
        },
        "materials": {
            "floor": {"color": [0.42, 0.4, 0.42], "diffuse": 1},
            "room": {"color": [0.3, 0.4, 0.66], "diffuse": 1},
            "wood": {"texture": "wood", "diffuse": 1},
            "shade": {"color": [0.04, 0.038, 0.036], "alpha_map": "snowflakes", "diffuse": 1},
            "globe": {"transparency": 1, "ior": 1.5},
            "lamp": {"color": [0.25, 0.21, 0.15], "diffuse": 1, "emission": [0.55, 0.41, 0.22]},
            "snow": {"color": [0.88, 0.9, 0.94], "diffuse": 1},
            "black": {"color": [0.03, 0.03, 0.033], "diffuse": 1},
            "scarf": {"color": [0.7, 0.06, 0.06], "diffuse": 1},
            "carrot": {"color": [0.9, 0.35, 0.04], "diffuse": 1},
            "bark": {"color": [0.22, 0.12, 0.06], "diffuse": 1},
            "fir": {"color": [0.05, 0.22, 0.1], "diffuse": 1},
            "wall": {"color": [0.58, 0.24, 0.14], "diffuse": 1},
            "gable": {"color": [0.58, 0.24, 0.14], "alpha_map": "gable", "diffuse": 1},
            "brick": {"color": [0.4, 0.14, 0.1], "diffuse": 1},
            "door": {"color": [0.16, 0.08, 0.04], "diffuse": 1},
            "window": {"color": [0, 0, 0], "emission": [1.3, 0.85, 0.3]},
        },
        "lights": lights,
        "objects": objects,
    }


def on_one_line(value):
    """A value as JSON."""
    if isinstance(value, dict):
        return "{ %s }" % ", ".join('"%s": %s' % (key, on_one_line(part))
                                    for key, part in value.items())
    if isinstance(value, (list, tuple)):
        return "[%s]" % ", ".join(on_one_line(part) for part in value)
    if isinstance(value, str):
        return json.dumps(value)
    return "%g" % (round(value, 4) + 0.0)  # Adding 0 turns -0 into 0.


def write_scene(name, scene):
    """Write a scene file that has each texture, material, light and object on a line."""
    parts = []
    for key, value in scene.items():
        if key in ("textures", "materials"):
            lines = ['    "%s": %s' % (one, on_one_line(value[one])) for one in value]
            text = "{\n%s\n  }" % ",\n".join(lines)
        elif key in ("lights", "objects"):
            text = "[\n%s\n  ]" % ",\n".join("    " + on_one_line(one) for one in value)
        else:
            text = on_one_line(value)
        parts.append('  "%s": %s' % (key, text))
    (FOLDER.parent / name).write_bytes(("{\n%s\n}\n" % ",\n".join(parts)).encode())


# Images


def make_snowflakes():
    """Holes like snowflakes, all around a lantern. Black is a hole."""
    width, height = 768, 512
    flakes = [((column + 0.25 + 0.5 * row) * width / 4, (0.29 + 0.44 * row) * height,
               width * (0.092 + 0.012 * (column % 2)), math.radians(15 * ((column + row) % 3)))
              for column in range(4) for row in range(2)]
    dots = [((column + 0.5) * width / 8, share * height)
            for column in range(8) for share in (0.06, 0.94)]

    def off_flake(x, y, radius, turn):
        """How far a place is from the lines of a flake. It is given from the flake's middle."""
        # The six arms are alike, and so are the two sides of an arm.
        sixth = math.pi / 3
        angle = (math.atan2(y, x) - turn) % sixth
        angle = min(angle, sixth - angle)
        x, y = math.hypot(x, y) * math.cos(angle), math.hypot(x, y) * math.sin(angle)
        distance = math.hypot(x - min(x, radius), y)
        for start, length in ((0.38, 0.3), (0.62, 0.3), (0.84, 0.17)):
            # A branch leaves the arm at 60 degrees.
            past = x - start * radius
            along = min(max(0.5 * past + 0.866 * y, 0), length * radius)
            distance = min(distance, math.hypot(past - 0.5 * along, y - 0.866 * along))
        return distance

    def pixel_at(x, y):
        x, y = x + 0.5, y + 0.5
        edge = 10  # How many pixels it is to the nearest hole.
        for middle, level, radius, turn in flakes:
            across = (x - middle + width / 2) % width - width / 2
            if math.hypot(across, y - level) < 1.1 * radius:
                edge = min(edge, off_flake(across, y - level, radius, turn) - 5)
        for middle, level in dots:
            edge = min(edge, math.hypot(x - middle, y - level) - 9)
        return bytes([round(255 * smooth_step(0.5 + edge / 2))])

    write_png("snowflakes-alpha.png", width, height, pixel_at)


def make_gable():
    """The outline of the front of the house. Black is a hole."""
    size = 256
    whole = HIGH + RISE + SUNK

    def pixel_at(x, y):
        if y >= size - 2:  # In the ground. The top edge blends with the bottom one.
            return bytes([0])
        # How many pixels the place is below the roof.
        roof = RISE / whole * abs(2 * (x + 0.5) / size - 1)
        return bytes([round(255 * smooth_step(0.5 + (y + 0.5 - size * roof) / 2))])

    write_png("gable-alpha.png", size, size, pixel_at)


def make_wood():
    """Wood whose grain goes from left to right. Its left and right edges fit together."""
    width, height, spots = 512, 128, 16
    rng = random.Random(3)
    streaks = [[rng.gauss(0, 1) for _ in range(spots)] for _ in range(height)]
    dark, light = (118, 70, 40), (214, 148, 96)

    def pixel_at(x, y):
        u, v = x / width, y / height
        bend = sum(size * math.sin(2 * math.pi * (waves * u + start))
                   for size, waves, start in ((0.05, 1, 0.1), (0.03, 2, 0.6), (0.012, 5, 0.3)))
        ring = 9 * (v + bend) + 0.35 * math.sin(2 * math.pi * (2 * v + u))
        spot, share = divmod(u * spots, 1)
        here, there = streaks[y][int(spot)], streaks[y][(int(spot) + 1) % spots]
        tone = (0.55 + 0.15 * math.sin(2 * math.pi * ring) +
                0.1 * (here + (there - here) * share))
        tone = min(max(tone, 0), 1)
        return bytes(round(a + (b - a) * tone) for a, b in zip(dark, light))

    write_png("wood.png", width, height, pixel_at)


if __name__ == "__main__":
    make_snowflakes()
    make_gable()
    make_wood()
    write_scene("christmas.json", make_scene())
