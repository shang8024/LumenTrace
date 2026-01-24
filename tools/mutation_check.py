"""Check that the tests notice small bugs put into the code one at a time.

Each entry of MUTATIONS replaces one piece of source text with a wrong one.
The script copies the sources, applies one replacement, builds and runs
ctest. A mutation is "killed" when a test fails. One that survives marks a
gap in the tests.

    python tools/mutation_check.py
    python tools/mutation_check.py --only camera
    python tools/mutation_check.py -- -G Ninja -DCMAKE_BUILD_TYPE=Release

Arguments after "--" go to the CMake configure step. Add mutations for new
code to MUTATIONS when the code is written.
"""

import argparse
import pathlib
import shutil
import subprocess
import sys

REPO = pathlib.Path(__file__).resolve().parent.parent

CAMERA = 'src/scene/camera.cpp'
RENDERER = 'src/render/renderer.cpp'
PARALLEL = 'src/render/parallel.cpp'
INTEGRATOR = 'src/render/integrator.cpp'
SHADING = 'src/render/shading.cpp'
SHAPE = 'src/geometry/shape.cpp'
SPHERE = 'src/geometry/sphere.cpp'
QUAD = 'src/geometry/quad.cpp'
CYLINDER = 'src/geometry/cylinder.cpp'
TRANSFORM = 'src/math/transform.cpp'
SCENE = 'src/scene/scene.cpp'
IMAGE = 'src/image/image.cpp'
SRGB = 'src/image/srgb.cpp'
PPM = 'src/io/ppm.cpp'
PNG = 'src/io/png.cpp'
FILES = 'src/io/files.cpp'
IMAGE_FILE = 'src/io/image_file.cpp'
SCENE_FILE = 'src/io/scene_file.cpp'
CLI = 'src/app/cli.cpp'
CLI_HEADER = 'src/app/cli.h'
PRESETS = 'src/scene/presets.cpp'
MATERIAL = 'src/scene/material.h'
TEXTURE = 'src/scene/texture.cpp'
VEC3 = 'src/math/vec3.h'
RAY = 'src/math/ray.h'
UV = 'src/math/uv.h'
OPTICS = 'src/math/optics.h'
COLOR = 'src/math/color.h'
DISC = 'src/sampling/disc.h'
RNG = 'src/sampling/rng.cpp'
SAMPLER = 'src/sampling/sampler.cpp'
SAMPLER_HEADER = 'src/sampling/sampler.h'

AMBIENT = 'material.color_at(hit.hit.uv) * material.ambient * scene.ambient_light'
NORMAL_COLOR = '{0.5 * (normal.x + 1.0), 0.5 * (normal.y + 1.0), 0.5 * (normal.z + 1.0)}'
WORLD_NORMAL = 'normalized(object_to_world_.normal_to_world(local_hit->normal))'
ROOTS = '{(-half_b - root) / a, (-half_b + root) / a}'
QUAD_BOUNDS = 'std::abs(point.x) > 1.0 || std::abs(point.y) > 1.0'
QUAD_RANGE = 'if (!(t > t_min && t < t_max)) {'
LOCAL_DIRECTION = 'multiply(inverse_, ray.direction)}'
CLAMP = 'std::clamp(value, 0.0, 1.0)'
CENTRED = 'pattern_ == SamplePattern::grid || side == 1'

