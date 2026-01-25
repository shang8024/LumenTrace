#include "support.h"

#include "image/srgb.h"
#include "io/png.h"
#include "io/ppm.h"
#include "io/scene_file.h"
#include "math/ray.h"
#include "render/integrator.h"
#include "render/renderer.h"

#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace lt;
using test::nearly_equal;

namespace {

// A scene file with some of everything. Most tests change one part of it.
const std::string whole_file = R"({
  "version": 1,
  "camera": {"position": [1, 2, 8], "look_at": [1, 2, 0], "up": [1, 0, 0], "fov": 90},
  "background": [0.1, 0.2, 0.3],
  "ambient_light": [0.4, 0.5, 0.6],
  "materials": {
    "red": {"color": [0.9, 0.1, 0.2], "ambient": 0.3, "diffuse": 0.7, "specular": 0.5,
            "shininess": 40, "reflectivity": 0.25},
    "plain": {}
  },
  "lights": [
    {"type": "point", "position": [2, 5, 3], "intensity": [0.8, 0.7, 1.5]},
    {"type": "point", "position": [-2, 6, 4]}
  ],
  "objects": [
    {"shape": "sphere", "material": "red", "transform": [{"scale": 2}]},
    {"shape": "cylinder", "material": "plain"},
    {"shape": "quad", "material": "red", "transform": [{"rotate_x": -90}]}
  ]
})";

Scene load_text(const std::string& text)
{
    const std::filesystem::path path = test::output_path("scene.json");
    test::write_file(path, text);
    return load_scene(path);
}

// The error that loading this text gives, without the file name in front.
// Empty when the text loads.
std::string load_error(const std::string& text)
{
    const std::string file = test::output_path("scene.json").string() + ": ";
    try {
        static_cast<void>(load_text(text));
    } catch (const std::runtime_error& error) {
        const std::string message = error.what();
        CHECK(message.starts_with(file));
        return message.substr(file.size());
    }
    return "";
}

// The whole file with a piece of text, which must be in it once, replaced.
std::string changed(const std::string& old_text, const std::string& new_text)
{
    std::string text = whole_file;
    const std::size_t position = text.find(old_text);
    REQUIRE(position != std::string::npos);
    REQUIRE(text.find(old_text, position + 1) == std::string::npos);
    return text.replace(position, old_text.size(), new_text);
}

std::string error_after(const std::string& old_text, const std::string& new_text)
{
    return load_error(changed(old_text, new_text));
}

// The whole file with a texture, which covers the cylinder. key is the one of its
// material that names the texture.
std::string textured(const std::string& texture, const std::string& key = "texture")
{
    std::string text = changed(R"("plain": {})", R"("plain": {")" + key + R"(": "a"})");
    return text.insert(text.find(R"("materials")"), R"("textures": {"a": )" + texture + "}, ");
}

// The colours of that texture at some places from left to right, at one height.
// Each colour is one of red, green, blue and white, and becomes one letter.
std::string texture_letters(const std::string& texture, double v, std::initializer_list<double> us)
{
    const Scene scene = load_text(textured(texture));
    REQUIRE(scene.objects.at(1).material.texture != nullptr);
    std::string letters;
    for (const double u : us) {
        const Color color = scene.objects.at(1).material.texture->at({u, v});
        letters += color.r > 0.99 ? (color.g > 0.99 ? 'w' : 'r') : (color.g > 0.99 ? 'g' : 'b');
    }
    return letters;
}

// An image with red and green at the top, and blue and white at the bottom.
Image four_colors()
{
    Image image(2, 2);
    image.at(0, 0) = {1, 0, 0};
    image.at(1, 0) = {0, 1, 0};
    image.at(0, 1) = {0, 0, 1};
    image.at(1, 1) = {1, 1, 1};
    return image;
}

// How far along a ray an object is, when the object is placed by these steps.
// Negative for a miss.
double distance(const std::string& shape, const std::string& steps, const Ray& ray)
{
    const Scene scene =
        load_text(changed(R"({"shape": "cylinder", "material": "plain"})",
                          R"({"shape": ")" + shape + R"(", "material": "plain", "transform": )" +
                              steps + "}"));
    const std::optional<Hit> hit = scene.objects.at(1).shape->intersect(ray, 0.0, 1000.0);
    return hit ? hit->t : -1.0;
}

}  // namespace

