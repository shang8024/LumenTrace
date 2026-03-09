"""Render the scene files with Blender, as the pictures that tests/test_reference.cpp
compares this program's pictures with.

    blender -b --factory-startup -P tools/blender_reference.py [-- NAME ...]

With no name, every scene in scenes/ is rendered to tests/reference/NAME.png. A name can
also be the path of a scene file. After the names, --samples N and --output FOLDER change
the samples in a pixel and where the pictures go.

Blender's renderer, Cycles, follows light as it really travels, as this program's path
integrator does. So the scenes for that integrator, which are in PATH_TRACED, have the same
materials and lamps in Cycles. Cycles knows Phong's highlight too, but has no node for it, so
a small shader asks for it (see PHONG_SHADER).

The other scenes are for the whitted integrator. Its lighting is simpler, and Cycles does not
have it. So each part of it is put together from the parts Cycles has:

  ambient light      an Emission shader
  diffuse light      a Diffuse BSDF, under lamps that are as strong at any distance
  the highlight      glossy Toon BSDFs that add up to cos(angle) ** shininess
  mirrors and glass  a Glossy and a Glass BSDF without roughness, and absorption in the glass
  holes              a Transparent BSDF
  an area light      an area lamp without its falloff and its cosine, and a panel to see

Nothing here comes from the C++ code. The scene file is read as docs/scene-files.md
describes it.
"""

import argparse
import json
import math
import sys
from pathlib import Path

import bpy
import numpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parent.parent

# tests/test_reference.cpp renders with the same size and depth.
SIZE = 240, 160
MAX_DEPTH = 10
SAMPLES = 1024

# The scenes for the path integrator, and the sizes of their pictures. Light that comes by
# way of other surfaces is noisy, so it takes more samples.
PATH_TRACED = {"christmas": (240, 160), "cornell": (200, 200), "highlights": (240, 160)}
PATH_TRACED_SAMPLES = 4096

# Lamp energy that makes a white Diffuse BSDF facing the lamp exactly as bright as the
# lamp's intensity. Measured with Blender 5.3 on a white board.
POINT_LAMP_ENERGY = 4.0 * math.pi ** 2
AREA_LAMP_ENERGY = math.pi ** 2

# Columns of faces around a sphere or a cylinder. A sphere has half as many rows.
COLUMNS = 256


def rgba(color):
    return (*color, 1.0)


def add_node(tree, kind, inputs=(), **properties):
    """A new node. An input is a number, a colour, a vector or another node's output."""
    node = tree.nodes.new("ShaderNode" + kind)
    for name, value in properties.items():
        setattr(node, name, value)
    named = inputs.items() if isinstance(inputs, dict) else enumerate(inputs)
    for key, value in named:
        if isinstance(value, bpy.types.NodeSocket):
            tree.links.new(value, node.inputs[key])
        elif value is not None:
            node.inputs[key].default_value = value
    return node


def add_shaders(tree, shaders):
    """The sum of the shaders, or None if there are none."""
    total = None
    for shader in shaders:
        total = shader if total is None else add_node(tree, "AddShader", [total, shader]).outputs[0]
    return total


def mix_shaders(tree, share, first, second):
    """(1 - share) of the first shader and share of the second. None is black."""
    return add_node(tree, "MixShader", [share, first, second]).outputs[0]


def seen_by_eye(tree):
    """1 for a ray from the camera, straight or by way of mirrors and glass, and 0 for others.

    A surface that is black to all other rays takes no light from its neighbours, as in this
    program, where only lamps light a surface.
    """
    path = tree.nodes.new("ShaderNodeLightPath")
    return add_node(tree, "Math", [path.outputs["Is Camera Ray"], path.outputs["Is Singular Ray"]],
                    operation="MAXIMUM").outputs[0]


def seen_from_behind(tree):
    """1 for a ray that meets the back of a surface, and 0 for others."""
    return tree.nodes.new("ShaderNodeNewGeometry").outputs["Backfacing"]


# Scene files