MUTATIONS = [
    ('camera: position ignored', CAMERA, ': position_(position)', ': position_(Vec3{})'),
    ('camera: forward ignored', CAMERA, 'forward_ = normalized(forward);',
     'forward_ = Vec3{0.0, 0.0, -1.0};'),
    ('camera: up ignored', CAMERA, 'const Vec3 right = normalized(cross(forward_, up));',
     'const Vec3 right = normalized(cross(forward_, Vec3{0.0, 1.0, 0.0}));'),
    ('camera: field of view ignored', CAMERA, 'vertical_fov_degrees * std::numbers::pi / 360.0',
     '90.0 * std::numbers::pi / 360.0'),
    ('camera: field of view used as the half angle', CAMERA, 'std::numbers::pi / 360.0',
     'std::numbers::pi / 180.0'),
    ('camera: aspect ratio ignored', CAMERA, 'image_right_ * (x * aspect)', 'image_right_ * x'),
    ('camera: image upside down', CAMERA, 'const Vec3 upward = cross(right, forward_);',
     'const Vec3 upward = cross(forward_, right);'),
    ('camera: image mirrored', CAMERA, 'normalized(cross(forward_, up))',
     'normalized(cross(up, forward_))'),
    ('camera: ray direction not unit length', CAMERA,
     'normalized(from_centre - offset * (1.0 / focus_distance_))',
     '(from_centre - offset * (1.0 / focus_distance_))'),
    ('camera: all rays start at one point', CAMERA, '{position_ + offset, ', '{position_, '),
    ('camera: nothing is in focus', CAMERA, 'from_centre - offset * (1.0 / focus_distance_)',
     'from_centre'),
    ('camera: focus distance ignored', CAMERA, 'offset * (1.0 / focus_distance_)', 'offset'),
    ('camera: in focus behind the camera', CAMERA, 'from_centre - offset', 'from_centre + offset'),
    ('camera: every lens has radius 1', CAMERA, 'right * lens.radius', 'right'),
    ('camera: the lens is a line', CAMERA, ' + lens_up_ * lens_point.y', ''),
    ('camera: the lens leans', CAMERA, 'lens_up_ = upward * lens.radius',
     'lens_up_ = up * lens.radius'),
    ('camera: never has a lens', CAMERA, 'has_lens_(lens.radius > 0.0)', 'has_lens_(false)'),
    ('camera: negative lens radius accepted', CAMERA, 'lens.radius >= 0.0 && ', ''),
    ('camera: infinite lens radius accepted', CAMERA, ' && std::isfinite(lens.radius)', ''),
    ('camera: focus distance of 0 accepted', CAMERA, 'lens.focus_distance > 0.0',
     'lens.focus_distance >= 0.0'),
    ('camera: infinite focus distance accepted', CAMERA,
     ' && std::isfinite(lens.focus_distance)', ''),
    ('camera: parallel forward and up accepted', CAMERA,
     '!(length(side) > 1e-9 * length(forward) * length(up))',
     '!(length(forward) > 0.0 && length(up) > 0.0)'),
    ('camera: field of view not validated', CAMERA,
     '!(vertical_fov_degrees > 0.0 && vertical_fov_degrees < 180.0)', 'false'),

    ('sampler: a cell begins at its centre', SAMPLER_HEADER, 'centred ? 0.5 : rng_.uniform()',
     'centred ? 0.0 : rng_.uniform()'),
    ('sampler: the samples of a grid are jittered', SAMPLER_HEADER, CENTRED, 'side == 1'),
    ('sampler: jittered samples are in a grid', SAMPLER_HEADER, CENTRED, 'true'),
    ('sampler: a single jittered sample is random', SAMPLER_HEADER, CENTRED,
     'pattern_ == SamplePattern::grid'),
    ('sampler: random samples are jittered', SAMPLER_HEADER,
     'if (pattern_ == SamplePattern::random) {', 'if (false) {'),
    ('sampler: jittered samples are random', SAMPLER_HEADER,
     'if (pattern_ == SamplePattern::random) {',
     'if (pattern_ != SamplePattern::grid && side > 1) {'),
    ('sampler: the same cells across as down', SAMPLER_HEADER, 'place(row, side)',
     'place(column, side)'),
    ('sampler: samples on the diagonal of their cells', SAMPLER_HEADER,
     'const double y = place(row, side);',
     'const double y = (row + (x * side - column)) / side;'),
    ('sampler: samples that go together are in the same cell', SAMPLER_HEADER,
     'shuffle(cells);', ''),
    ('sampler: the first cell never goes with the last', SAMPLER, 'rng_.uniform() * left',
     'rng_.uniform() * (left - 1.0)'),
    ('sampler: only the first cell is left to chance', SAMPLER, 'next != numbers.end()',
     'next == numbers.begin()'),
    ('sampler: the samples of two grids go together by chance', SAMPLER_HEADER,
     'if (pattern_ == SamplePattern::jittered) {', 'if (side > 1) {'),
    ('sampler: one cell of the second square for all', SAMPLER_HEADER, '++cell;', ''),
    ('sampler: any number of samples accepted', SAMPLER,
     'return side * side == samples ? side : 0;', 'return side;'),
    ('sampler: a name stands for the wrong pattern', SAMPLER, 'return SamplePattern::random;',
     'return SamplePattern::jittered;'),
    ('disc: not a number in the centre', DISC, 'if (a == 0.0 && b == 0.0) {', 'if (false) {'),
    ('disc: mirrored on one side', DISC, 'a * std::sin(angle)}', '-a * std::sin(angle)}'),
    ('disc: the top and the bottom turned', DISC, '{b * std::sin(angle), b * std::cos(angle)}',
     '{b * std::cos(angle), b * std::sin(angle)}'),
    ('disc: quarters overlap', DISC, 'std::numbers::pi / 4.0', 'std::numbers::pi / 3.0'),
    ('renderer: no lens', RENDERER, 'if (scene.camera.has_lens()) {', 'if (false) {'),
    ('renderer: a square lens', RENDERER, 'square_to_disc(u, v)',
     'DiscPoint{2.0 * u - 1.0, 2.0 * v - 1.0}'),
    ('renderer: lens samples follow those of the pixel', RENDERER, 'square_to_disc(u, v)',
     'square_to_disc(across + 0.0 * u, down + 0.0 * v)'),
    ('renderer: samples added up and not averaged', RENDERER,
     'total * (1.0 / settings.samples_per_pixel)', 'total'),
    ('renderer: averaged over one side of the grid', RENDERER,
     'total * (1.0 / settings.samples_per_pixel)', 'total * (1.0 / side)'),
    ('renderer: the pixels of a row share their random numbers', RENDERER,
     'std::int64_t{y} * settings.width + x', 'std::int64_t{y} * settings.width'),
    ('renderer: rows share their random numbers', RENDERER,
     'std::int64_t{y} * settings.width + x', 'std::int64_t{y} * 0 + x'),
    ('renderer: samples share their random numbers', RENDERER,
     'total += integrator.radiance(scene, ray, sampler);',
     'Sampler copy(settings.pattern, 1); total += integrator.radiance(scene, ray, copy);'),
    ('renderer: sample pattern ignored', RENDERER, 'sampler(settings.pattern, ',
     'sampler(SamplePattern::jittered, '),
    ('renderer: seed ignored', RENDERER, 'mix_bits(settings.seed + 1)', 'mix_bits(1)'),
    ('renderer: any number of samples accepted', RENDERER, 'if (side == 0) {', 'if (false) {'),
    ('renderer: rows upside down', RENDERER, '1.0 - sample_y * pixel_height',
     '-1.0 + sample_y * pixel_height'),
    ('renderer: columns mirrored', RENDERER, '-1.0 + sample_x * pixel_width',
     '1.0 - sample_x * pixel_width'),
    ('renderer: aspect ratio inverted', RENDERER,
     'static_cast<double>(settings.width) / settings.height',
     'static_cast<double>(settings.height) / settings.width'),
    ('renderer: one thread whatever the setting', RENDERER, 'tile_pixels, settings.threads',
     'tile_pixels, 1'),
    ('renderer: no threads accepted', RENDERER, 'if (settings.threads < 1) {', 'if (false) {'),
    ('renderer: the last column of tiles left out', RENDERER,
     '(settings.width + tile_side - 1) / tile_side', 'settings.width / tile_side'),
    ('renderer: the last row of tiles left out', RENDERER,
     '(settings.height + tile_side - 1) / tile_side', 'settings.height / tile_side'),
    ('renderer: tiles in the order of their columns', RENDERER,
     'const int left = tile % columns * tile_side;',
     'const int left = tile % rows * tile_side;'),
    ('renderer: tiles overlap', RENDERER, 'const int top = tile / columns * tile_side;',
     'const int top = tile / columns * (tile_side - 1);'),
    ('renderer: one column of each tile', RENDERER, 'left + pixel % tile_side', 'left'),
    ('renderer: one row of each tile', RENDERER, 'top + pixel / tile_side', 'top'),
    ('renderer: pixels beyond the right edge', RENDERER, 'x < settings.width && ', ''),
    ('renderer: pixels beyond the bottom edge', RENDERER, ' && y < settings.height', ''),

    ('parallel: the last batch left out', PARALLEL, '(count + batch_size - 1) / batch_size',
     'count / batch_size'),
    ('parallel: the last batch too long', PARALLEL, 'std::min(first + batch_size, count)',
     'first + batch_size'),
    ('parallel: the last number of a batch left out', PARALLEL, 'begin >= batch.end',
     'begin >= batch.end - 1'),
    ('parallel: calls that go into the next batch', PARALLEL, 'std::min(begin + size, batch.end)',
     'begin + size'),
    ('parallel: numbers left out between calls', PARALLEL, 'fetch_add(size)',
     'fetch_add(size + 1)'),
    ('parallel: always one number at a time', PARALLEL, 'alone ? ', 'false ? '),
    ('parallel: always several numbers at a time', PARALLEL, 'alone ? ', 'true ? '),
    ('parallel: all threads start with the same batch', PARALLEL, 'finish(batches[i]);', ';'),
    ('parallel: the threads do not help each other', PARALLEL, 'finish(batch);', ';'),
    ('parallel: one thread for everything', PARALLEL, 'i < std::min(threads, count)', 'i < 1'),
    ('parallel: one thread too many', PARALLEL, 'int i = 1;', 'int i = 0;'),
    ('parallel: one thread too few', PARALLEL, 'int i = 1;', 'int i = 2;'),
    ('parallel: the caller does not help', PARALLEL, '''    work();
    for''', '''    for'''),
    ('parallel: the work goes on after an exception', PARALLEL, 'batch.next = batch.end;', ';'),
    ('parallel: exceptions get lost', PARALLEL, 'error = std::current_exception();', ';'),

    ('ambient: material.ambient ignored', SHADING, AMBIENT,
     'material.color_at(hit.hit.uv) * scene.ambient_light'),
    ('ambient: scene ambient light ignored', SHADING, AMBIENT,
     'material.color_at(hit.hit.uv) * material.ambient'),
    ('ambient: material colour ignored', SHADING, AMBIENT,
     'Color{1.0, 1.0, 1.0} * material.ambient * scene.ambient_light'),
    ('integrators: background ignored', INTEGRATOR, 'total + scene.background * share', 'total'),
    ('integrators: surfaces behind the ray are seen', INTEGRATOR, 'double t_min = 0.0;',
     'double t_min = -infinity;'),
    ('phong: the viewer is on the far side', INTEGRATOR,
     'direct_lighting(scene, hit, -ray.direction', 'direct_lighting(scene, hit, ray.direction'),
    ('phong: number of light samples ignored', INTEGRATOR,
     '(scene, hit, -ray.direction, light_samples_', '(scene, hit, -ray.direction, 16'),
    ('phong: light samples option ignored', INTEGRATOR,
     'std::make_unique<PhongIntegrator>(options.light_samples)',
     'std::make_unique<PhongIntegrator>()'),
    ('whitted: number of light samples ignored', INTEGRATOR,
     'scene_hit, -ray.direction, light_samples_', 'scene_hit, -ray.direction, 16'),
    ('whitted: light samples option ignored', INTEGRATOR,
     '(options.max_depth, options.light_samples)', '(options.max_depth)'),
    ('integrators: any number of light samples accepted', INTEGRATOR,
     'if (samples_per_side(samples) == 0) {', 'if (false) {'),
    ('whitted: the viewer is on the far side', INTEGRATOR,
     'direct_lighting(scene, scene_hit, -ray.direction',
     'direct_lighting(scene, scene_hit, ray.direction'),
    ('whitted: a mirror keeps its own colour in full', INTEGRATOR,
     'shaded * (1.0 - mirror - glass)', 'shaded * (1.0 - glass)'),
    ('whitted: a mirror shows everything in full', INTEGRATOR, 'surface_normal)) * mirror;',
     'surface_normal));'),
    ('whitted: a mirror is a window', INTEGRATOR,
     'turned_to_side(reflect(ray.direction, normal), surface_normal)', 'ray.direction'),
    ('whitted: bounced rays start on the surface', INTEGRATOR,
     'spawn_ray(hit.point, hit.normal, direction)', 'Ray{hit.point, direction}'),
    ('glass: keeps its own colour in full', INTEGRATOR, 'shaded * (1.0 - mirror - glass)',
     'shaded * (1.0 - mirror)'),
    ('glass: reflects nothing', INTEGRATOR, 'mirror += glass * reflected;', ';'),
    ('glass: reflects without growing darker', INTEGRATOR, 'glass * (1.0 - reflected)', 'glass'),
    ('glass: the same from inside', INTEGRATOR,
     'hit.front_face ? 1.0 / material.ior : material.ior', '1.0 / material.ior'),
    ('glass: index of refraction upside down', INTEGRATOR,
     'hit.front_face ? 1.0 / material.ior : material.ior',
     'hit.front_face ? material.ior : 1.0 / material.ior'),
    ('glass: the normal always points out', INTEGRATOR,
     'const Vec3 normal = hit.shading_normal * side;', 'const Vec3 normal = hit.shading_normal;'),
    ('glass: colourless inside', INTEGRATOR, 'through_glass ? seen *', 'false ? seen *'),
    ('glass: colours what is in front of it', INTEGRATOR,
     'material.transparency > 0.0 && !hit.hit.front_face', 'material.transparency > 0.0'),
    ('glass: everything is coloured glass inside', INTEGRATOR,
     'material.transparency > 0.0 && !hit.hit.front_face', '!hit.hit.front_face'),
    ('glass: takes as much colour whatever its thickness', INTEGRATOR,
     'share_through(material.color, hit.hit.t)', 'share_through(material.color, 1.0)'),
    ('glass: light goes straight through', INTEGRATOR,
     'turned_to_side(*refracted, -surface_normal)', 'ray.direction'),
    ('whitted: one bounce too many', INTEGRATOR, 'bounces_left == 0', 'bounces_left == -1'),
    ('whitted: negative depth accepted', INTEGRATOR, 'if (max_depth < 0) {', 'if (false) {'),
    ('whitted: depth option ignored', INTEGRATOR, '(options.max_depth, options.light_samples)',
     '(5, options.light_samples)'),
    ('normals: x and y swapped', INTEGRATOR, NORMAL_COLOR,
     '{0.5 * (normal.y + 1.0), 0.5 * (normal.x + 1.0), 0.5 * (normal.z + 1.0)}'),
    ('normals: not remapped to [0, 1]', INTEGRATOR, NORMAL_COLOR,
     '{normal.x, normal.y, normal.z}'),

    ('shading: diffuse light ignores the angle', SHADING,
     'lit.material.diffuse * dot(lit.normal, to_light)', 'lit.material.diffuse'),
    ('shading: diffuse light grows with distance', SHADING,
     'lit.material.diffuse * dot(lit.normal, to_light)',
     'lit.material.diffuse * dot(lit.normal, offset)'),
    ('shading: diffuse share ignored', SHADING, 'lit.material.diffuse * dot(lit.normal, to_light)',
     'dot(lit.normal, to_light)'),
    ('shading: diffuse light misses the surface colour', SHADING,
     'const Color diffuse = lit.color *', 'const Color diffuse = Color{1.0, 1.0, 1.0} *'),
    ('shading: highlight takes the surface colour', SHADING,
     'diffuse + Color{specular, specular, specular}', 'diffuse + lit.color * specular'),
    ('shading: specular share ignored', SHADING, 'lit.material.specular * std::pow', 'std::pow'),
    ('shading: shininess ignored', SHADING, 'std::pow(alignment, lit.material.shininess)',
     'alignment'),
    ('shading: highlight on the far side', SHADING, 'std::max(0.0, dot(mirrored, lit.to_viewer))',
     'std::abs(dot(mirrored, lit.to_viewer))'),
    ('shading: highlight looks at the lamp', SHADING, 'dot(mirrored, lit.to_viewer)',
     'dot(to_light, lit.to_viewer)'),
    ('shading: lamp colour ignored', SHADING, 'return light.intensity * (', 'return 1.0 * ('),
    ('shading: only the last lamp counts', SHADING, 'total += light_from(light, lit);',
     'total = light_from(light, lit);'),
    ('shading: lamps behind the surface count', SHADING,
     'dot(lit.surface_normal, offset) > 0.0 && ', ''),
    ('shading: lamps behind the shading normal count', SHADING,
     ' && dot(lit.normal, offset) > 0.0', ''),
    ('shading: the front is always the lit side', SHADING, 'hit.hit.front_face ? 1.0 : -1.0',
     '1.0'),
    ('shading: hit point taken as the origin', SHADING, 'light.position - lit.point',
     'light.position'),
    ('shading: ambient light left out', SHADING, 'Color total = ambient_lighting(scene, hit);',
     'Color total;'),

    ('shadow: nothing blocks a lamp', SHADING, 'lit.scene.visibility(',
     '1.0 + 0.0 * lit.scene.visibility('),
    ('shadow: things beyond the lamp block it', SHADING, '0.0, length(path)', '0.0, 1e300'),
    ('shadow: things below the surface block the lamp', SHADING, '0.0, length(path)',
     '-1e300, length(path)'),
    ('shadow: rays start on the surface', SHADING,
     'spawn_ray(lit.point, lit.surface_normal, to_light).origin', 'lit.point'),
    ('shadow: rays start off the shading normal', SHADING,
     'spawn_ray(lit.point, lit.surface_normal', 'spawn_ray(lit.point, lit.normal'),
    ('shadow: rays end a little past the lamp', SHADING, 'path = light.position - start',
     'path = offset'),
    ('shadow: a blocked lamp hides the rest', SHADING, 'total += light_from(light, lit);',
     'if (light_from(light, lit).r == 0.0) { break; } total += light_from(light, lit);'),

    ('area light: left out', SHADING, 'total += light_from(light, lit, light_samples, sampler);',
     ';'),
    ('area light: only the last one counts', SHADING,
     'total += light_from(light, lit, light_samples, sampler);',
     'total = light_from(light, lit, light_samples, sampler);'),
    ('area light: it is a point', SHADING, '{2.0 * u - 1.0, 2.0 * v - 1.0, 0.0}',
     '{0.0, 0.0, 0.0}'),
    ('area light: only one corner of it shines', SHADING, '{2.0 * u - 1.0, 2.0 * v - 1.0, 0.0}',
     '{u, v, 0.0}'),
    ('area light: shines from both sides', SHADING, 'if (!(dot(front, outward) > 0.0)) {',
     'if (false) {'),
    ('area light: its front is where its z axis goes', SHADING,
     'light.placement.normal_to_world({0.0, 0.0, 1.0})',
     'light.placement.point_to_world({0.0, 0.0, 1.0}) - light.placement.point_to_world({})'),
    ('area light: every sample shines in full', SHADING, 'light.intensity * (1.0 / samples)',
     'light.intensity'),
    ('area light: colour ignored', SHADING, 'light.intensity * (1.0 / samples)',
     'Color{1.0, 1.0, 1.0} * (1.0 / samples)'),
    ('area light: an object in its place blocks it', SHADING,
     'spawn_ray(place, front, outward).origin', 'place'),
    ('area light: picture ignored', SHADING, 'light.texture ? light.texture',
     'false ? light.texture'),
    ('area light: picture turned', SHADING, 'light.texture->at({u, v})',
     'light.texture->at({v, u})'),
    ('area light: a panel is not lit', SCENE, '.emission = light.intensity',
     '.emission = Color{}'),
    ('area light: a panel lights nothing', SCENE, 'area_lights.push_back(light);', ';'),
    ('area light: a panel has no picture', SCENE, ', .texture = light.texture', ''),
    ('area light: a panel is white', SCENE, 'Material{.ambient = 0.0, ', 'Material{'),
    ('area light: a panel is in the middle', SCENE, 'std::make_unique<Quad>(light.placement)',
     'std::make_unique<Quad>(Transform{})'),

    ('shading normal: left out of shading', SHADING, 'hit.hit.shading_normal * side',
     'hit.hit.normal * side'),
    ('shading normal: left out of mirrors and glass', INTEGRATOR, 'hit.shading_normal * side',
     'hit.normal * side'),
    ('shading normal: left out of refraction', INTEGRATOR, 'refract(ray.direction, normal, ratio)',
     'refract(ray.direction, surface_normal, ratio)'),
    ('shading normal: left out of what glass reflects', INTEGRATOR,
     'fresnel_reflectance(-dot(ray.direction, normal)',
     'fresnel_reflectance(-dot(ray.direction, surface_normal)'),
    ('shading normal: left out of reflections', INTEGRATOR, 'reflect(ray.direction, normal)',
     'reflect(ray.direction, surface_normal)'),
    ('shading normal: mirrors show what is behind them', INTEGRATOR,
     'turned_to_side(reflect(ray.direction, normal), surface_normal)',
     'reflect(ray.direction, normal)'),
    ('shading normal: light turns back into glass', INTEGRATOR,
     'seen_in(turned_to_side(*refracted, -surface_normal))', 'seen_in(*refracted)'),
    ('shading normal: not shown', INTEGRATOR, 'normal = hit.hit.shading_normal;',
     'normal = hit.hit.normal;'),
    ('shading normal: stays in object space', SHAPE,
     'normalized(object_to_world_.normal_to_world(*local_normal))', 'normalized(*local_normal)'),
    ('shading normal: left unnormalised', SHAPE,
     'normalized(object_to_world_.normal_to_world(*local_normal))',
     'object_to_world_.normal_to_world(*local_normal)'),
    ('shading normal: the ray can arrive from either side', SHAPE,
     'turned_to_side(unit_normal, front_face ? -ray.direction : ray.direction)',
     '0.0 * ray.direction + unit_normal'),
    ('shading normal: the ray always arrives from the front', SHAPE,
     'front_face ? -ray.direction : ray.direction', '-ray.direction'),

    ('normal map: ignored', SCENE, 'if (closest && closest->object->material.normal_map) {',
     'if (false) {'),
    ('normal map: the same normal everywhere', SCENE, 'map.at(hit.uv)', 'map.at({0.25, 0.25})'),
    ('normal map: red and green swapped', SCENE, '{component(color.r), component(color.g),',
     '{component(color.g), component(color.r),'),
    ('normal map: values from 0 to 1', SCENE, '2.0 * std::clamp(value, 0.0, 1.0) - 1.0',
     'std::clamp(value, 0.0, 1.0)'),
    ('normal map: values out of range accepted', SCENE,
     '2.0 * std::clamp(value, 0.0, 1.0) - 1.0', '2.0 * value - 1.0'),
    ('normal map: normals can point into the surface', SCENE, 'in_map.z > 0.0 && ', ''),
    ('normal map: no right accepted', SCENE, ' && length(along_u) > 0.0', ''),
    ('normal map: starts from the true normal', SCENE,
     'const Vec3 normal = hit.shading_normal;', 'const Vec3 normal = hit.normal;'),
    ('normal map: right not at a right angle to the normal', SCENE,
     'hit.along_u - normal * dot(normal, hit.along_u)', 'hit.along_u'),
    ('normal map: depends on the width of the surface', SCENE,
     'const Vec3 right = normalized(along_u);', 'const Vec3 right = along_u;'),
    ('normal map: up not at a right angle to right', SCENE,
     'dot(across, hit.along_v) < 0.0 ? -across : across', 'normalized(hit.along_v)'),
    ('normal map: upside down on mirrored surfaces', SCENE,
     'dot(across, hit.along_v) < 0.0 ? -across : across', 'across'),
    ('normal map: left unnormalised', SCENE,
     'normalized(right * in_map.x + up * in_map.y + normal * in_map.z)',
     'right * in_map.x + up * in_map.y + normal * in_map.z'),
    ('normal map: the ray can arrive from either side', SCENE,
     'hit.set_shading_normal(normalized(right * in_map.x + up * in_map.y + normal * in_map.z), '
     'ray);',
     'hit.shading_normal = ray.direction * 0.0 +\n'
     '        normalized(right * in_map.x + up * in_map.y + normal * in_map.z);'),

    ('emission: left out', SHADING, 'total += material.emission_at(hit.hit.uv);', ';'),
    ('emission: on both sides', SHADING, 'if (hit.hit.front_face) {', 'if (true) {'),
    ('emission: texture ignored', MATERIAL, 'texture ? emission * texture->at(uv) : emission',
     'emission'),

    ('shape: normal moved like a direction', SHAPE, WORLD_NORMAL,
     'normalized(object_to_world_.point_to_world(local_hit->normal) - '
     'object_to_world_.point_to_world({}))'),
    ('shape: normal left unnormalised', SHAPE, WORLD_NORMAL,
     'object_to_world_.normal_to_world(local_hit->normal)'),
    ('shape: front_face inverted', SHAPE, 'dot(ray.direction, normal) < 0.0',
     'dot(ray.direction, normal) > 0.0'),
    ('shape: hit point left in object space', SHAPE, '.point = ray.at(local_hit->t),',
     '.point = local_ray.at(local_hit->t),'),

    ('sphere: far root tried first', SPHERE, ROOTS,
     '{(-half_b + root) / a, (-half_b - root) / a}'),
    ('sphere: only the near root', SPHERE, ROOTS, '{(-half_b - root) / a}'),
    ('sphere: range includes its ends', SPHERE, 't > t_min && t < t_max',
     't >= t_min && t <= t_max'),
    ('sphere: normal points inward', SPHERE, '.normal = point,', '.normal = -point,'),
    ('sphere: negative radius accepted', SPHERE, 'if (!(radius > 0.0)) {',
     'if (radius == 0.0) {'),
    ('sphere: direction length ignored', SPHERE, 'half_b * half_b - a * c',
     'half_b * half_b - c'),
    ('sphere: centre ignored', SPHERE,
     'return Transform::translate(center) * Transform::scale(radius);',
     'return Transform::scale(radius);'),

    ('quad: edges excluded', QUAD, QUAD_BOUNDS,
     'std::abs(point.x) >= 1.0 || std::abs(point.y) >= 1.0'),
    ('quad: unbounded in y', QUAD, QUAD_BOUNDS, 'std::abs(point.x) > 1.0'),
    ('quad: unbounded in x', QUAD, QUAD_BOUNDS, 'std::abs(point.y) > 1.0'),
    ('quad: normal flipped', QUAD, '.normal = {0.0, 0.0, 1.0},', '.normal = {0.0, 0.0, -1.0},'),
    ('quad: far limit ignored', QUAD, QUAD_RANGE, 'if (!(t > t_min)) {'),
    ('quad: near limit ignored', QUAD, QUAD_RANGE, 'if (!(t < t_max)) {'),

    ('cylinder: the wall never ends', CYLINDER, 'std::max(wall->enter, caps->enter)',
     'wall->enter'),
    ('cylinder: no caps on the way out', CYLINDER, 'std::min(wall->leave, caps->leave)',
     'wall->leave'),
    ('cylinder: wall and caps need not overlap', CYLINDER, 'if (enter > leave) {', 'if (false) {'),
    ('cylinder: rim belongs to the cap on the way in', CYLINDER, 'wall->enter >= caps->enter',
     'wall->enter > caps->enter'),
    ('cylinder: rim belongs to the cap on the way out', CYLINDER, 'wall->leave <= caps->leave',
     'wall->leave < caps->leave'),
    ('cylinder: cap normals point inward', CYLINDER, 'ray.direction.y > 0.0 ? 1.0 : -1.0',
     'ray.direction.y > 0.0 ? -1.0 : 1.0'),
    ('cylinder: wall normal leans toward a cap', CYLINDER, '.normal = {point.x, 0.0, point.z}',
     '.normal = point'),
    ('cylinder: range includes its ends on the way in', CYLINDER,
     'enter > t_min && enter < t_max', 'enter >= t_min && enter <= t_max'),
    ('cylinder: range includes its ends on the way out', CYLINDER,
     'leave > t_min && leave < t_max', 'leave >= t_min && leave <= t_max'),
    ('cylinder: a ray along the axis ignores the wall', CYLINDER, 'return c <= 0.0 ?',
     'return c <= infinity ?'),
    ('cylinder: a ray along the axis always misses', CYLINDER, 'return c <= 0.0 ?',
     'return c < -infinity ?'),
    ('cylinder: a ray along the caps ignores them', CYLINDER, 'std::abs(ray.origin.y) <= 1.0',
     'std::abs(ray.origin.y) <= infinity'),
    ('cylinder: caps in the wrong order for a falling ray', CYLINDER,
     'Span{std::min(bottom, top), std::max(bottom, top)}', 'Span{bottom, top}'),

    ('uv: lost on the way out of object space', SHAPE, '.uv = local_hit->uv,', '.uv = {},'),
    ('uv: pictures around an axis mirrored', UV, 'std::atan2(x, z)', 'std::atan2(-x, z)'),
    ('uv: pictures around an axis start elsewhere', UV, 'std::atan2(x, z)', 'std::atan2(z, x)'),
    ('uv: pictures go around an axis twice', UV, '(2.0 * std::numbers::pi)', 'std::numbers::pi'),
    ('uv: sphere upside down', SPHERE, 'std::atan2(point.y, from_axis)',
     'std::atan2(-point.y, from_axis)'),
    ('uv: rows of a sphere at even heights', SPHERE,
     '0.5 + std::atan2(point.y, from_axis) / std::numbers::pi',
     '0.5 + 0.0 * from_axis + 0.5 * point.y'),
    ('uv: quad mirrored', QUAD, '0.5 * (point.x + 1.0)', '0.5 * (1.0 - point.x)'),
    ('uv: quad upside down', QUAD, '0.5 * (point.y + 1.0)', '0.5 * (1.0 - point.y)'),
    ('uv: cylinder wall upside down', CYLINDER, '0.5 * (point.y + 1.0)', '0.5 * (1.0 - point.y)'),
    ('uv: cylinder cap mirrored', CYLINDER, '0.5 * (point.x + 1.0)', '0.5 * (1.0 - point.x)'),
    ('uv: both cylinder caps the same', CYLINDER, '1.0 - y * point.z', '1.0 - point.z'),
    ('uv: directions stay in object space', SHAPE,
     '.along_u = object_to_world_.vector_to_world(local_hit->along_u)',
     '.along_u = local_hit->along_u'),
    ('uv: directions move as normals do', SHAPE,
     '.along_v = object_to_world_.vector_to_world(local_hit->along_v)',
     '.along_v = object_to_world_.normal_to_world(local_hit->along_v)'),
    ('uv: u of a sphere goes west', SPHERE, '{out_z, 0.0, -out_x}', '{-out_z, 0.0, out_x}'),
    ('uv: v of a sphere goes south', SPHERE, '{-point.y * out_x, from_axis, -point.y * out_z}',
     '{point.y * out_x, -from_axis, point.y * out_z}'),
    ('uv: v of a sphere goes straight up', SPHERE,
     '{-point.y * out_x, from_axis, -point.y * out_z}', '{0.0, 1.0, 0.0}'),
    ('uv: no directions at the poles of a sphere', SPHERE,
     'from_axis > 0.0 ? point.z / from_axis : 1.0', 'point.z / from_axis'),
    ('uv: u of a cylinder goes west', CYLINDER, '{point.z, 0.0, -point.x}',
     '{-point.z, 0.0, point.x}'),
    ('uv: v of both cylinder caps the same', CYLINDER, '.along_v = {0.0, 0.0, -y}',
     '.along_v = {0.0, 0.0, -1.0}'),
    ('uv: directions of a quad swapped', QUAD, '.along_u = {1.0, 0.0, 0.0}',
     '.along_u = {0.0, 1.0, 0.0}'),
    ('uv: cylinder caps upside down', CYLINDER, '1.0 - y * point.z', '1.0 + y * point.z'),

    ('transform: normals use the inverse without the transpose', TRANSFORM,
     'return inverse_[0] * normal.x + inverse_[1] * normal.y + inverse_[2] * normal.z;',
     'return multiply(inverse_, normal);'),
    ('transform: composition order swapped', TRANSFORM, 'multiply(outer.linear_, inner.linear_)',
     'multiply(inner.linear_, outer.linear_)'),
    ('transform: composition leaves the inner translation alone', TRANSFORM,
     'multiply(outer.linear_, inner.translation_) + outer.translation_',
     'inner.translation_ + outer.translation_'),
    ('transform: rotate_x turns the other way', TRANSFORM, 'Vec3{0.0, c, -s}, Vec3{0.0, s, c}',
     'Vec3{0.0, c, s}, Vec3{0.0, -s, c}'),
    ('transform: rotate_y turns the other way', TRANSFORM,
     'Vec3{c, 0.0, s}, Vec3{0.0, 1.0, 0.0}, Vec3{-s, 0.0, c}',
     'Vec3{c, 0.0, -s}, Vec3{0.0, 1.0, 0.0}, Vec3{s, 0.0, c}'),
    ('transform: rotate_z turns the other way', TRANSFORM, 'Vec3{c, -s, 0.0}, Vec3{s, c, 0.0}',
     'Vec3{c, s, 0.0}, Vec3{-s, c, 0.0}'),
    ('transform: degrees used as radians', TRANSFORM,
     'return degrees * std::numbers::pi / 180.0;', 'return degrees;'),
    ('transform: singularity limit is absolute', TRANSFORM, '1e-12 * box_volume',
     '1e-12 + 0.0 * box_volume'),
    ('transform: only an exactly zero determinant rejected', TRANSFORM,
     '!(std::abs(determinant) > 1e-12 * box_volume)', 'determinant == 0.0 * box_volume'),
    ('transform: non-finite translation accepted', TRANSFORM, '!is_finite(translation) || ', ''),
    ('transform: ray direction is translated', TRANSFORM, LOCAL_DIRECTION,
     'point_to_local(ray.direction)}'),
    ('transform: ray direction renormalised in object space', TRANSFORM, LOCAL_DIRECTION,
     'normalized(multiply(inverse_, ray.direction))}'),
    ('transform: point_to_local forgets the translation', TRANSFORM,
     'multiply(inverse_, point - translation_)', 'multiply(inverse_, point)'),
    ('transform: point_to_world forgets the translation', TRANSFORM,
     'return multiply(linear_, point) + translation_;', 'return multiply(linear_, point);'),
    ('transform: vectors are translated', TRANSFORM, 'return multiply(linear_, vector);',
     'return multiply(linear_, vector) + translation_;'),
    ('transform: from_axes uses the axes as rows', TRANSFORM,
     'return Transform(transposed({x_axis, y_axis, z_axis}), translation);',
     'return Transform(Matrix{x_axis, y_axis, z_axis}, translation);'),

    ('scene: last hit wins instead of the nearest', SCENE, 't_max = hit->t;', ';'),
    ('scene: near limit ignored', SCENE, 'hit = object.shape->intersect(ray, t_min, t_max)',
     'hit = object.shape->intersect(ray, 0.0, t_max)'),
    ('scene: first hit wins', SCENE,
     '''            t_max = hit->t;
        }''',
     '''            t_max = hit->t;
            break;
        }'''),

    ('scene: something far away blocks a short ray', SCENE,
     'object.shape->intersect(ray, start, t_max)',
     'object.shape->intersect(ray, start, t_max + 1e9)'),
    ('scene: something before the range blocks a ray', SCENE, 'double start = t_min;',
     'double start = 0.0 * t_min;'),

    ('alpha map: ignored', MATERIAL, 'alpha_map ? std::clamp', 'false ? std::clamp'),
    ('alpha map: green and not red', MATERIAL, 'alpha_map->at(uv).r', 'alpha_map->at(uv).g'),
    ('alpha map: values above 1 accepted', MATERIAL, 'std::clamp(alpha_map->at(uv).r, 0.0, 1.0)',
     'std::max(alpha_map->at(uv).r, 0.0)'),
    ('alpha map: values below 0 accepted', MATERIAL, 'std::clamp(alpha_map->at(uv).r, 0.0, 1.0)',
     'std::min(alpha_map->at(uv).r, 1.0)'),
    ('alpha map: surfaces are seen in full', INTEGRATOR, '(share * alpha)', 'share'),
    ('alpha map: surfaces ignore what is in front of them', INTEGRATOR, '(share * alpha)',
     'alpha'),
    ('alpha map: the last layer alone dims what is behind', INTEGRATOR, 'share *= 1.0 - alpha;',
     'share = 1.0 - alpha;'),
    ('alpha map: the background is seen in full', INTEGRATOR, 'scene.background * share',
     'scene.background'),
    ('alpha map: the last layer alone takes light', SCENE, 'share *= 1.0 - object',
     'share = 1.0 - object'),
    ('alpha map: light meets a shape once', SCENE, 'start = hit->t;', 'break;'),
    ('alpha map: a little light counts in full', SHADING, ') * visibility;', ');'),

    ('texture: left out of ambient light', SHADING, AMBIENT,
     'material.color * material.ambient * scene.ambient_light'),
    ('texture: left out of diffuse light', SHADING,
     '.color = material.color_at(hit.hit.uv),', '.color = material.color,'),
    ('texture: replaces the colour', MATERIAL, 'color * texture->at(uv)', 'texture->at(uv)'),
    ('texture: checkerboard starts with the second colour', TEXTURE, '== 0.0 ? first_ : second_',
     '== 0.0 ? second_ : first_'),
    ('texture: checkerboard has stripes', TEXTURE,
     'square_at(uv.u, columns_) + square_at(uv.v, rows_)',
     'square_at(uv.u, columns_) + 0.0 * square_at(uv.v, rows_)'),
    ('texture: checkerboard on its side', TEXTURE,
     'square_at(uv.u, columns_) + square_at(uv.v, rows_)',
     'square_at(uv.u, rows_) + square_at(uv.v, columns_)'),
    ('texture: checkerboard starts over at its far edges', TEXTURE, '0.0, squares - 1.0)',
     '0.0, squares + 0.0)'),
    ('texture: checkerboard starts over at its near edges', TEXTURE, '0.0, squares - 1.0)',
     '-1.0, squares - 1.0)'),
    ('texture: checkerboard without squares accepted', TEXTURE, 'columns < 1 || rows < 1',
     'columns < 1 && rows < 1'),
    ('texture: image upside down', TEXTURE, '1.0 - uv.v * repeat_up_', 'uv.v * repeat_up_'),
    ('texture: image repeats from the top', TEXTURE, '(1.0 - uv.v * repeat_up_)',
     '(1.0 - uv.v) * repeat_up_'),
    ('texture: image mirrored', TEXTURE, 'uv.u * repeat_across_', '(1.0 - uv.u) * repeat_across_'),
    ('texture: image does not repeat across', TEXTURE, 'uv.u * repeat_across_', 'uv.u'),
    ('texture: image does not repeat up', TEXTURE, 'uv.v * repeat_up_', 'uv.v'),
    ('texture: image off by half a pixel', TEXTURE, 'place - 0.5', 'place'),
    ('texture: image not blended across', TEXTURE, 'column.share',
     'column.share < 0.5 ? 0.0 : 1.0'),
    ('texture: image not blended up', TEXTURE, 'row.share', 'row.share < 0.5 ? 0.0 : 1.0'),
    ('texture: blending stops at an edge', TEXTURE, '(first + 1) % size',
     'std::min(first + 1, size - 1)'),
    ('texture: image does not go on past its start', TEXTURE,
     'wrapped < 0.0 ? wrapped + size : wrapped', 'std::max(wrapped, 0.0)'),
    ('texture: any number of repeats accepted', TEXTURE,
     'repeat > 0.0 && repeat <= ImageTexture::max_repeat', 'repeat != 0.0'),

    ('image: bytes truncated instead of rounded', IMAGE,
     'std::lround(255.0 * std::clamp(value, 0.0, 1.0))',
     '(255.0 * std::clamp(value, 0.0, 1.0))'),
    ('image: negative values not clamped', IMAGE, CLAMP, 'std::min(value, 1.0)'),
    ('image: values above 1 not clamped', IMAGE, CLAMP, 'std::max(value, 0.0)'),
    ('image: infinite values not zeroed', IMAGE, 'if (!std::isfinite(value)) {',
     'if (std::isnan(value)) {'),
    ('image: zero size accepted', IMAGE, 'if (width < 1 || height < 1) {',
     'if (width < 0 || height < 0) {'),
    ('image: non-finite pixels not counted', IMAGE, 'if (!is_finite(image.at(x, y))) {',
     'if (false) {'),

    ('image: sRGB bytes hold linear values', IMAGE, 'return to_bytes(image, linear_to_srgb);',
     'return to_bytes(image, [](double value) { return value; });'),

    ('srgb: no straight piece on the way out', SRGB, 'if (linear <= 0.0031308) {', 'if (false) {'),
    ('srgb: no straight piece on the way back', SRGB, 'if (encoded <= 0.04045) {', 'if (false) {'),
    ('srgb: straight piece too long', SRGB, 'linear <= 0.0031308', 'linear <= 0.04045'),
    ('srgb: plain power on the way out', SRGB, '1.055 * std::pow(linear, 1.0 / 2.4) - 0.055',
     'std::pow(linear, 1.0 / 2.2)'),
    ('srgb: plain power on the way back', SRGB, 'std::pow((encoded + 0.055) / 1.055, 2.4)',
     'std::pow(encoded, 2.2)'),

    ('ppm: height written before width', PPM, """std::to_string(image.width()) + ' ' +
                       std::to_string(image.height())""",
     "std::to_string(image.height()) + ' ' + std::to_string(image.width())"),
    ('ppm: 16-bit files accepted', PPM, 'if (max_value != 255) {', 'if (false) {'),
    ('ppm: short pixel data accepted', PPM, 'if (pixels.size() < pixel_count * 3) {',
     'if (false) {'),
    ('ppm: comments not skipped', PPM, "if (data_[position_] == '#') {", 'if (false) {'),
    ('ppm: bytes read as signed', PPM, 'static_cast<unsigned char>(pixels[offset + index]) / 255.0',
     'pixels[offset + index] / 255.0'),
    ('ppm: magic number not checked', PPM, 'if (header.next_field() != "P6") {',
     'if (header.next_field().empty()) {'),

    ('png: linear bytes written', PNG, 'pixels = to_srgb8(image);', 'pixels = to_rgb8(image);'),
    ('png: bytes always read as linear', PNG,
     'encoding == Encoding::srgb ? srgb_to_linear(share) : share', 'share'),
    ('png: bytes never read as linear', PNG,
     'encoding == Encoding::srgb ? srgb_to_linear(share) : share', 'srgb_to_linear(share)'),
    ('png: linear values with 16 bits put on the curve', PNG,
     'png.flags |= PNG_IMAGE_FLAG_16BIT_sRGB;', ';'),
    ('png: red and blue swapped in what is read', PNG,
     '''    png.format = PNG_FORMAT_RGB;
    std::vector<unsigned char> pixels(''',
     '''    png.format = PNG_FORMAT_BGR;
    std::vector<unsigned char> pixels('''),
    ('png: read upside down', PNG, '&black, pixels.data(), 0,',
     '&black, pixels.data(), -static_cast<png_int_32>(png.width * 3),'),
    ('png: transparent parts are white', PNG, 'black{0, 0, 0}', 'black{255, 255, 255}'),
    ('png: pixel data errors ignored', PNG,
     'if (!png_image_finish_read(&png, &black, pixels.data(), 0, nullptr)) {',
     'if (!png_image_finish_read(&png, &black, pixels.data(), 0, nullptr) && false) {'),
    ('png: errors do not name the file', PNG, 'path.string() + ": " + message', 'message'),

    ('files: failure to open a file for writing ignored', FILES, '''    if (!output) {
        throw std::runtime_error("could not open ''',
     '''    if (false) {
        throw std::runtime_error("could not open '''),
    ('files: missing files read as empty', FILES, 'if (!input) {', 'if (false) {'),
    ('files: line ends translated in what is written', FILES,
     'std::ofstream output(path, std::ios::binary);', 'std::ofstream output(path);'),

    ('files: extension keeps its letter case', FILES, 'static_cast<char>(std::tolower(c))',
     'static_cast<char>(c)'),

    ('image file: PPM rejected', IMAGE_FILE, ' || extension == ".ppm"', ''),
    ('image file: PNG rejected', IMAGE_FILE, 'extension == ".png" || ', ''),
    ('image file: PNG name gives a PPM file', IMAGE_FILE, 'write_png(path, image)',
     'write_ppm(path, image)'),
    ('image file: PNG images cannot be read', IMAGE_FILE, 'return read_png(path, encoding);',
     'return read_ppm(path);'),
    ('image file: PPM images cannot be read', IMAGE_FILE, 'return read_ppm(path);',
     'return read_png(path);'),
    ('image file: encoding ignored', IMAGE_FILE, 'read_png(path, encoding)', 'read_png(path)'),
    ('image file: any image is read as PPM', IMAGE_FILE,
     '''    if (extension == ".ppm") {
        return read''',
     '''    if (extension != ".png") {
        return read'''),
    ('image file: unknown format ignored', IMAGE_FILE,
     '''    } else {
        fail_unsupported(path);
    }''', '    }'),

    ('scene file: camera looks along its target', SCENE_FILE, 'target - position, up',
     'target, up'),
    ('scene file: up ignored', SCENE_FILE, 'up ? up->vector() : Vec3{0.0, 1.0, 0.0}',
     'Vec3{0.0, 1.0, 0.0}'),
    ('scene file: background ignored', SCENE_FILE, 'scene.background = background->color();',
     'background->color();'),
    ('scene file: ambient light ignored', SCENE_FILE,
     'scene.ambient_light = ambient_light->color();',
     'ambient_light->color();'),
    ('scene file: light colour ignored', SCENE_FILE, 'intensity ? intensity->color() :',
     'false ? intensity->color() :'),
    ('scene file: lens radius ignored', SCENE_FILE, 'lens.radius = radius->number();', ';'),
    ('scene file: focus distance ignored', SCENE_FILE,
     'lens.focus_distance = distance->number();', ';'),
    ('scene file: what the camera looks at is blurred', SCENE_FILE,
     'Lens lens{.focus_distance = length(target - position)};', 'Lens lens{};'),
    ('scene file: an area light stays where it is', SCENE_FILE,
     '.placement = read_placement(node)', '.placement = Transform{}'),
    ('scene file: an area light loses its texture', SCENE_FILE,
     'light.texture = find_named(textures, "texture", *texture);',
     'find_named(textures, "texture", *texture);'),
    ('scene file: an area light cannot be seen', SCENE_FILE,
     'scene.add_panel(read_area_light(node, textures));',
     'scene.area_lights.push_back(read_area_light(node, textures));'),
    ('scene file: shininess ignored', SCENE_FILE, 'material.shininess = shininess', 'shininess'),
    ('scene file: reflectivity ignored', SCENE_FILE, 'material.reflectivity = reflectivity',
     'reflectivity'),
    ('scene file: transparency ignored', SCENE_FILE, 'material.transparency = transparency',
     'transparency'),
    ('scene file: ior ignored', SCENE_FILE, 'material.ior = ior->', 'ior->'),
    ('scene file: ior below 1 accepted', SCENE_FILE,
     '''number() < 1.0) {
            fail("expected a number that is at''',
     '''number() < 0.5) {
            fail("expected a number that is at'''),
    ('scene file: more mirror and glass than surface accepted', SCENE_FILE, '> 1.0 + 1e-9',
     '> 2.0'),
    ('scene file: ambient share ignored', SCENE_FILE, 'material.ambient = ambient', 'ambient'),
    ('scene file: diffuse and specular swapped', SCENE_FILE, 'material.diffuse = diffuse',
     'material.specular = diffuse'),
    ('scene file: negative colours accepted', SCENE_FILE,
     ' || std::min({coordinate(0), coordinate(1), coordinate(2)}) < 0.0',
     ''),
    ('scene file: negative shares accepted', SCENE_FILE,
     '''number() < 0.0) {
            fail("expected a number that is''',
     '''number() < -9e9) {
            fail("expected a number that is'''),
    ('scene file: shares above 1 accepted', SCENE_FILE, ' || number() > 1.0', ''),
    ('scene file: unknown keys accepted', SCENE_FILE,
     'if (std::find(keys.begin(), keys.end(), key) == keys.end()) {',
     'if (false) {'),
    ('scene file: steps apply in reverse order', SCENE_FILE, 'read_transform_step(step) * total',
     'total * read_transform_step(step)'),
    ('scene file: several keys in a step accepted', SCENE_FILE, 'node.members().size() != 1',
     'node.members().empty()'),
    ('scene file: rotate_x turns about y', SCENE_FILE, 'Transform::rotate_x(degrees->number())',
     'Transform::rotate_y(degrees->number())'),
    ('scene file: rotate_y turns about z', SCENE_FILE, 'Transform::rotate_y(degrees->number())',
     'Transform::rotate_z(degrees->number())'),
    ('scene file: rotate_z turns about x', SCENE_FILE, 'Transform::rotate_z(degrees->number())',
     'Transform::rotate_x(degrees->number())'),
    ('scene file: lists that are too long accepted', SCENE_FILE, 'value_->size() != count',
     'value_->size() < count'),
    ('scene file: transform ignored', SCENE_FILE, 'steps ? read_transform(*steps) : Transform{}',
     'Transform{}'),
    ('scene file: any version accepted', SCENE_FILE, 'version.number() != 1.0',
     'version.number() == 0.0'),
    ('scene file: any light accepted', SCENE_FILE, 'if (type.text() == "area") {',
     'if (!type.text().empty()) {'),
    ('scene file: unknown names accepted', SCENE_FILE, 'name.fail("there is no " +',
     '(void)("there is no " +'),
    ('scene file: cylinder loads as a sphere', SCENE_FILE, 'std::make_unique<Cylinder>(placement)',
     'std::make_unique<Sphere>(placement)'),
    ('scene file: places leave out the parent', SCENE_FILE,
     'return place_.empty() ? key : place_ + "." + key;',
     'return key;'),
    ('scene file: places leave out the index', SCENE_FILE,
     'place_ + "[" + std::to_string(i) + "]"',
     'place_'),
    ('scene file: vectors of other lengths accepted', SCENE_FILE, 'value_->size() == 3 &&',
     'value_->size() >= 1 &&'),
    ('scene file: impossible values lose their place', SCENE_FILE,
     'node.fail(error.what());', 'throw std::runtime_error(error.what());'),
    ('scene file: texture ignored', SCENE_FILE,
     'material.texture = find_named(textures, "texture", *texture);',
     'static_cast<void>(find_named(textures, "texture", *texture));'),
    ('scene file: alpha map ignored', SCENE_FILE, 'material.alpha_map = find_named', 'find_named'),
    ('scene file: normal map ignored', SCENE_FILE, 'material.normal_map = find_named',
     'find_named'),
    ('scene file: glass with holes accepted', SCENE_FILE,
     'if (material.alpha_map && material.transparency > 0.0) {', 'if (false) {'),
    ('scene file: encoding ignored', SCENE_FILE, 'encoding = Encoding::linear;', ';'),
    ('scene file: any encoding accepted', SCENE_FILE, 'name->text() != "srgb"', 'false'),
    ('scene file: colours of a checkerboard swapped', SCENE_FILE,
     'colors[0].color(), colors[1].color()', 'colors[1].color(), colors[0].color()'),
    ('scene file: columns of a checkerboard ignored', SCENE_FILE,
     'squares[0].whole_number_from_1()', 'squares[1].whole_number_from_1()'),
    ('scene file: fractions of a square accepted', SCENE_FILE,
     ' || number() != std::floor(number())', ''),
    ('scene file: no squares accepted', SCENE_FILE, 'number() < 1.0 ||', 'number() < 0.0 ||'),
    ('scene file: any number of squares accepted', SCENE_FILE, 'number() > largest',
     'number() > 2.0 * largest'),
    ('scene file: repeat across ignored', SCENE_FILE, 'across = numbers[0].number();',
     'numbers[0].number();'),
    ('scene file: images in the current folder', SCENE_FILE, 'folder / utf8_name',
     'std::filesystem::path(utf8_name)'),
    ('scene file: image errors lose their place', SCENE_FILE,
     '''        file.fail(error.what());''', '''        throw std::runtime_error(error.what());'''),
    ('scene file: errors do not name the file', SCENE_FILE,
     'throw std::runtime_error(path.string() + ": " + error.what());',
     'throw std::runtime_error(error.what());'),
    ('scene file: JSON errors start with a code', SCENE_FILE, 'message.substr(code_end + 2)',
     'message'),

    ('cli: --size sets the width only', CLI,
     'options.width = options.height = parse_side(option, value);',
     'options.width = parse_side(option, value);'),
    ('cli: --width sets the height', CLI,
     '''        } else if (option == "--width") {
            options.width = parse_side(option, value);''',
     '''        } else if (option == "--width") {
            options.height = parse_side(option, value);'''),
    ('cli: file extension not checked', CLI, 'if (!is_image_file(options.output)) {',
     'if (false) {'),
    ('cli: usage errors exit with status 0', CLI,
     '''for usage.\\n";
        return 2;''',
     '''for usage.\\n";
        return 0;'''),
    ('cli: runtime failures exit with status 0', CLI,
     '''error.what() << '\\n';
        return 1;''',
     '''error.what() << '\\n';
        return 0;'''),
    ('cli: largest number rejected', CLI, 'value > high', 'value >= high'),
    ('cli: smallest number rejected', CLI, 'value < low', 'value <= low'),
    ('cli: side of 0 accepted', CLI, 'text, 1, max_image_side', 'text, 0, max_image_side'),
    ('cli: negative depth accepted', CLI, 'value, 0, max_ray_depth',
     'value, -1, max_ray_depth'),
    ('cli: depth has the limit of an image side', CLI, 'value, 0, max_ray_depth',
     'value, 0, max_image_side'),
    ('cli: --max-depth ignored', CLI,
     'options.max_depth = parse_integer(option, value, 0, max_ray_depth);',
     'parse_integer(option, value, 0, max_ray_depth);'),
    ('cli: trailing characters in a number accepted', CLI,
     'error != std::errc{} || parsed_end != end || value < low',
     'error != std::errc{} || value < low'),
    ('cli: missing folder not checked before rendering', CLI,
     'if (!folder.empty() && !std::filesystem::is_directory(folder, ignored)) {',
     'if (false) {'),
    ('cli: --help needs the other options', CLI,
     '''            options.help = true;
            return options;''',
     '''            options.help = true;
            continue;'''),
    ('cli: flat colours by default', CLI_HEADER, 'std::string integrator = "whitted";',
     'std::string integrator = "ambient";'),
    ('cli: --integrator ignored', CLI, 'options.integrator = value;',
     'static_cast<void>(value);'),
    ('cli: height option not passed to the renderer', CLI,
     '.height = options.height,', '.height = options.width,'),
    ('cli: pixel samples not passed to the renderer', CLI,
     '.samples_per_pixel = options.pixel_samples,', ''),
    ('cli: seed not passed to the renderer', CLI,
     '.seed = static_cast<std::uint64_t>(options.seed)', '.seed = 0'),
    ('cli: any number of samples accepted', CLI, 'if (samples_per_side(samples) == 0) {',
     'if (false) {'),
    ('cli: negative seed accepted', CLI, 'value, 0, std::numeric_limits<int>::max()',
     'value, -9, std::numeric_limits<int>::max()'),
    ('cli: --threads ignored', CLI,
     'options.threads = parse_integer(option, value, 1, max_threads);',
     'parse_integer(option, value, 1, max_threads);'),
    ('cli: no threads accepted', CLI, 'value, 1, max_threads', 'value, 0, max_threads'),
    ('cli: any number of threads accepted', CLI, 'value, 1, max_threads',
     'value, 1, max_image_side'),
    ('cli: one thread unless told otherwise', CLI, 'options.threads.value_or(processor_threads())',
     'options.threads.value_or(1)'),
    ('cli: depth not passed to the integrator', CLI, '.max_depth = options.max_depth, ', ''),
    ('cli: light samples not passed to the integrator', CLI,
     ', .light_samples = options.light_samples', ''),
    ('cli: sampler not passed to the renderer', CLI, '.pattern = sample_pattern(options.sampler),',
     ''),
    ('cli: --light-samples ignored', CLI, 'options.light_samples = parse_samples(option, value);',
     'parse_samples(option, value);'),
    ('cli: --sampler ignored', CLI, 'options.sampler = value;', 'static_cast<void>(value);'),
    ('cli: unknown sampler not rejected while parsing', CLI,
     'if (!contains(sample_pattern_names(), options.sampler)) {', 'if (false) {'),
    ('cli: unknown scene not rejected while parsing', CLI,
     'if (!is_scene_file(options.scene) && !contains(scene_names(), options.scene)) {',
     'if (false) {'),
    ('cli: scene files rejected', CLI, 'if (!is_scene_file(options.scene) && ', 'if ('),
    ('cli: scene file names are case-sensitive', CLI,
     'lowercase_extension(std::filesystem::path{std::string{scene}}) == ".json"',
     'std::filesystem::path{std::string{scene}}.extension() == ".json"'),
    ('cli: help printed to the error stream', CLI, 'out << usage();', 'err << usage();'),

    ('presets: shapes field of view 66 -> 65', PRESETS, '{0.0, 1.0, 0.0}, 66.0);',
     '{0.0, 1.0, 0.0}, 65.0);'),
    ('presets: ellipsoid colour changed by 0.02', PRESETS, '{0.30, 0.78, 0.82}',
     '{0.30, 0.78, 0.80}'),
    ('presets: sphere scene radius 1 -> 1.02', PRESETS, 'Vec3{0.0, 0.0, -3.0}, 1.0)',
     'Vec3{0.0, 0.0, -3.0}, 1.02)'),
    ('presets: ambient light changed by 0.01', PRESETS, '{0.75, 0.9, 1.0}', '{0.75, 0.9, 0.99}'),
    ('presets: cylinder widened by 0.02', PRESETS, 'Transform::scale({0.6, 0.8, 0.6})',
     'Transform::scale({0.62, 0.8, 0.62})'),
    ('presets: leaning ellipsoid turned by 2 degrees', PRESETS, 'Transform::rotate_z(25)',
     'Transform::rotate_z(27)'),
    ('presets: primitives background changed by 0.02', PRESETS, '{0.08, 0.10, 0.14}',
     '{0.08, 0.12, 0.14}'),
    ('presets: warm lamp moved by 0.2', PRESETS, '{-3.5, 5.0, 3.5}, .intensity = {1.00',
     '{-3.5, 5.2, 3.5}, .intensity = {1.00'),
    ('presets: cool lamp dimmed by 0.02', PRESETS, '{0.30, 0.36, 0.48}', '{0.28, 0.36, 0.48}'),
    ('presets: ellipsoid highlight dimmed', PRESETS, '.specular = 0.60', '.specular = 0.55'),
    ('presets: mirror floor dimmed', PRESETS, '.reflectivity = 0.40', '.reflectivity = 0.38'),
    ('presets: mirror ball dimmed', PRESETS, '.reflectivity = 0.70', '.reflectivity = 0.68'),
    ('presets: ellipsoid is no mirror', PRESETS, '.reflectivity = 0.15', '.reflectivity = 0.0'),
    ('presets: mirror background changed by 0.02', PRESETS, '{0.35, 0.50, 0.70}',
     '{0.35, 0.50, 0.72}'),
    ('presets: floor moved by 0.05', PRESETS, '{0.0, -1.1, -5.5}', '{0.0, -1.15, -5.5}'),

    ('vec3: cross product left-handed', VEC3,
     '''        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,''',
     '''        a.z * b.y - a.y * b.z,
        a.x * b.z - a.z * b.x,
        a.y * b.x - a.x * b.y,'''),
    ('vec3: dot product drops z', VEC3, 'return a.x * b.x + a.y * b.y + a.z * b.z;',
     'return a.x * b.x + a.y * b.y;'),
    ('vec3: normalized returns its argument', VEC3, 'return v * (1.0 / v_length);',
     'return v_length > 0.0 ? v : v;'),

    ('vec3: every direction turned to the surface', VEC3, 'height > 0.0 ? direction :',
     'height > 9.0 ? direction :'),
    ('vec3: no direction turned to the surface', VEC3, 'height > 0.0 ? direction :',
     'height > -9.0 ? direction :'),
    ('vec3: directions turned too far', VEC3, '(0.001 - height)', '(1.0 - height)'),
    ('vec3: directions not turned far enough', VEC3, '(0.001 - height)', '(0.001 - 0.5 * height)'),
    ('vec3: a mirror absorbs instead of turning back', VEC3,
     'normal * (2.0 * dot(direction, normal))', 'normal * dot(direction, normal)'),

    ('optics: refracted light goes back', OPTICS, 'ratio * cos_in - std::sqrt(',
     'ratio * cos_in + std::sqrt('),
    ('optics: refracted light goes straight on', OPTICS, 'direction * ratio +', 'direction +'),
    ('optics: light always gets past the surface', OPTICS, 'sin2_out > 1.0', 'sin2_out > 99.0'),
    ('optics: light never gets past at a flat angle', OPTICS, 'sin2_out > 1.0', 'sin2_out > 0.4'),
    ('optics: nothing is reflected where nothing gets past', OPTICS, 'return 1.0;', 'return 0.0;'),
    ('optics: only half the light is reflected', OPTICS,
     '0.5 * (across * across + along * along)', '0.5 * across * across + 0.0 * along'),
    ('optics: both kinds of light reflect the same', OPTICS,
     '0.5 * (across * across + along * along)', 'across * across + 0.0 * along'),
    ('optics: ratio upside down along the plane', OPTICS,
     '(cos_in - ratio * cos_out) / (cos_in + ratio * cos_out)',
     '(cos_out - ratio * cos_in) / (cos_out + ratio * cos_in)'),

    ('ray: no step off the surface', RAY, 'side * 1e-9 * size', '0.0 * side * size'),
    ('ray: step to the wrong side', RAY, '< 0.0 ? -1.0 : 1.0', '< 0.0 ? 1.0 : -1.0'),
    ('ray: step always outward', RAY, '< 0.0 ? -1.0 : 1.0', '< 0.0 ? 1.0 : 1.0'),
    ('ray: step ignores the size of the coordinates', RAY, 'side * 1e-9 * size',
     'side * 1e-9 + 0.0 * size'),
    ('ray: step ignores the size of x', RAY, '{1.0, std::abs(point.x), ', '{1.0, '),
    ('ray: step ignores the size of y', RAY, 'std::abs(point.y), ', ''),
    ('ray: step ignores the size of z', RAY, ', std::abs(point.z)}', '}'),
    ('ray: step forgets that a coordinate can be negative', RAY, ', std::abs(point.z)}',
     ', point.z}'),
    ('ray: step too large', RAY, 'side * 1e-9 * size', 'side * 1e-4 * size'),

    ('rng: seed ignored', RNG, 'state_ += seed;', ';'),
    ('rng: stream ignored', RNG, '(stream << 1) | 1', '(0 * stream) | 1'),
    ('rng: the numbers come from the next state', RNG, 'const std::uint64_t state = state_;',
     'const std::uint64_t state = state_ * 6364136223846793005u + increment_;'),
    ('rng: bits not rotated', RNG, 'std::rotr(shifted, static_cast<int>(state >> 59))', 'shifted'),
    ('rng: uniform numbers stop at a half', RNG, '/ 4294967296.0', '/ 8589934592.0'),
    ('rng: seeds not scrambled', RNG, 'bits ^ (bits >> 31)', 'bits'),

    ('color: product mixes channels', COLOR, 'return {a.r * b.r, a.g * b.g, a.b * b.b};',
     'return {a.r * b.r, a.g * b.b, a.b * b.g};'),
    ('color: sum drops blue', COLOR, 'return {a.r + b.r, a.g + b.g, a.b + b.b};',
     'return {a.r + b.r, a.g + b.g, a.b};'),
    ('color: += replaces instead of adding', COLOR, 'a = a + b;', 'a = b;'),
    ('color: scaling skips green', COLOR,
     'return {color.r * scale, color.g * scale, color.b * scale};',
     'return {color.r * scale, color.g, color.b * scale};'),
]