TEST_CASE("scene file: every part of a file gets into the scene")
{
    const Scene scene = load_text(whole_file);
    CHECK_COLOR(scene.background, 0.1, 0.2, 0.3);
    CHECK_COLOR(scene.ambient_light, 0.4, 0.5, 0.6);

    // The camera is on its side: +x is up, so -y is on the right.
    const Ray center = scene.camera.ray_at(0, 0);
    CHECK(nearly_equal(center.origin, {1, 2, 8}, 0.0));
    CHECK(nearly_equal(center.direction, {0, 0, -1}, 1e-15));
    CHECK(nearly_equal(scene.camera.ray_at(0, 1).direction, normalized({1, 0, -1}), 1e-15));
    CHECK(nearly_equal(scene.camera.ray_at(1, 0).direction, normalized({0, -1, -1}), 1e-15));

    REQUIRE(scene.lights.size() == 2);
    CHECK(nearly_equal(scene.lights[0].position, {2, 5, 3}, 0.0));
    CHECK_COLOR(scene.lights[0].intensity, 0.8, 0.7, 1.5);
    CHECK(nearly_equal(scene.lights[1].position, {-2, 6, 4}, 0.0));

    REQUIRE(scene.objects.size() == 3);
    for (const std::size_t index : {std::size_t{0}, std::size_t{2}}) {
        const Material& red = scene.objects[index].material;
        CHECK_COLOR(red.color, 0.9, 0.1, 0.2);
        CHECK_NEAR(red.ambient, 0.3, 0.0);
        CHECK_NEAR(red.diffuse, 0.7, 0.0);
        CHECK_NEAR(red.specular, 0.5, 0.0);
        CHECK_NEAR(red.shininess, 40.0, 0.0);
        CHECK_NEAR(red.reflectivity, 0.25, 0.0);
    }

    // The sphere has radius 2. The cylinder is as wide as it is high. The quad
    // lies flat and faces up.
    const Ray down{{0.5, 9, 0.5}, {0, -1, 0}};
    const auto hit = [&](std::size_t index, const Ray& ray) {
        const std::optional<Hit> found = scene.objects[index].shape->intersect(ray, 0.0, 100.0);
        REQUIRE(found.has_value());
        return *found;
    };
    CHECK_NEAR(hit(0, {{0, 9, 0}, {0, -1, 0}}).t, 7.0, 1e-12);
    CHECK_NEAR(hit(1, down).t, 8.0, 1e-12);
    CHECK_NEAR(hit(2, down).t, 9.0, 1e-12);
    CHECK(nearly_equal(hit(2, down).normal, {0, 1, 0}, 1e-12));
}

TEST_CASE("scene file: what is left out has a default")
{
    const Scene scene = load_text(R"({
        "version": 1,
        "camera": {"position": [0, 0, 5], "look_at": [0, 0, 0], "fov": 60},
        "materials": {"plain": {}},
        "lights": [{"type": "point", "position": [0, 5, 0]}],
        "objects": [{"shape": "sphere", "material": "plain"}]
    })");
    CHECK_COLOR(scene.background, 0, 0, 0);
    CHECK_COLOR(scene.ambient_light, 1, 1, 1);
    CHECK(scene.camera.ray_at(0, 1).direction.y > 0.1);  // +y is up.
    CHECK_COLOR(scene.lights.at(0).intensity, 1, 1, 1);

    const Material& plain = scene.objects.at(0).material;
    CHECK_COLOR(plain.color, 1, 1, 1);
    CHECK_NEAR(plain.ambient, 1.0, 0.0);
    CHECK_NEAR(plain.diffuse, 0.0, 0.0);
    CHECK_NEAR(plain.specular, 0.0, 0.0);
    CHECK_NEAR(plain.reflectivity, 0.0, 0.0);

    const Scene empty = load_text(R"({"version": 1, "objects": [],
        "camera": {"position": [0, 0, 5], "look_at": [0, 0, 0], "fov": 60}})");
    CHECK(empty.objects.empty());
    CHECK(empty.lights.empty());
}