def transform_matrix(steps):
    """The matrix of the steps of a transform, which apply in the order they are written."""
    total = Matrix.Identity(4)
    for step in steps:
        (key, value), = step.items()
        if key == "translate":
            matrix = Matrix.Translation(value)
        elif key == "scale":
            factors = [value] * 3 if isinstance(value, (int, float)) else value
            matrix = Matrix.Diagonal((*factors, 1.0))
        elif key in ("rotate_x", "rotate_y", "rotate_z"):
            matrix = Matrix.Rotation(math.radians(value), 4, key[-1].upper())
        elif key == "axes":
            matrix = Matrix(value).transposed().to_4x4()  # Its columns are where the axes go.
        else:
            raise ValueError("unknown transform step '%s'" % key)
        total = matrix @ total
    return total


# Shapes. A face is a list of corners, and a corner is (point, uv, normal), in object space.


def around(turn):
    """Where the unit circle around the y axis is after a share of a turn, as (x, z)."""
    angle = (turn - 0.5) * 2.0 * math.pi
    return math.sin(angle), math.cos(angle)


def quad_faces():
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    return [[((x, y, 0.0), ((x + 1) / 2, (y + 1) / 2), (0.0, 0.0, 1.0)) for x, y in corners]]


def sphere_faces(columns=COLUMNS, rows=COLUMNS // 2):
    def corner(column, row):
        x, z = around(column % columns / columns)
        latitude = (row / rows - 0.5) * math.pi
        point = (math.cos(latitude) * x, math.sin(latitude), math.cos(latitude) * z)
        return point, (column / columns, row / rows), point

    faces = []
    for row in range(rows):
        for column in range(columns):
            if row == 0:  # A triangle with a corner at the pole.
                faces.append([corner(column + 0.5, 0), corner(column + 1, 1), corner(column, 1)])
            elif row == rows - 1:
                faces.append([corner(column, row), corner(column + 1, row),
                              corner(column + 0.5, rows)])
            else:
                faces.append([corner(column, row), corner(column + 1, row),
                              corner(column + 1, row + 1), corner(column, row + 1)])
    return faces


def cylinder_faces(columns=COLUMNS):
    def on_wall(column, y):
        x, z = around(column % columns / columns)
        return (x, y, z), (column / columns, (y + 1) / 2), (x, 0.0, z)

    def on_cap(column, y, radius=1.0):
        x, z = around(column % columns / columns)
        x, z = radius * x, radius * z
        return (x, y, z), ((x + 1) / 2, (1 - y * z) / 2), (0.0, y, 0.0)

    faces = []
    for column in range(columns):
        faces.append([on_wall(column, -1), on_wall(column + 1, -1), on_wall(column + 1, 1),
                      on_wall(column, 1)])
        faces.append([on_cap(0, 1, 0.0), on_cap(column, 1), on_cap(column + 1, 1)])
        faces.append([on_cap(0, -1, 0.0), on_cap(column + 1, -1), on_cap(column, -1)])
    return faces


SHAPES = {"quad": quad_faces, "sphere": sphere_faces, "cylinder": cylinder_faces}


def add_shape(scene, name, shape, matrix, material):
    """An object with the faces of a shape, moved to the world by the matrix."""
    normal_matrix = matrix.to_3x3().inverted().transposed()
    faces = []
    for face in SHAPES[shape]():
        moved = [(matrix @ Vector(point), uv, (normal_matrix @ Vector(normal)).normalized())
                 for point, uv, normal in face]
        # A transform that mirrors turns the faces inside out.
        faces.append(moved if matrix.determinant() > 0 else moved[::-1])

    corners = [corner for face in faces for corner in face]
    ends = numpy.cumsum([len(face) for face in faces]).tolist()
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([corner[0] for corner in corners], [],
                     [range(end - len(face), end) for face, end in zip(faces, ends)])
    mesh.uv_layers.new(name="uv").data.foreach_set(
        "uv", [number for corner in corners for number in corner[1]])
    mesh.polygons.foreach_set("use_smooth", [True] * len(faces))
    mesh.normals_split_custom_set([corner[2] for corner in corners])
    mesh.materials.append(material)

    obj = bpy.data.objects.new(name, mesh)
    obj.shadow_terminator_geometry_offset = 0.0  # The faces are small enough as they are.
    scene.collection.objects.link(obj)
    return obj


# Textures


def srgb_to_linear(encoded):
    return numpy.where(encoded <= 0.04045, encoded / 12.92, ((encoded + 0.055) / 1.055) ** 2.4)


IMAGES = {}  # The images of the scene that is being put together, by file and encoding.


def linear_image(path, encoding):
    """The image of a PNG file as linear values, so that Cycles blends between pixels the
    way this program does: after the sRGB curve is undone, not before."""
    key = (str(path), encoding)
    if key not in IMAGES:
        source = bpy.data.images.load(str(path))
        source.colorspace_settings.name = "Non-Color"  # Its pixels are the file's own values.
        width, height = source.size
        if source.channels != 4:
            raise ValueError("%s: expected Blender to read 4 channels" % path)
        pixels = numpy.empty(width * height * 4, dtype=numpy.float32)
        source.pixels.foreach_get(pixels)
        pixels = pixels.reshape(height, width, 4)
        if encoding == "srgb":
            pixels[..., :3] = srgb_to_linear(pixels[..., :3])
        elif encoding != "linear":
            raise ValueError("unknown encoding '%s'" % encoding)
        pixels[..., :3] *= pixels[..., 3:]  # Transparent parts are blended with black.
        pixels[..., 3] = 1.0

        image = bpy.data.images.new(path.name + " " + encoding, width, height, alpha=False,
                                    float_buffer=True, is_data=True)
        image.pixels.foreach_set(pixels.ravel())
        bpy.data.images.remove(source)
        IMAGES[key] = image
    return IMAGES[key]


def texture_color(tree, texture, uv, folder):
    """The colour of a texture at a place of the surface, as a node's output."""
    if texture["type"] == "checkerboard":
        first, second = texture["colors"]
        columns, rows = texture["squares"]
        place = add_node(tree, "VectorMath", [uv, (columns, rows, 0.0)], operation="MULTIPLY")
        # Cycles gives Color2 to the square in the lower left corner.
        return add_node(tree, "TexChecker", {"Vector": place.outputs[0], "Color1": rgba(second),
                                             "Color2": rgba(first), "Scale": 1.0}).outputs["Color"]
    if texture["type"] != "image":
        raise ValueError("unknown texture '%s'" % texture["type"])
    across, up = texture.get("repeat", [1, 1])
    place = add_node(tree, "VectorMath", [uv, (across, up, 1.0)], operation="MULTIPLY")
    node = add_node(tree, "TexImage", {"Vector": place.outputs[0]}, interpolation="Linear",
                    extension="REPEAT")
    node.image = linear_image(folder / texture["file"], texture.get("encoding", "srgb"))
    return node.outputs["Color"]


def times(tree, color, factor):
    """A colour socket times three numbers."""
    return add_node(tree, "VectorMath", [color, tuple(factor)], operation="MULTIPLY").outputs[0]


# Materials


def phong_lobes(shininess, pieces=16):
    """Glossy toon lobes that add up to cos(angle) ** shininess, as (size, smooth, weight).

    The angle is the one between a lamp and the mirror image of the view. A lobe of weight 1
    returns 1 up to the angle size, and falls to 0 along a straight line over the next
    smooth. So the lobes add up to straight pieces between points of the curve. Past the
    last point the curve is below a thousandth, and counts as 0.
    """
    quarter = math.pi / 2.0
    end = quarter
    if shininess > 0.0:
        end = min(quarter, math.acos(0.001 ** (1.0 / shininess)))
    angles = [end * piece / pieces for piece in range(pieces + 1)]
    heights = [max(0.0, math.cos(angle)) ** shininess for angle in angles]
    if end < quarter:
        heights[-1] = 0.0

    lobes = [(angles[piece], angles[piece + 1] - angles[piece], heights[piece] - heights[piece + 1])
             for piece in range(pieces)]
    lobes.append((end, 0.0, heights[-1]))  # What is left at a right angle, if shininess is 0.
    return [lobe for lobe in lobes if lobe[2] > 0.0]


# A highlight of the same shape that sends on a share of the light. Seen from straight above,
# it is the share of all the light that arrives.
PHONG_SHADER = """
#include "stdcycles.h"

shader phong(float Share = 1.0, float Shininess = 32.0, normal Normal = N,
             output closure color BSDF = 0)
{
    color white[8] = {1, 1, 1, 1, 1, 1, 1, 1};
    BSDF = Share * phong_ramp(Normal, Shininess, white);
}
"""


def add_material(name, material, textures, ambient_light, folder, path_traced):
    result = bpy.data.materials.new(name)
    result.use_nodes = True
    result.cycles.emission_sampling = "NONE"
    tree = result.node_tree
    tree.nodes.clear()

    uv = add_node(tree, "UVMap", uv_map="uv").outputs["UV"]

    def texture(key):
        return texture_color(tree, textures[material[key]], uv, folder) if key in material else None

    color = material.get("color", [1, 1, 1])
    filter_color = texture("texture")

    def surface_color(share):
        """The surface colour times a share or three, as an input for a node."""
        if isinstance(share, (int, float)):
            share = [share] * 3
        scaled = [channel * factor for channel, factor in zip(color, share)]
        return times(tree, filter_color, scaled) if filter_color else rgba(scaled)

    normal = None
    if "normal_map" in material:
        normal = add_node(tree, "NormalMap", {"Strength": 1.0, "Color": texture("normal_map")},
                          space="TANGENT", uv_map="uv").outputs["Normal"]

    # What the surface does with the light of the lamps and the ambient light. A path-traced
    # scene has no ambient light, and light from anything counts there as a lamp's does.
    ambient = 0.0 if path_traced else material.get("ambient", 1.0)
    diffuse = material.get("diffuse", 0.0)
    specular = material.get("specular", 0.0)
    shininess = material.get("shininess", 32.0)
    local = []
    if ambient > 0.0:
        local.append(add_node(tree, "Emission", {
            "Color": surface_color([ambient * light for light in ambient_light]),
            "Strength": 1.0}).outputs[0])
    if diffuse > 0.0:
        local.append(add_node(tree, "BsdfDiffuse", {"Color": surface_color(diffuse),
                                                    "Normal": normal}).outputs[0])
    if specular > 0.0 and path_traced:
        bpy.context.scene.cycles.shading_system = True  # Cycles then runs shaders like this one.
        script = bpy.data.texts.new("phong")
        script.write(PHONG_SHADER)
        local.append(add_node(tree, "Script", {
            "Share": 2.0 * specular / (shininess + 2.0), "Shininess": shininess,
            "Normal": normal}, script=script).outputs[0])
    elif specular > 0.0:
        for size, smooth, weight in phong_lobes(shininess):
            # Cycles divides a lobe by the solid angle it covers.
            weight *= specular * 2.0 * (1.0 - math.cos(min(size + smooth, math.pi / 2.0)))
            local.append(add_node(tree, "BsdfToon", {
                "Color": rgba([weight] * 3), "Size": size / (math.pi / 2.0),
                "Smooth": smooth / (math.pi / 2.0), "Normal": normal},
                component="GLOSSY").outputs[0])
    surface = add_shaders(tree, local)

    # The share that is a mirror, and the share that is glass.
    mirror = material.get("reflectivity", 0.0)
    glass = material.get("transparency", 0.0)
    if mirror + glass > 0.0:
        sharp = {"Color": rgba([1, 1, 1]), "Roughness": 0.0, "Normal": normal}
        shiny = None
        if mirror > 0.0:
            shiny = add_node(tree, "BsdfGlossy", sharp, distribution="GGX").outputs[0]
        if glass > 0.0:
            clear = add_node(tree, "BsdfGlass", {**sharp, "IOR": material.get("ior", 1.5)},
                             distribution="GGX").outputs[0]
            shiny = mix_shaders(tree, glass / (mirror + glass), shiny, clear) if shiny else clear
        surface = mix_shaders(tree, mirror + glass, surface, shiny)

    emission = material.get("emission", [0, 0, 0])
    if max(emission) > 0.0:
        if not path_traced:
            raise ValueError("emission is supported in a path-traced scene only")
        result.cycles.emission_sampling = "FRONT"
        emitted, strength = split_intensity(emission)
        glow = add_node(tree, "Emission", {
            "Color": times(tree, filter_color, emitted) if filter_color else rgba(emitted),
            "Strength": strength}).outputs[0]
        glow = mix_shaders(tree, seen_from_behind(tree), glow, None)
        surface = add_shaders(tree, [surface, glow] if surface else [glow])

    if not path_traced:
        surface = mix_shaders(tree, seen_by_eye(tree), None, surface)
    if "alpha_map" in material:
        red = add_node(tree, "SeparateColor", [texture("alpha_map")]).outputs["Red"]
        see_through = add_node(tree, "BsdfTransparent", {"Color": rgba([1, 1, 1])}).outputs[0]
        surface = mix_shaders(tree, red, see_through, surface)

    output = add_node(tree, "OutputMaterial", {"Surface": surface})
    if glass > 0.0 and min(color) < 1.0:
        # After one unit of glass the colour is left of white light: exp(-density) = colour.
        densities = [-math.log(max(channel, 1e-6)) for channel in color]
        most = max(densities)
        tree.links.new(add_node(tree, "VolumeAbsorption", {
            "Color": rgba([1.0 - density / most for density in densities]),
            "Density": most}).outputs[0], output.inputs["Volume"])
    return result


# Lights


def split_intensity(intensity):
    """A colour with channels up to 1, and how many times as bright the light is."""
    strength = max(intensity) or 1.0  # A light that is black stays black.
    return [channel / strength for channel in intensity], strength


def keep_strength(lamp, per_cosine=False):
    """Give a lamp the same strength at every distance, as in the classic Phong model.

    With per_cosine, an area lamp also sends as much to the side as straight ahead.
    """
    lamp.use_nodes = True
    tree = lamp.node_tree
    strength = add_node(tree, "LightFalloff", {"Strength": 1.0}).outputs["Constant"]
    if per_cosine:
        geometry = tree.nodes.new("ShaderNodeNewGeometry")
        cosine = add_node(tree, "VectorMath", [geometry.outputs["Normal"],
                                               geometry.outputs["Incoming"]],
                          operation="DOT_PRODUCT").outputs["Value"]
        cosine = add_node(tree, "Math", [cosine], operation="ABSOLUTE").outputs[0]
        strength = add_node(tree, "Math", [strength, cosine], operation="DIVIDE").outputs[0]
    emission = next(node for node in tree.nodes if node.bl_idname == "ShaderNodeEmission")
    tree.links.new(strength, emission.inputs["Strength"])


def add_point_light(scene, name, light, path_traced):
    color, strength = split_intensity(light.get("intensity", [1, 1, 1]))
    lamp = bpy.data.lights.new(name, "POINT")
    lamp.shadow_soft_size = 0.0
    lamp.use_soft_falloff = False
    lamp.color = color
    if path_traced:
        # The intensity is the power for each unit of solid angle, and energy is all of it.
        lamp.energy = strength * 4.0 * math.pi
    else:
        lamp.energy = strength * POINT_LAMP_ENERGY
        keep_strength(lamp)

    obj = bpy.data.objects.new(name, lamp)
    obj.location = light["position"]
    scene.collection.objects.link(obj)


def add_area_light(scene, name, light):
    """A panel that shines from its front: a lamp for what it lights, and a square that
    the camera and mirrors see. Cycles shows neither of them the lamp itself."""
    if "texture" in light:
        raise ValueError("an area light with a texture is not supported")
    color, strength = split_intensity(light.get("intensity", [1, 1, 1]))
    matrix = transform_matrix(light.get("transform", []))
    right = matrix.to_3x3() @ Vector((1, 0, 0))
    up = matrix.to_3x3() @ Vector((0, 1, 0))
    front = (matrix.to_3x3().inverted().transposed() @ Vector((0, 0, 1))).normalized()
    if abs(right.normalized().dot(up.normalized())) > 1e-6:
        raise ValueError("an area light must be a rectangle")

    lamp = bpy.data.lights.new(name, "AREA")
    lamp.shape = "RECTANGLE"
    lamp.size = 2.0 * right.length
    lamp.size_y = 2.0 * up.length
    lamp.color = color
    lamp.energy = strength * AREA_LAMP_ENERGY
    lamp.cycles.use_multiple_importance_sampling = False  # Mirrors see the square instead.
    keep_strength(lamp, per_cosine=True)

    # A Blender area lamp shines along its own -z. It is just in front of the square.
    axes = Matrix((right.normalized(), (-front).cross(right.normalized()), -front)).transposed()
    obj = bpy.data.objects.new(name, lamp)
    obj.matrix_world = Matrix.Translation(matrix.translation + 1e-4 * front) @ axes.to_4x4()
    scene.collection.objects.link(obj)

    material = bpy.data.materials.new(name)
    material.use_nodes = True
    material.cycles.emission_sampling = "NONE"
    tree = material.node_tree
    tree.nodes.clear()
    glow = add_node(tree, "Emission", {"Color": rgba(color), "Strength": strength}).outputs[0]
    glow = mix_shaders(tree, seen_from_behind(tree), glow, None)
    surface = mix_shaders(tree, seen_by_eye(tree), None, glow)
    add_node(tree, "OutputMaterial", {"Surface": surface})
    add_shape(scene, name + " panel", "quad", matrix, material)


# The scene


def add_camera(scene, camera):
    position = Vector(camera["position"])
    forward = (Vector(camera["look_at"]) - position).normalized()
    right = forward.cross(Vector(camera.get("up", [0, 1, 0]))).normalized()

    data = bpy.data.cameras.new("camera")
    data.sensor_fit = "VERTICAL"
    data.sensor_height = 24.0
    data.lens = 12.0 / math.tan(math.radians(camera["fov"]) / 2.0)
    data.clip_start = 1e-4
    data.clip_end = 1e6
    lens_radius = camera.get("lens_radius", 0.0)
    if lens_radius > 0.0:
        data.dof.use_dof = True
        data.dof.focus_distance = camera.get(
            "focus_distance", (Vector(camera["look_at"]) - position).length)
        # Blender takes one unit for a metre, and the lens in millimetres.
        data.dof.aperture_fstop = data.lens / 1000.0 / (2.0 * lens_radius)
        data.dof.aperture_blades = 0
        data.dof.aperture_ratio = 1.0

    # A Blender camera looks along its own -z, with +x on the right and +y up.
    obj = bpy.data.objects.new("camera", data)
    obj.matrix_world = (Matrix.Translation(position) @
                        Matrix((right, right.cross(forward), -forward)).transposed().to_4x4())
    scene.collection.objects.link(obj)
    scene.camera = obj


def set_up_render(scene, size, samples, path_traced):
    scene.render.engine = "CYCLES"
    scene.render.resolution_x, scene.render.resolution_y = size
    scene.render.resolution_percentage = 100
    scene.render.dither_intensity = 0.0
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.color_depth = "8"
    scene.render.image_settings.compression = 100
    scene.display_settings.display_device = "sRGB"
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.0
    scene.view_settings.gamma = 1.0

    cycles = scene.cycles
    cycles.device = "CPU"
    cycles.samples = samples
    cycles.seed = 0
    cycles.use_adaptive_sampling = False
    cycles.use_denoising = False
    cycles.pixel_filter_type = "BOX"  # A pixel is the mean of what is inside it.
    cycles.filter_width = 1.0
    # With no bounces Cycles shows what the lamps light directly. The path integrator counts
    # that as one.
    bounces = MAX_DEPTH - 1 if path_traced else MAX_DEPTH
    cycles.max_bounces = bounces
    cycles.glossy_bounces = bounces
    cycles.transmission_bounces = bounces
    cycles.diffuse_bounces = bounces if path_traced else 0
    cycles.volume_bounces = 0
    cycles.transparent_max_bounces = 64
    cycles.sample_clamp_direct = 0.0
    cycles.sample_clamp_indirect = 0.0
    cycles.light_sampling_threshold = 0.0
    cycles.use_light_tree = path_traced  # It expects lamps to fade with distance.
    cycles.blur_glossy = 0.0
    cycles.caustics_reflective = path_traced
    cycles.caustics_refractive = path_traced


def keep_only_picture(path):
    """Take everything but the picture out of a PNG file. Blender also writes a colour
    profile, and when and how long it rendered, which would change the file every time."""
    data = path.read_bytes()
    kept, position = data[:8], 8
    while position < len(data):
        chunk = data[position:position + 12 + int.from_bytes(data[position:position + 4], "big")]
        if chunk[4:8] in (b"IHDR", b"sRGB", b"IDAT", b"IEND"):
            kept += chunk
        position += len(chunk)
    path.write_bytes(kept)


def render_scene(path, output, samples=None):
    path_traced = path.stem in PATH_TRACED
    size = PATH_TRACED.get(path.stem, SIZE)
    samples = samples or (PATH_TRACED_SAMPLES if path_traced else SAMPLES)
    with open(path, encoding="utf-8") as file:
        description = json.load(file)
    if description["version"] != 1:
        raise ValueError("expected version 1")

    bpy.ops.wm.read_factory_settings(use_empty=True)
    IMAGES.clear()
    scene = bpy.context.scene
    set_up_render(scene, size, samples, path_traced)
    add_camera(scene, description["camera"])

    world = bpy.data.worlds.new("world")
    world.use_nodes = True
    background = world.node_tree.nodes["Background"]
    background.inputs["Color"].default_value = rgba(description.get("background", [0, 0, 0]))
    if not path_traced:
        world.node_tree.links.new(seen_by_eye(world.node_tree), background.inputs["Strength"])
    scene.world = world

    textures = description.get("textures", {})
    ambient_light = description.get("ambient_light", [1, 1, 1])
    materials = {
        name: add_material(name, material, textures, ambient_light, path.parent, path_traced)
        for name, material in description.get("materials", {}).items()}

    for index, light in enumerate(description.get("lights", [])):
        name = "light %d" % index
        if light["type"] == "point":
            add_point_light(scene, name, light, path_traced)
        elif light["type"] == "area" and path_traced:
            # A black square whose front gives off light.
            glow = {"emission": light.get("intensity", [1, 1, 1])}
            if "texture" in light:
                glow["texture"] = light["texture"]
            add_shape(scene, name, "quad", transform_matrix(light.get("transform", [])),
                      add_material(name, glow, textures, ambient_light, path.parent, path_traced))
        elif light["type"] == "area":
            add_area_light(scene, name, light)
        else:
            raise ValueError("unknown light '%s'" % light["type"])

    for index, item in enumerate(description["objects"]):
        add_shape(scene, "%s %d" % (item["shape"], index), item["shape"],
                  transform_matrix(item.get("transform", [])), materials[item["material"]])

    scene.render.filepath = str(output)
    bpy.ops.render.render(write_still=True)
    keep_only_picture(output)


def main():
    parser = argparse.ArgumentParser(prog="blender_reference.py")
    parser.add_argument("names", nargs="*", help="scenes to render, such as glass")
    parser.add_argument("--samples", type=int)
    parser.add_argument("--output", type=Path, default=ROOT / "tests" / "reference")
    options = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])

    names = options.names or sorted(path.stem for path in (ROOT / "scenes").glob("*.json"))
    for name in names:
        path = Path(name) if name.endswith(".json") else ROOT / "scenes" / (name + ".json")
        render_scene(path, options.output / (path.stem + ".png"), options.samples)


if __name__ == "__main__":
    main()
