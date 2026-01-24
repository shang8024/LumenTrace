#include "io/scene_file.h"

#include "geometry/cylinder.h"
#include "geometry/quad.h"
#include "geometry/sphere.h"
#include "io/files.h"
#include "io/image_file.h"
#include "math/transform.h"
#include "scene/texture.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lt {
namespace {

using Json = nlohmann::json;

// The textures of a file by name.
using Textures = std::map<std::string, std::shared_ptr<const Texture>>;

// A value in the file, together with the place where it is. The functions that
// read it report that place when the value is not what they expect.
class Node {
public:
    Node(const Json& value, std::string place) : value_(&value), place_(std::move(place)) {}

    [[noreturn]] void fail(const std::string& problem) const
    {
        throw std::runtime_error(place_.empty() ? problem : place_ + ": " + problem);
    }

    // This must be an object, and these are the keys it can have. Refusing any
    // other catches a misspelled one.
    void allow_keys(std::initializer_list<std::string_view> keys) const
    {
        for (const auto& [key, member] : members()) {
            if (std::find(keys.begin(), keys.end(), key) == keys.end()) {
                fail("unknown key '" + key + "'");
            }
        }
    }

    // The members of an object, by key.
    std::vector<std::pair<std::string, Node>> members() const
    {
        if (!value_->is_object()) {
            fail("expected an object");
        }
        std::vector<std::pair<std::string, Node>> result;
        for (const auto& [key, member] : value_->items()) {
            result.emplace_back(key, Node{member, place_of(key)});
        }
        return result;
    }

    // The elements of an array, in order.
    std::vector<Node> elements() const
    {
        if (!value_->is_array()) {
            fail("expected an array");
        }
        std::vector<Node> result;
        for (std::size_t i = 0; i < value_->size(); ++i) {
            result.emplace_back((*value_)[i], place_ + "[" + std::to_string(i) + "]");
        }
        return result;
    }

    // The elements of an array that has a given number of them. what says what
    // they are.
    std::vector<Node> elements(std::size_t count, const std::string& what) const
    {
        if (!value_->is_array() || value_->size() != count) {
            fail("expected " + std::to_string(count) + " " + what);
        }
        return elements();
    }

    std::optional<Node> find(const std::string& key) const
    {
        const auto member = value_->find(key);
        return member == value_->end() ? std::nullopt
                                       : std::optional{Node{*member, place_of(key)}};
    }

    Node at(const std::string& key) const
    {
        const std::optional<Node> member = find(key);
        if (!member) {
            fail("missing key '" + key + "'");
        }
        return *member;
    }

    bool is_number() const { return value_->is_number(); }

    // JSON cannot express NaN or infinity, so a number is always finite.
    double number() const
    {
        if (!is_number()) {
            fail("expected a number");
        }
        return value_->get<double>();
    }

    double number_not_negative() const
    {
        if (!is_number() || number() < 0.0) {
            fail("expected a number that is not negative");
        }
        return number();
    }

    double number_from_0_to_1() const
    {
        if (!is_number() || number() < 0.0 || number() > 1.0) {
            fail("expected a number from 0 to 1");
        }
        return number();
    }

    double number_from_1() const
    {
        if (!is_number() || number() < 1.0) {
            fail("expected a number that is at least 1");
        }
        return number();
    }

    int whole_number_from_1() const
    {
        const double largest = 10000.0;
        if (!is_number() || number() != std::floor(number()) || number() < 1.0 ||
            number() > largest) {
            fail("expected a whole number from 1 to 10000");
        }
        return static_cast<int>(number());
    }

    std::string text() const
    {
        if (!value_->is_string()) {
            fail("expected a string");
        }
        return value_->get<std::string>();
    }

    Vec3 vector() const
    {
        if (!is_three_numbers()) {
            fail("expected 3 numbers");
        }
        return {coordinate(0), coordinate(1), coordinate(2)};
    }

    Color color() const
    {
        if (!is_three_numbers() || std::min({coordinate(0), coordinate(1), coordinate(2)}) < 0.0) {
            fail("expected 3 numbers that are not negative");
        }
        return {coordinate(0), coordinate(1), coordinate(2)};
    }

private:
    std::string place_of(const std::string& key) const
    {
        return place_.empty() ? key : place_ + "." + key;
    }

    bool is_three_numbers() const
    {
        return value_->is_array() && value_->size() == 3 &&
               std::all_of(value_->begin(), value_->end(),
                           [](const Json& element) { return element.is_number(); });
    }

    double coordinate(std::size_t index) const { return (*value_)[index].get<double>(); }