TEST_CASE("scene file: a camera can have a lens")
{
    const auto camera_with = [](const std::string& keys) {
        return load_text(R"({"version": 1, "objects": [], "camera":
            {"position": [0, 0, 5], "look_at": [0, 0, 1], "fov": 60)" + keys + "}}").camera;
    };
    // The direction from the right edge of the lens to what is sharp in the middle.
    const auto direction = [](const Camera& camera) {
        return camera.ray_at(0.0, 0.0, 1.0, {1.0, 0.0}).direction;
    };

    const Camera focused = camera_with(R"(, "lens_radius": 0.5, "focus_distance": 2)");
    CHECK(focused.has_lens());
    CHECK(nearly_equal(focused.ray_at(0.0, 0.0, 1.0, {1.0, 0.0}).origin, {0.5, 0, 5}, 1e-15));
    CHECK(nearly_equal(direction(focused), normalized({-0.5, 0, -2}), 1e-15));

    // Otherwise what it looks at is sharp.
    const Camera plain = camera_with(R"(, "lens_radius": 0.5)");
    CHECK(nearly_equal(direction(plain), normalized({-0.5, 0, -4}), 1e-15));
    CHECK(!camera_with(R"(, "focus_distance": 2)").has_lens());
    CHECK(!camera_with("").has_lens());
}

TEST_CASE("scene file: an area light is a light and an object")
{
    const std::string lamps = R"({"type": "area", "transform": [{"scale": 3}, {"rotate_x": 90}],
        "intensity": [0.5, 0.6, 0.7], "texture": "a"}, {"type": "area"},
        {"type": "point", "position": [-2, 6, 4]})";
    std::string text = textured(R"({"type": "checkerboard", "squares": [1, 1],
                                    "colors": [[1, 0, 0], [0, 1, 0]]})");
    const std::string point_light = R"({"type": "point", "position": [-2, 6, 4]})";
    text.replace(text.find(point_light), point_light.size(), lamps);

    const Scene scene = load_text(text);
    CHECK(scene.lights.size() == 2);
    REQUIRE(scene.area_lights.size() == 2);
    REQUIRE(scene.objects.size() == 5);

    const AreaLight& light = scene.area_lights[0];
    CHECK(nearly_equal(light.placement.point_to_world({1, 1, 0}), {3, 0, 3}, 1e-12));
    CHECK_COLOR(light.intensity, 0.5, 0.6, 0.7);
    REQUIRE(light.texture != nullptr);
    CHECK_COLOR(light.texture->at({0.5, 0.5}), 1, 0, 0);

    // It faces down.
    int panels = 0;
    for (const SceneObject& object : scene.objects) {
        panels += object.material.emission.b == 0.7 ? 1 : 0;
        if (object.material.emission.b == 0.7) {
            CHECK(object.shape->intersect({{2.9, -1, 2.9}, {0, 1, 0}}, 0.0, 9.0)->front_face);
            CHECK(object.material.texture == light.texture);
        }
    }
    CHECK(panels == 1);

    const AreaLight& plain = scene.area_lights[1];
    CHECK(nearly_equal(plain.placement.point_to_world({1, 1, 0}), {1, 1, 0}, 0.0));
    CHECK_COLOR(plain.intensity, 1, 1, 1);
    CHECK(plain.texture == nullptr);
}

TEST_CASE("scene file: a transform's steps apply in the order they are written")
{
    const Ray forward{{0, 0, 0}, {0, 0, -1}};
    const std::string scale_then_move = R"([{"scale": 2}, {"translate": [0, 0, -9]}])";
    const std::string move_then_scale = R"([{"translate": [0, 0, -9]}, {"scale": 2}])";
    CHECK_NEAR(distance("sphere", scale_then_move, forward), 7.0, 1e-12);
    CHECK_NEAR(distance("sphere", move_then_scale, forward), 16.0, 1e-12);
    CHECK_NEAR(distance("sphere", "[]", {{0, 0, 4}, {0, 0, -1}}), 3.0, 1e-12);
}

