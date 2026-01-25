"""Make the normal maps and the alpha map of scenes/maps.json.

    python tools/make_maps.py

The images go to scenes/textures. The script needs nothing but Python.
"""

import math
import pathlib
import random
import struct
import zlib

FOLDER = pathlib.Path(__file__).resolve().parent.parent / 'scenes' / 'textures'


def write_png(name, width, height, pixel_at):
    """Write an image. pixel_at(x, y) gives the bytes of a pixel: one for grey, or three
    for a colour. y is 0 at the top."""
    rows = [b''.join(pixel_at(x, y) for x in range(width)) for y in range(height)]

    # A row starts with 2 if its bytes are the differences from the row above it.
    data = bytearray()
    for above, row in zip([bytes(len(rows[0]))] + rows, rows):
        data.append(2)
        data += bytes((new - old) % 256 for new, old in zip(row, above))

    def chunk(kind, content):
        return (struct.pack('>I', len(content)) + kind + content +
                struct.pack('>I', zlib.crc32(kind + content)))

    color_type = 2 if len(rows[0]) == 3 * width else 0
    header = struct.pack('>IIBBBBB', width, height, 8, color_type, 0, 0, 0)
    (FOLDER / name).write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) +
                                chunk(b'IDAT', zlib.compress(data, 9)) + chunk(b'IEND', b''))


def write_ball_png(name, pixel_at):
    """Write an image that goes around a ball. pixel_at(longitude, latitude) gives the
    bytes of a pixel."""
    width, height = 1024, 512
    write_png(name, width, height,
              lambda x, y: pixel_at(2.0 * math.pi * ((x + 0.5) / width - 0.5),
                                    math.pi * (0.5 - (y + 0.5) / height)))


def normal_pixel(right, up):
    """The colour of a normal that goes this far to the right and up for each step out of
    the surface."""
    length = math.sqrt(right * right + up * up + 1.0)
    return bytes(round(255 * (0.5 + 0.5 * part / length)) for part in (right, up, 1.0))


def smooth_step(value):
    """Go smoothly from 0 at 0 to 1 at 1."""
    value = min(max(value, 0.0), 1.0)
    return value * value * (3.0 - 2.0 * value)


class Spots:
    """Places all over a ball, in rows around it. Every other row is shifted. shake is how
    far from its place in the row a spot can be, as a share of the way to the next one."""

    def __init__(self, rows, shake=0.0):
        rng = random.Random(2)
        self.rows = []
        for row in range(rows):
            middle = math.pi * ((row + 0.5) / rows - 0.5)
            count = max(3, round(2 * rows * math.cos(middle)))
            spots = []
            for i in range(count):
                place = i + 0.5 * (row % 2) + rng.uniform(-shake, shake)
                longitude = 2.0 * math.pi * place / count
                latitude = middle + math.pi * rng.uniform(-shake, shake) / rows
                spots.append((math.sin(longitude) * math.cos(latitude), math.sin(latitude),
                              math.cos(longitude) * math.cos(latitude)))
            self.rows.append(spots)

    def nearest(self, longitude, latitude):
        """How far the nearest spot is to the east and to the north of a place."""
        east = (math.cos(longitude), 0.0, -math.sin(longitude))
        north = (-math.sin(latitude) * math.sin(longitude), math.cos(latitude),
                 -math.sin(latitude) * math.cos(longitude))

        # It is one of a few in the same row or in one of the rows next to it.
        row = int((latitude / math.pi + 0.5) * len(self.rows))
        offsets = []
        for spots in self.rows[max(row - 1, 0):row + 2]:
            middle = round(longitude / (2.0 * math.pi) * len(spots))
            for i in range(middle - 2, middle + 3):
                spot = spots[i % len(spots)]
                offsets.append([sum(a * b for a, b in zip(spot, way)) for way in (east, north)])
        return min(offsets, key=lambda offset: math.hypot(*offset))


def make_bricks():
    """Grooves where bricks.png has mortar."""
    size, brick_width, brick_height = 256, 64, 32
    rng = random.Random(1)
    grain = [[rng.uniform(-1.0, 1.0) for _ in range(size)] for _ in range(size)]

    def height(x, y):
        x, y = x % size, y % size
        shift = y // brick_height % 2 * brick_width // 2
        across = (x + shift) % brick_width + 0.5
        down = y % brick_height + 0.5
        edge = min(across, brick_width - across, down, brick_height - down)
        roughness = sum(grain[(y + i) % size][(x + j) % size]
                        for i in (-1, 0, 1) for j in (-1, 0, 1)) / 9.0
        return 3.2 * smooth_step((edge - 0.5) / 4.0) + 0.9 * roughness

    write_png('bricks-normal.png', size, size,
              lambda x, y: normal_pixel(0.5 * (height(x - 1, y) - height(x + 1, y)),
                                        0.5 * (height(x, y + 1) - height(x, y - 1))))


def make_dents():
    """Dents in a hammered ball. Each is a little bowl, so its normals lean to its middle."""
    spots = Spots(16, shake=0.25)

    def pixel_at(longitude, latitude):
        east, north = spots.nearest(longitude, latitude)
        return normal_pixel(2.6 * east, 2.6 * north)

    write_ball_png('dents-normal.png', pixel_at)


def make_lantern():
    """Holes like flowers with six petals, all over a ball but not near its poles."""
    spots = Spots(11)

    def pixel_at(longitude, latitude):
        east, north = spots.nearest(longitude, latitude)
        edge = 0.068 + 0.03 * math.cos(6.0 * math.atan2(north, east))
        outside = smooth_step(0.5 + (math.hypot(east, north) - edge) / 0.008)
        return bytes([255 if abs(latitude) > 1.25 else round(255 * outside)])

    write_ball_png('lantern-alpha.png', pixel_at)


if __name__ == '__main__':
    make_bricks()
    make_dents()
    make_lantern()