    const Json* value_;
    std::string place_;
};

// Make something from a node's values. If they do not fit together, the error
// is at the node.
template <typename Make>
auto make_from(const Node& node, Make make)
{
    try {
        return make();
    } catch (const std::invalid_argument& error) {
        node.fail(error.what());
    }
}

// The one of some things that a node names. kind says what they are.
template <typename Thing>
Thing find_named(const std::map<std::string, Thing>& things, const std::string& kind,
                 const Node& name)
{
    const auto found = things.find(name.text());
    if (found == things.end()) {
        name.fail("there is no " + kind + " '" + name.text() + "'");
    }
    return found->second;
}

Camera read_camera(const Node& node)
{
    node.allow_keys({"position", "look_at", "up", "fov", "lens_radius", "focus_distance"});
    const Vec3 position = node.at("position").vector();
    const Vec3 target = node.at("look_at").vector();
    const std::optional<Node> up = node.find("up");
    const double fov = node.at("fov").number();

    // What the camera looks at is sharp, unless the file says otherwise.
    Lens lens{.focus_distance = length(target - position)};
    if (const std::optional<Node> radius = node.find("lens_radius")) {
        lens.radius = radius->number();
    }
    if (const std::optional<Node> distance = node.find("focus_distance")) {
        lens.focus_distance = distance->number();
    }
    return make_from(node, [&] {
        return Camera(position, target - position, up ? up->vector() : Vec3{0.0, 1.0, 0.0}, fov,
                      lens);
    });
}

std::shared_ptr<const Texture> read_checkerboard(const Node& node)
{
    node.allow_keys({"type", "colors", "squares"});
    const std::vector<Node> colors = node.at("colors").elements(2, "colors");
    const std::vector<Node> squares = node.at("squares").elements(2, "numbers");
    return std::make_shared<Checkerboard>(colors[0].color(), colors[1].color(),
                                          squares[0].whole_number_from_1(),
                                          squares[1].whole_number_from_1());
}

// folder is the one that the names of files start from.
std::shared_ptr<const Texture> read_image_texture(const Node& node,
                                                  const std::filesystem::path& folder)
{
    node.allow_keys({"type", "file", "repeat", "encoding"});
    double across = 1.0;
    double up = 1.0;
    if (const std::optional<Node> repeat = node.find("repeat")) {
        const std::vector<Node> numbers = repeat->elements(2, "numbers");
        across = numbers[0].number();
        up = numbers[1].number();
    }

    Encoding encoding = Encoding::srgb;
    if (const std::optional<Node> name = node.find("encoding")) {
        if (name->text() == "linear") {
            encoding = Encoding::linear;
        } else if (name->text() != "srgb") {
            name->fail("unknown encoding '" + name->text() + "'; expected srgb or linear");
        }
    }

    const Node file = node.at("file");
    const std::string name = file.text();
    const std::u8string utf8_name(name.begin(), name.end());
    const std::filesystem::path path = folder / utf8_name;
    try {
        return std::make_shared<ImageTexture>(read_image(path, encoding), across, up);
    } catch (const std::runtime_error& error) {
        file.fail(error.what());
    }
}

std::shared_ptr<const Texture> read_texture(const Node& node, const std::filesystem::path& folder)
{
    const Node type = node.at("type");
    if (type.text() == "checkerboard") {
        return read_checkerboard(node);
    }
    if (type.text() == "image") {
        return make_from(node, [&] { return read_image_texture(node, folder); });
    }
    type.fail("unknown texture '" + type.text() + "'; expected checkerboard or image");
}

Material read_material(const Node& node, const Textures& textures)
{
    node.allow_keys({"color", "texture", "alpha_map", "normal_map", "ambient", "diffuse",
                     "specular", "shininess", "reflectivity", "transparency", "ior"});
    Material material;
    if (const std::optional<Node> color = node.find("color")) {
        material.color = color->color();
    }
    if (const std::optional<Node> texture = node.find("texture")) {
        material.texture = find_named(textures, "texture", *texture);
    }
    if (const std::optional<Node> alpha_map = node.find("alpha_map")) {
        material.alpha_map = find_named(textures, "texture", *alpha_map);
    }
    if (const std::optional<Node> normal_map = node.find("normal_map")) {
        material.normal_map = find_named(textures, "texture", *normal_map);
    }
    if (const std::optional<Node> ambient = node.find("ambient")) {
        material.ambient = ambient->number_not_negative();
    }
    if (const std::optional<Node> diffuse = node.find("diffuse")) {
        material.diffuse = diffuse->number_not_negative();
    }
    if (const std::optional<Node> specular = node.find("specular")) {
        material.specular = specular->number_not_negative();
    }
    if (const std::optional<Node> shininess = node.find("shininess")) {
        material.shininess = shininess->number_not_negative();
    }
    if (const std::optional<Node> reflectivity = node.find("reflectivity")) {
        material.reflectivity = reflectivity->number_from_0_to_1();
    }
    if (const std::optional<Node> transparency = node.find("transparency")) {
        material.transparency = transparency->number_from_0_to_1();
    }
    if (const std::optional<Node> ior = node.find("ior")) {
        material.ior = ior->number_from_1();
    }

    // Allow for the rounding of shares such as 0.7 and 0.3.
    if (material.reflectivity + material.transparency > 1.0 + 1e-9) {
        node.fail("reflectivity and transparency add up to more than 1");
    }
    if (material.alpha_map && material.transparency > 0.0) {
        node.fail("glass must not have holes, so use either alpha_map or transparency");
    }
    return material;
}

// One step of a transform: an object with one key.
Transform read_transform_step(const Node& node)
{
    node.allow_keys({"translate", "scale", "rotate_x", "rotate_y", "rotate_z", "axes"});
    if (node.members().size() != 1) {
        node.fail("expected one key, such as scale or translate");
    }

    if (const std::optional<Node> offset = node.find("translate")) {
        return Transform::translate(offset->vector());
    }
    if (const std::optional<Node> factor = node.find("scale")) {
        return factor->is_number() ? Transform::scale(factor->number())
                                   : Transform::scale(factor->vector());
    }
    if (const std::optional<Node> degrees = node.find("rotate_x")) {
        return Transform::rotate_x(degrees->number());
    }
    if (const std::optional<Node> degrees = node.find("rotate_y")) {
        return Transform::rotate_y(degrees->number());
    }
    if (const std::optional<Node> degrees = node.find("rotate_z")) {
        return Transform::rotate_z(degrees->number());
    }

    const std::vector<Node> axis = node.at("axes").elements(3, "axes");
    return Transform::from_axes(axis[0].vector(), axis[1].vector(), axis[2].vector());
}

// The steps apply in the order they are written.
Transform read_transform(const Node& node)
{
    Transform total;
    for (const Node& step : node.elements()) {
        total = make_from(step, [&] { return read_transform_step(step) * total; });
    }
    return total;
}

// The transform of a light or an object, which can be left out.
Transform read_placement(const Node& node)
{
    const std::optional<Node> steps = node.find("transform");
    return steps ? read_transform(*steps) : Transform{};
}

// The colour of a light, which can be left out too.
Color read_intensity(const Node& node)
{
    const std::optional<Node> intensity = node.find("intensity");
    return intensity ? intensity->color() : Color{1.0, 1.0, 1.0};
}

PointLight read_point_light(const Node& node)
{
    node.allow_keys({"type", "position", "intensity"});
    return {.position = node.at("position").vector(), .intensity = read_intensity(node)};
}

AreaLight read_area_light(const Node& node, const Textures& textures)
{
    node.allow_keys({"type", "transform", "intensity", "texture"});
    AreaLight light{.placement = read_placement(node), .intensity = read_intensity(node)};
    if (const std::optional<Node> texture = node.find("texture")) {
        light.texture = find_named(textures, "texture", *texture);
    }
    return light;
}

void add_light(Scene& scene, const Node& node, const Textures& textures)
{
    const Node type = node.at("type");
    if (type.text() == "point") {
        scene.lights.push_back(read_point_light(node));
    } else if (type.text() == "area") {
        scene.add_panel(read_area_light(node, textures));
    } else {
        type.fail("unknown light '" + type.text() + "'; expected point or area");
    }
}

std::unique_ptr<Shape> make_shape(const Node& name, const Transform& placement)
{
    const std::string shape = name.text();
    if (shape == "sphere") {
        return std::make_unique<Sphere>(placement);
    }
    if (shape == "cylinder") {
        return std::make_unique<Cylinder>(placement);
    }
    if (shape == "quad") {
        return std::make_unique<Quad>(placement);
    }
    name.fail("unknown shape '" + shape + "'; expected sphere, cylinder or quad");
}

Scene read_scene(const Node& root, const std::filesystem::path& folder)
{
    root.allow_keys({"version", "camera", "background", "ambient_light", "textures", "materials",
                     "lights", "objects"});
    if (const Node version = root.at("version"); version.number() != 1.0) {
        version.fail("expected 1, the only version there is");
    }

    Scene scene;
    scene.camera = read_camera(root.at("camera"));
    if (const std::optional<Node> background = root.find("background")) {
        scene.background = background->color();
    }
    if (const std::optional<Node> ambient_light = root.find("ambient_light")) {
        scene.ambient_light = ambient_light->color();
    }

    Textures textures;
    if (const std::optional<Node> list = root.find("textures")) {
        for (const auto& [name, texture] : list->members()) {
            textures.emplace(name, read_texture(texture, folder));
        }
    }

    if (const std::optional<Node> lights = root.find("lights")) {
        for (const Node& light : lights->elements()) {
            add_light(scene, light, textures);
        }
    }

    std::map<std::string, Material> materials;
    if (const std::optional<Node> list = root.find("materials")) {
        for (const auto& [name, material] : list->members()) {
            materials.emplace(name, read_material(material, textures));
        }
    }

    for (const Node& object : root.at("objects").elements()) {
        object.allow_keys({"shape", "material", "transform"});
        const Material material = find_named(materials, "material", object.at("material"));
        scene.add(make_shape(object.at("shape"), read_placement(object)), material);
    }
    return scene;
}

// What a JSON error says, without the code in square brackets it starts with.
std::string plain_message(const Json::exception& error)
{
    const std::string message = error.what();
    const std::size_t code_end = message.find("] ");
    return code_end == std::string::npos ? message : message.substr(code_end + 2);
}

}  // namespace

Scene load_scene(const std::filesystem::path& path)
{
    const std::string text = read_file(path);
    try {
        const Json json = Json::parse(text);
        return read_scene(Node{json, ""}, path.parent_path());
    } catch (const Json::exception& error) {
        throw std::runtime_error(path.string() + ": " + plain_message(error));
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

}  // namespace lt