TEST_CASE("scene file: each kind of step does what its name says")
{
    // A ball five units along one axis, turned a quarter onto another.
    const auto turned = [](const std::string& from, const std::string& turn, Vec3 to) {
        const std::string steps = R"([{"translate": )" + from + R"(}, {")" + turn + R"(": 90}])";
        return distance("sphere", steps, {{0, 0, 0}, to});
    };
    CHECK_NEAR(turned("[0, 5, 0]", "rotate_x", {0, 0, 1}), 4.0, 1e-12);
    CHECK_NEAR(turned("[0, 0, 5]", "rotate_y", {1, 0, 0}), 4.0, 1e-12);
    CHECK_NEAR(turned("[5, 0, 0]", "rotate_z", {0, 1, 0}), 4.0, 1e-12);

    const std::string uneven = R"([{"scale": [1, 2, 3]}])";
    CHECK_NEAR(distance("sphere", uneven, {{9, 0, 0}, {-1, 0, 0}}), 8.0, 1e-12);
    CHECK_NEAR(distance("sphere", uneven, {{0, 9, 0}, {0, -1, 0}}), 7.0, 1e-12);
    CHECK_NEAR(distance("sphere", uneven, {{0, 0, 9}, {0, 0, -1}}), 6.0, 1e-12);

    // A parallelogram whose top leans to the right.
    const std::string leaning = R"([{"axes": [[2, 0, 0], [1, 1, 0], [0, 0, 1]]}])";
    CHECK_NEAR(distance("quad", leaning, {{2.8, 0.9, 5}, {0, 0, -1}}), 5.0, 1e-12);
    CHECK_NEAR(distance("quad", leaning, {{2.8, -0.9, 5}, {0, 0, -1}}), -1.0, 0.0);
}

TEST_CASE("scene file: a material can be glass")
{
    const auto load_plain = [](const std::string& plain) {
        return load_text(changed(R"("plain": {})", R"("plain": )" + plain)).objects.at(1).material;
    };
    CHECK_NEAR(load_plain("{}").transparency, 0.0, 0.0);
    CHECK_NEAR(load_plain("{}").ior, 1.5, 0.0);

    const Material diamond = load_plain(R"({"transparency": 0.75, "ior": 2.4})");
    CHECK_NEAR(diamond.transparency, 0.75, 0.0);
    CHECK_NEAR(diamond.ior, 2.4, 0.0);
}

TEST_CASE("scene file: glass that cannot be is reported with its place")
{
    const auto error_with = [](const std::string& plain) {
        return error_after(R"("plain": {})", R"("plain": )" + plain);
    };
    CHECK(error_with(R"({"transparency": 1, "ior": 1})").empty());
    CHECK(error_with(R"({"transparency": 1.1})") ==
          "materials.plain.transparency: expected a number from 0 to 1");
    CHECK(error_with(R"({"ior": 0.9})") ==
          "materials.plain.ior: expected a number that is at least 1");
    CHECK(error_with(R"({"ior": "glass"})") ==
          "materials.plain.ior: expected a number that is at least 1");
    CHECK(error_with(R"({"reflectivity": 0.6, "transparency": 0.5})") ==
          "materials.plain: reflectivity and transparency add up to more than 1");
    for (const std::string shares : {"0.1 0.9", "0.2 0.8", "0.3 0.7", "0.4 0.6"}) {
        CHECK(error_with(R"({"reflectivity": )" + shares.substr(0, 3) + R"(, "transparency": )" +
                         shares.substr(4) + "}")
                  .empty());
    }
}

TEST_CASE("scene file: a checkerboard covers the objects that use it")
{
    const std::string board =
        R"({"type": "checkerboard", "colors": [[1, 0, 0], [0, 0, 1]], "squares": [3, 2]})";
    CHECK(texture_letters(board, 0.25, {0.1, 0.5, 0.9}) == "rbr");
    CHECK(texture_letters(board, 0.75, {0.1, 0.5, 0.9}) == "brb");

    const Scene scene = load_text(textured(board));
    CHECK(scene.objects.at(0).material.texture == nullptr);
}

TEST_CASE("scene file: an image covers the objects that use it")
{
    // The centres of the image's pixels are a quarter from its edges.
    write_png(test::output_path("texture.png"), four_colors());
    const std::string once = R"({"type": "image", "file": "texture.png"})";
    CHECK(texture_letters(once, 0.75, {0.25, 0.75}) == "rg");
    CHECK(texture_letters(once, 0.25, {0.25, 0.75}) == "bw");

    const std::string twice = R"({"type": "image", "file": "texture.png", "repeat": [2, 1]})";
    CHECK(texture_letters(twice, 0.75, {0.125, 0.375, 0.625, 0.875}) == "rgrg");
    CHECK(texture_letters(twice, 0.25, {0.125, 0.375, 0.625, 0.875}) == "bwbw");

    write_ppm(test::output_path("texture.ppm"), four_colors());
    CHECK(texture_letters(R"({"type": "image", "file": "texture.ppm"})", 0.75, {0.25, 0.75}) ==
          "rg");
}

