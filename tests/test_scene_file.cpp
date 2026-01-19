#include "support.h"

#include "io/scene_file.h"
#include "math/ray.h"
#include "render/integrator.h"
#include "render/renderer.h"

#include <cstddef>
#include <filesystem>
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
          "lights[0].type: unknown light 'sun'; expected point");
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

TEST_CASE("scene file: the files for the built-in scenes give the same images")
{
    const struct {
        std::string_view file;
        std::string_view integrator;
        std::string_view golden;
    } scenes[] = {
        {"sphere.json", "ambient", "sphere-64.ppm"},
        {"shapes.json", "ambient", "shapes-64.ppm"},
        {"primitives.json", "normals", "primitives-normals-64.ppm"},
        {"primitives.json", "ambient", "primitives-64.ppm"},
        {"lights.json", "phong", "lights-phong-64.ppm"},
        {"mirror.json", "whitted", "mirror-whitted-64.ppm"},
    };
    for (const auto& [file, integrator, golden] : scenes) {
        const Scene scene = load_scene(test::scene_path(file));
        CHECK_GOLDEN(render(scene, *make_integrator(integrator), {.width = 64, .height = 64}),
                     golden);
    }
}

TEST_CASE("scene file: a file that cannot be opened is an error")
{
    CHECK_THROWS_AS(load_scene(test::output_path("no-such-scene.json")), std::runtime_error);
}