def run(command, timeout=1800):
    """Run a command quietly. Returns None when it takes too long."""
    try:
        return subprocess.run(command, capture_output=True, text=True, errors='replace',
                              timeout=timeout)
    except subprocess.TimeoutExpired:
        return None


def failed(result):
    return result is None or result.returncode != 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--work', type=pathlib.Path, default=REPO / 'build' / 'mutation',
                        help='scratch folder; it is deleted first (default build/mutation)')
    parser.add_argument('--cmake', default='cmake', help='the cmake program')
    parser.add_argument('--ctest', default='ctest', help='the ctest program')
    parser.add_argument('--config', default='Release',
                        help='configuration for generators that have several (default Release)')
    parser.add_argument('--only', default='', help='run only mutations whose name contains this')
    parser.add_argument('configure_args', nargs='*', help='extra arguments for cmake, after --')
    args = parser.parse_args()

    tree = args.work / 'tree'
    build = args.work / 'build'
    if args.work.exists():
        shutil.rmtree(args.work)
    tree.mkdir(parents=True)
    for name in ('cmake', 'scenes', 'src', 'tests'):
        shutil.copytree(REPO / name, tree / name)
    shutil.copy(REPO / 'CMakeLists.txt', tree)

    build_command = [args.cmake, '--build', str(build), '--config', args.config]
    test_command = [args.ctest, '--test-dir', str(build), '-C', args.config]

    steps = [
        # Link-time optimisation would make each build take longer.
        [args.cmake, '-S', str(tree), '-B', str(build), '-DLUMENTRACE_LTO=OFF']
        + args.configure_args,
        build_command,
        test_command,
    ]
    for step in steps:
        result = run(step)
        if failed(result):
            print('The unchanged code does not build and pass its tests:')
            print(' '.join(step))
            if result is not None:
                print((result.stdout + result.stderr)[-3000:])
            return 1
    print('unchanged code passes', flush=True)

    counts = {}
    for label, file, old, new in MUTATIONS:
        if args.only not in label:
            continue

        path = tree / file
        original = path.read_text(encoding='utf-8')
        if original.count(old) != 1:
            # The source changed. Update the mutation to match it.
            status = 'STALE'
        else:
            path.write_text(original.replace(old, new), encoding='utf-8', newline='\n')
            built = run(build_command)
            if failed(built):
                status = 'NO BUILD'
            else:
                status = 'killed' if failed(run(test_command, timeout=300)) else 'SURVIVED'
            path.write_text(original, encoding='utf-8', newline='\n')

        counts[status] = counts.get(status, 0) + 1
        print('%-9s %s' % (status, label), flush=True)

    total = sum(counts.values())
    killed = counts.get('killed', 0)
    print('%d of %d mutations killed' % (killed, total))
    for status in ('SURVIVED', 'NO BUILD', 'STALE'):
        if status in counts:
            print('%d %s' % (counts[status], status))
    return 0 if total > 0 and killed == total else 1


if __name__ == '__main__':
    sys.exit(main())