TEST_CASE("scene file: an image can hold values and not colours")
{
    Image gray(1, 1);
    gray.at(0, 0) = {0.5, 0.5, 0.5};  // The byte on the sRGB curve is 188.
    write_png(test::output_path("gray.png"), gray);
    const auto value_with = [](const std::string& keys) {
        const Scene scene =
            load_text(textured(R"({"type": "image", "file": "gray.png")" + keys + "}"));
        return scene.objects.at(1).material.texture->at({0.5, 0.5}).r;
    };
    CHECK_NEAR(value_with(""), srgb_to_linear(188 / 255.0), 1e-12);
    CHECK_NEAR(value_with(R"(, "encoding": "srgb")"), srgb_to_linear(188 / 255.0), 1e-12);
    CHECK_NEAR(value_with(R"(, "encoding": "linear")"), 188 / 255.0, 1e-12);
}

TEST_CASE("scene file: a material can have holes")
{
    const std::string board =
        R"({"type": "checkerboard", "colors": [[1, 1, 1], [0.25, 0, 0]], "squares": [2, 1]})";
    const Scene scene = load_text(textured(board, "alpha_map"));
    const Material& holes = scene.objects.at(1).material;
    CHECK(holes.texture == nullptr);
    CHECK_NEAR(holes.alpha_at({0.2, 0.5}), 1.0, 0.0);
    CHECK_NEAR(holes.alpha_at({0.7, 0.5}), 0.25, 0.0);
    CHECK_NEAR(scene.objects.at(0).material.alpha_at({0.7, 0.5}), 1.0, 0.0);

    CHECK(error_after(R"("plain": {})", R"("plain": {"alpha_map": "b"})") ==
          "materials.plain.alpha_map: there is no texture 'b'");
    std::string glass = textured(board, "alpha_map");
    glass.replace(glass.find(R"("alpha_map")"), 0, R"("transparency": 0.5, )");
    CHECK(load_error(glass) ==
          "materials.plain: glass must not have holes, so use either alpha_map or transparency");
}

TEST_CASE("scene file: a material can have a normal map")
{
    const std::string board = R"({"type": "checkerboard", "squares": [1, 1],
                                  "colors": [[0.8, 0.5, 0.9], [0, 0, 0]]})";
    const Scene scene = load_text(textured(board, "normal_map"));
    REQUIRE(scene.objects.at(1).material.normal_map != nullptr);
    CHECK_COLOR(scene.objects.at(1).material.normal_map->at({0.5, 0.5}), 0.8, 0.5, 0.9);
    CHECK(scene.objects.at(0).material.normal_map == nullptr);
    CHECK(error_after(R"("plain": {})", R"("plain": {"normal_map": "b"})") ==
          "materials.plain.normal_map: there is no texture 'b'");
}

TEST_CASE("scene file: the name of an image starts from the scene file's folder")
{
    std::filesystem::create_directories(test::output_path("folder"));
    write_png(test::output_path("folder/texture-inside.png"), four_colors());
    CHECK(texture_letters(R"({"type": "image", "file": "folder/texture-inside.png"})", 0.75,
                          {0.25, 0.75}) == "rg");

    // The character is written by its number in the file too.
    write_png(test::output_path("") / u8"texture-\u56fe.png", four_colors());
    CHECK(texture_letters("{\"type\": \"image\", \"file\": \"texture-\\u56fe.png\"}", 0.75,
                          {0.25, 0.75}) == "rg");
}

TEST_CASE("scene file: a texture with a mistake is reported with its place")
{
    const auto error_with = [](const std::string& texture) {
        return load_error(textured(texture));
    };
    CHECK(error_with("3") == "textures.a: missing key 'type'");
    CHECK(error_with(R"({"file": "texture.png"})") == "textures.a: missing key 'type'");
    CHECK(error_with(R"({"type": "marble"})") ==
          "textures.a.type: unknown texture 'marble'; expected checkerboard or image");
    CHECK(error_after(R"("plain": {})", R"("plain": {"texture": "b"})") ==
          "materials.plain.texture: there is no texture 'b'");

    const auto board = [&](const std::string& rest) {
        return error_with(R"({"type": "checkerboard", )" + rest + "}");
    };
    const std::string colors = R"("colors": [[1, 0, 0], [0, 0, 1]], )";
    const std::string whole = "textures.a.squares[1]: expected a whole number from 1 to 10000";
    CHECK(board(colors + R"("squares": [1, 10000])").empty());
    CHECK(board(colors + R"("squares": [8, 0])") == whole);
    CHECK(board(colors + R"("squares": [8, 10001])") == whole);
    CHECK(board(colors + R"("squares": [8, 2.5])") == whole);
    CHECK(board(colors + R"("squares": [8, "8"])") == whole);
    CHECK(board(colors + R"("squares": [8])") == "textures.a.squares: expected 2 numbers");
    CHECK(board(colors + R"("squares": [8, 8, 8])") == "textures.a.squares: expected 2 numbers");
    CHECK(board(colors + R"("squares": 8)") == "textures.a.squares: expected 2 numbers");
    CHECK(board(colors + R"("squares": [8, 8], "file": "a.png")") ==
          "textures.a: unknown key 'file'");
    CHECK(board(R"("squares": [8, 8])") == "textures.a: missing key 'colors'");
    CHECK(board(R"("colors": [1, 0, 0], "squares": [8, 8])") ==
          "textures.a.colors: expected 2 colors");
    CHECK(board(R"("colors": [[1, 0, 0], [0, 0]], "squares": [8, 8])") ==
          "textures.a.colors[1]: expected 3 numbers that are not negative");

    write_png(test::output_path("texture.png"), four_colors());
    test::write_file(test::output_path("broken.png"), "not an image");
    const auto image = [&](const std::string& rest) {
        return error_with(R"({"type": "image", )" + rest + "}");
    };
    CHECK(image(R"("file": "texture.png", "repeat": [0.5, 10000])").empty());
    CHECK(image(R"("repeat": [1, 1])") == "textures.a: missing key 'file'");
    CHECK(image(R"("file": "texture.png", "squares": [8, 8])") ==
          "textures.a: unknown key 'squares'");
    CHECK(image(R"("file": "texture.png", "repeat": [0, 1])") ==
          "textures.a: A texture must repeat more than 0 and at most 10000 times");
    CHECK(image(R"("file": "texture.png", "repeat": 2)") ==
          "textures.a.repeat: expected 2 numbers");
    CHECK(image(R"("file": "texture.png", "repeat": [2, "2"])") ==
          "textures.a.repeat[1]: expected a number");
    CHECK(image(R"("file": "texture.png", "encoding": "gamma")") ==
          "textures.a.encoding: unknown encoding 'gamma'; expected srgb or linear");
    CHECK(image(R"("file": "texture.jpg")").ends_with("texture.jpg: unsupported image format"));
    for (const std::string file : {"no-such.png", "broken.png"}) {
        const std::string error = image(R"("file": ")" + file + "\"");
        CHECK(error.starts_with("textures.a.file: "));
        CHECK(error.find(file) != std::string::npos);
    }
}

TEST_CASE("scene file: a key that is missing is reported with its place")
{
    CHECK(error_after(R"("version": 1,)", "") == "missing key 'version'");
    CHECK(load_error(R"({"version": 1, "objects": []})") == "missing key 'camera'");
    CHECK(error_after(R"("position": [1, 2, 8], )", "") == "camera: missing key 'position'");
    CHECK(error_after(R"("look_at": [1, 2, 0], )", "") == "camera: missing key 'look_at'");
    CHECK(error_after(R"(, "fov": 90)", "") == "camera: missing key 'fov'");
    CHECK(error_after(R"("position": [2, 5, 3], )", "") == "lights[0]: missing key 'position'");
    CHECK(error_after(R"("type": "point", "position": [-2)", R"("position": [-2)") ==
          "lights[1]: missing key 'type'");
    CHECK(error_after(R"("shape": "quad", )", "") == "objects[2]: missing key 'shape'");
    CHECK(error_after(R"(, "material": "plain")", "") == "objects[1]: missing key 'material'");
    CHECK(load_error(R"({"version": 1, "camera": {"position": [0, 0, 1], "look_at": [0, 0, 0],
                         "fov": 60}})") == "missing key 'objects'");
}

TEST_CASE("scene file: a key that is not known is reported with its place")
{
    CHECK(error_after(R"("background")", R"("backgruond")") == "unknown key 'backgruond'");
    CHECK(error_after(R"("fov")", R"("zoom")") == "camera: unknown key 'zoom'");
    CHECK(error_after(R"("shininess")", R"("shine")") == "materials.red: unknown key 'shine'");
    CHECK(error_after(R"("intensity")", R"("color")") == "lights[0]: unknown key 'color'");
    CHECK(error_after(R"("plain"})", R"("plain", "scale": 2})") ==
          "objects[1]: unknown key 'scale'");
    CHECK(error_after(R"("rotate_x")", R"("rotate")") ==
          "objects[2].transform[0]: unknown key 'rotate'");
}

TEST_CASE("scene file: a value of the wrong kind is reported with its place")
{
    CHECK(load_error("[]") == "expected an object");
    CHECK(error_after(R"("version": 1)", R"("version": 2)") ==
          "version: expected 1, the only version there is");
    CHECK(error_after(R"("version": 1)", R"("version": "1")") == "version: expected a number");
    CHECK(error_after("[1, 2, 8]", "[1, 2]") == "camera.position: expected 3 numbers");
    CHECK(error_after("[1, 2, 8]", R"([1, 2, "8"])") == "camera.position: expected 3 numbers");
    CHECK(error_after("[1, 2, 8]", "7") == "camera.position: expected 3 numbers");
    CHECK(error_after(R"("fov": 90)", R"("fov": null)") == "camera.fov: expected a number");
    CHECK(error_after(R"("plain": {})", R"("plain": 3)") ==
          "materials.plain: expected an object");
    CHECK(error_after(R"("type": "point", "position": [2)", R"("type": 7, "position": [2)") ==
          "lights[0].type: expected a string");
    CHECK(error_after(R"("type": "point", "position": [2)", R"("type": "sun", "position": [2)") ==
          "lights[0].type: unknown light 'sun'; expected point or area");
    CHECK(error_after(R"("quad")", R"("cube")") ==
          "objects[2].shape: unknown shape 'cube'; expected sphere, cylinder or quad");
    CHECK(error_after(R"("material": "plain")", R"("material": "blue")") ==
          "objects[1].material: there is no material 'blue'");
    CHECK(error_after(R"([{"scale": 2}])", R"({"scale": 2})") ==
          "objects[0].transform: expected an array");
    CHECK(error_after(R"({"scale": 2})", R"({"scale": [1, 2]})") ==
          "objects[0].transform[0].scale: expected 3 numbers");
    CHECK(error_after(R"({"scale": 2})", R"({"scale": 2, "rotate_y": 9})") ==
          "objects[0].transform[0]: expected one key, such as scale or translate");
    CHECK(error_after(R"({"scale": 2})", "{}") ==
          "objects[0].transform[0]: expected one key, such as scale or translate");
    CHECK(error_after(R"({"scale": 2})", R"({"axes": [[1, 0, 0], [0, 1, 0]]})") ==
          "objects[0].transform[0].axes: expected 3 axes");
    CHECK(error_after(R"({"scale": 2})", R"({"axes": [[1, 0, 0], [0, 1], [0, 0, 1]]})") ==
          "objects[0].transform[0].axes[1]: expected 3 numbers");
}

TEST_CASE("scene file: a number out of range is reported with its place")
{
    const std::string colors = "expected 3 numbers that are not negative";
    CHECK(error_after("[0.1, 0.2, 0.3]", "[0.1, -0.2, 0.3]") == "background: " + colors);
    CHECK(error_after("[0.4, 0.5, 0.6]", "[0.4, 0.5, -1]") == "ambient_light: " + colors);
    CHECK(error_after("[0.9, 0.1, 0.2]", "[-0.9, 0.1, 0.2]") == "materials.red.color: " + colors);
    CHECK(error_after("[0.8, 0.7, 1.5]", "[0.8, 0.7]") == "lights[0].intensity: " + colors);

    const std::string shares = "expected a number that is not negative";
    CHECK(error_after(R"("ambient": 0.3)", R"("ambient": -0.3)") ==
          "materials.red.ambient: " + shares);
    CHECK(error_after(R"("diffuse": 0.7)", R"("diffuse": -0.7)") ==
          "materials.red.diffuse: " + shares);
    CHECK(error_after(R"("specular": 0.5)", R"("specular": "0.5")") ==
          "materials.red.specular: " + shares);
    CHECK(error_after(R"("shininess": 40)", R"("shininess": -40)") ==
          "materials.red.shininess: " + shares);

    for (const std::string reflectivity : {"-0.1", "1.1", "true"}) {
        CHECK(error_after(R"("reflectivity": 0.25)", R"("reflectivity": )" + reflectivity) ==
              "materials.red.reflectivity: expected a number from 0 to 1");
    }
    for (const std::string reflectivity : {"0", "1"}) {
        CHECK(error_after(R"("reflectivity": 0.25)", R"("reflectivity": )" + reflectivity)
                  .empty());
    }

    CHECK(error_after(R"("fov": 90)", R"("fov": 180)")
              .starts_with("camera: Camera field of view must be between"));
    CHECK(error_after(R"("up": [1, 0, 0])", R"("up": [0, 0, 2])").starts_with("camera: Camera"));
    CHECK(error_after(R"("fov": 90)", R"("fov": 90, "lens_radius": -1)")
              .starts_with("camera: Camera lens radius must be"));
    CHECK(error_after(R"("fov": 90)", R"("fov": 90, "focus_distance": 0)")
              .starts_with("camera: Camera focus distance must be"));
    CHECK(error_after(R"("look_at": [1, 2, 0])", R"("look_at": [1, 2, 8])")
              .starts_with("camera: Camera position, forward and up must be"));
    CHECK(error_after(R"({"scale": 2})", R"({"rotate_y": 9}, {"scale": 0})") ==
          "objects[0].transform[1]: Transform must be finite and invertible");
}

TEST_CASE("scene file: text that is not JSON is reported with its line")
{
    CHECK(load_error("").starts_with("parse error at line 1, column 1"));
    CHECK(load_error("{\n  \"version\": 1,\n  oops\n}").starts_with("parse error at line 3"));
    CHECK(!error_after(R"("fov": 90)", R"("fov": 1e999)").empty());  // Too large for a double.

    // A file that stops early, in many places.
    for (std::size_t length = 0; length < whole_file.size(); length += 9) {
        CHECK(!load_error(whole_file.substr(0, length)).empty());
    }

    // Nested so deeply that a function that calls itself would run out of stack.
    CHECK(!load_error(std::string(200000, '[')).empty());
    const std::string nested = std::string(200000, '[') + std::string(200000, ']');
    CHECK(error_after("[1, 2, 8]", nested) == "camera.position: expected 3 numbers");
}

TEST_CASE("scene file: the files in the scenes folder match their reference images")
{
    const struct {
        std::string_view file;
        std::string_view integrator;
        std::string_view golden;
        int samples = 1;
    } scenes[] = {
        {"sphere.json", "ambient", "sphere-64.ppm"},
        {"shapes.json", "ambient", "shapes-64.ppm"},
        {"primitives.json", "normals", "primitives-normals-64.ppm"},
        {"primitives.json", "ambient", "primitives-64.ppm"},
        {"lights.json", "phong", "lights-phong-64.ppm"},
        {"mirror.json", "whitted", "mirror-whitted-64.ppm"},
        {"textures.json", "whitted", "textures-whitted-64.ppm"},
        {"glass.json", "whitted", "glass-whitted-64.ppm"},
        {"soft-shadows.json", "whitted", "soft-shadows-whitted-64.ppm"},
        {"depth-of-field.json", "whitted", "depth-of-field-whitted-16-samples-64.ppm", 16},
        {"maps.json", "whitted", "maps-whitted-64.ppm"},
    };
    for (const auto& [file, integrator, golden, samples] : scenes) {
        const Scene scene = load_scene(test::scene_path(file));
        CHECK_GOLDEN(render(scene, *make_integrator(integrator),
                            {.width = 64, .height = 64, .samples_per_pixel = samples}),
                     golden);
    }
}

TEST_CASE("scene file: a file that cannot be opened is an error")
{
    CHECK_THROWS_AS(load_scene(test::output_path("no-such-scene.json")), std::runtime_error);
}
