#include "io/scene_file.h"

#include "core/transform.h"
#include "io/files.h"
#include "io/image_file.h"
#include "scene/shape.h"
#include "scene/texture.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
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

using Textures = std::map<std::string, std::shared_ptr<const Texture>>;

// A value in the file, together with the place where it is. The functions that
// read it report that place when the value is not what they expect.
class JsonNode {
public:
    JsonNode(const Json& value, std::string place) : value_(&value), place_(std::move(place)) {}

    [[noreturn]] void fail(const std::string& problem) const
    {
        throw std::runtime_error(place_.empty() ? problem : place_ + ": " + problem);
    }

    // This must be an object with no other keys, which catches a misspelled one.
    void allow_keys(std::initializer_list<std::string_view> keys) const
    {
        for (const auto& [key, member] : members()) {
            if (std::find(keys.begin(), keys.end(), key) == keys.end()) {
                fail("unknown key '" + key + "'");
            }
        }
    }

    std::vector<std::pair<std::string, JsonNode>> members() const
    {
        if (!value_->is_object()) {
            fail("expected an object");
        }
        std::vector<std::pair<std::string, JsonNode>> result;
        for (const auto& [key, member] : value_->items()) {
            result.emplace_back(key, JsonNode{member, place_of(key)});
        }
        return result;
    }

    std::vector<JsonNode> elements() const
    {
        if (!value_->is_array()) {
            fail("expected an array");
        }
        std::vector<JsonNode> result;
        for (std::size_t i = 0; i < value_->size(); ++i) {
            result.emplace_back((*value_)[i], place_ + "[" + std::to_string(i) + "]");
        }
        return result;
    }

    // The elements of an array of exactly count. what names them in the error.
    std::vector<JsonNode> elements(std::size_t count, const std::string& what) const
    {
        if (!value_->is_array() || value_->size() != count) {
            fail("expected " + std::to_string(count) + " " + what);
        }
        return elements();
    }

    std::optional<JsonNode> find(const std::string& key) const
    {
        const auto member = value_->find(key);
        return member == value_->end() ? std::nullopt
                                       : std::optional{JsonNode{*member, place_of(key)}};
    }

    JsonNode at(const std::string& key) const
    {
        const std::optional<JsonNode> member = find(key);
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

    // A number from low to high. what says so in the error.
    double number_in(double low, double high, const std::string& what) const
    {
        if (!is_number() || number() < low || number() > high) {
            fail("expected " + what);
        }
        return number();
    }

    double number_not_negative() const
    {
        return number_in(0.0, infinity, "a number that is not negative");
    }
    double number_from_0_to_1() const { return number_in(0.0, 1.0, "a number from 0 to 1"); }
    double number_from_1() const { return number_in(1.0, infinity, "a number that is at least 1"); }

    int whole_number_from_1() const
    {
        const std::string what = "a whole number from 1 to 10000";
        if (const double value = number_in(1.0, 10000.0, what); value != std::floor(value)) {
            fail("expected " + what);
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
auto make_from(const JsonNode& node, Make make)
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
                 const JsonNode& name)
{
    const auto found = things.find(name.text());
    if (found == things.end()) {
        name.fail("there is no " + kind + " '" + name.text() + "'");
    }
    return found->second;
}

// Read a member into a field, if the object has it.
template <typename Field, typename Read>
void read_optional(const JsonNode& node, const std::string& key, Field& field, Read read)
{
    if (const std::optional<JsonNode> member = node.find(key)) {
        field = std::invoke(read, *member);
    }
}

Camera read_camera(const JsonNode& node)
{
    node.allow_keys({"position", "look_at", "up", "fov", "lens_radius", "focus_distance"});
    const Vec3 position = node.at("position").vector();
    const Vec3 target = node.at("look_at").vector();
    const std::optional<JsonNode> up = node.find("up");
    const double fov = node.at("fov").number();

    // What the camera looks at is sharp, unless the file says otherwise.
    Lens lens{.focus_distance = length(target - position)};
    read_optional(node, "lens_radius", lens.radius, &JsonNode::number);
    read_optional(node, "focus_distance", lens.focus_distance, &JsonNode::number);
    return make_from(node, [&] {
        return Camera(position, target - position, up ? up->vector() : Vec3{0.0, 1.0, 0.0}, fov,
                      lens);
    });
}

std::shared_ptr<const Texture> read_checker_texture(const JsonNode& node)
{
    node.allow_keys({"type", "colors", "squares"});
    const std::vector<JsonNode> colors = node.at("colors").elements(2, "colors");
    const std::vector<JsonNode> squares = node.at("squares").elements(2, "numbers");
    return std::make_shared<CheckerTexture>(colors[0].color(), colors[1].color(),
                                            squares[0].whole_number_from_1(),
                                            squares[1].whole_number_from_1());
}

// folder is the one that the names of files start from.
std::shared_ptr<const Texture> read_image_texture(const JsonNode& node,
                                                  const std::filesystem::path& folder)
{
    node.allow_keys({"type", "file", "repeat", "encoding"});
    double across = 1.0;
    double up = 1.0;
    if (const std::optional<JsonNode> repeat = node.find("repeat")) {
        const std::vector<JsonNode> numbers = repeat->elements(2, "numbers");
        across = numbers[0].number();
        up = numbers[1].number();
    }

    ColorEncoding encoding = ColorEncoding::srgb;
    if (const std::optional<JsonNode> name = node.find("encoding")) {
        if (name->text() == "linear") {
            encoding = ColorEncoding::linear;
        } else if (name->text() != "srgb") {
            name->fail("unknown encoding '" + name->text() + "'; expected srgb or linear");
        }
    }

    const JsonNode file = node.at("file");
    const std::string name = file.text();
    const std::u8string utf8_name(name.begin(), name.end());
    const std::filesystem::path path = folder / utf8_name;
    try {
        if (lowercase_extension(path) != ".png") {
            throw std::runtime_error(path.string() + ": unsupported image format");
        }
        return std::make_shared<ImageTexture>(read_png(path, encoding), across, up);
    } catch (const std::runtime_error& error) {
        file.fail(error.what());
    }
}

std::shared_ptr<const Texture> read_texture(const JsonNode& node,
                                            const std::filesystem::path& folder)
{
    const JsonNode type = node.at("type");
    if (type.text() == "checkerboard") {
        return read_checker_texture(node);
    }
    if (type.text() == "image") {
        return make_from(node, [&] { return read_image_texture(node, folder); });
    }
    type.fail("unknown texture '" + type.text() + "'; expected checkerboard or image");
}

Material read_material(const JsonNode& node, const Textures& textures)
{
    node.allow_keys({"color", "texture", "alpha_map", "normal_map", "ambient", "diffuse",
                     "specular", "shininess", "reflectivity", "transparency", "ior",
                     "emission"});
    const auto texture = [&](const JsonNode& name) {
        return find_named(textures, "texture", name);
    };

    Material material;
    read_optional(node, "color", material.color, &JsonNode::color);
    read_optional(node, "texture", material.texture, texture);
    read_optional(node, "alpha_map", material.alpha_map, texture);
    read_optional(node, "normal_map", material.normal_map, texture);
    read_optional(node, "ambient", material.ambient, &JsonNode::number_not_negative);
    read_optional(node, "diffuse", material.diffuse, &JsonNode::number_not_negative);
    read_optional(node, "specular", material.specular, &JsonNode::number_not_negative);
    read_optional(node, "shininess", material.shininess, &JsonNode::number_not_negative);
    read_optional(node, "reflectivity", material.reflectivity, &JsonNode::number_from_0_to_1);
    read_optional(node, "transparency", material.transparency, &JsonNode::number_from_0_to_1);
    read_optional(node, "ior", material.ior, &JsonNode::number_from_1);
    read_optional(node, "emission", material.emission, &JsonNode::color);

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
Transform read_transform_step(const JsonNode& node)
{
    node.allow_keys({"translate", "scale", "rotate_x", "rotate_y", "rotate_z", "axes"});
    if (node.members().size() != 1) {
        node.fail("expected one key, such as scale or translate");
    }

    if (const std::optional<JsonNode> offset = node.find("translate")) {
        return Transform::translate(offset->vector());
    }
    if (const std::optional<JsonNode> factor = node.find("scale")) {
        return factor->is_number() ? Transform::scale(factor->number())
                                   : Transform::scale(factor->vector());
    }
    if (const std::optional<JsonNode> degrees = node.find("rotate_x")) {
        return Transform::rotate_x(degrees->number());
    }
    if (const std::optional<JsonNode> degrees = node.find("rotate_y")) {
        return Transform::rotate_y(degrees->number());
    }
    if (const std::optional<JsonNode> degrees = node.find("rotate_z")) {
        return Transform::rotate_z(degrees->number());
    }

    const std::vector<JsonNode> axis = node.at("axes").elements(3, "axes");
    return Transform::from_axes(axis[0].vector(), axis[1].vector(), axis[2].vector());
}

// The steps apply in the order they are written.
Transform read_transform(const JsonNode& node)
{
    Transform total;
    for (const JsonNode& step : node.elements()) {
        total = make_from(step, [&] { return read_transform_step(step) * total; });
    }
    return total;
}

// The transform of a light or an object, which can be left out.
Transform read_optional_transform(const JsonNode& node)
{
    Transform object_to_world;
    read_optional(node, "transform", object_to_world, read_transform);
    return object_to_world;
}

void add_light(Scene& scene, const JsonNode& node, const Textures& textures)
{
    const JsonNode type = node.at("type");
    if (type.text() != "point" && type.text() != "area") {
        type.fail("unknown light '" + type.text() + "'; expected point or area");
    }

    Color intensity{1.0, 1.0, 1.0};
    if (type.text() == "point") {
        node.allow_keys({"type", "position", "intensity"});
        const Vec3 position = node.at("position").vector();
        read_optional(node, "intensity", intensity, &JsonNode::color);
        scene.point_lights.push_back({.position = position, .intensity = intensity});
        return;
    }

    node.allow_keys({"type", "transform", "intensity", "texture"});
    const Transform object_to_world = read_optional_transform(node);
    read_optional(node, "intensity", intensity, &JsonNode::color);
    std::shared_ptr<const Texture> texture;
    read_optional(node, "texture", texture, [&](const JsonNode& name) {
        return find_named(textures, "texture", name);
    });
    scene.add_area_light(object_to_world, intensity, std::move(texture));
}

std::unique_ptr<Shape> make_shape(const JsonNode& name, const Transform& object_to_world)
{
    const std::string shape = name.text();
    if (shape == "sphere") {
        return std::make_unique<Sphere>(object_to_world);
    }
    if (shape == "cylinder") {
        return std::make_unique<Cylinder>(object_to_world);
    }
    if (shape == "quad") {
        return std::make_unique<Quad>(object_to_world);
    }
    name.fail("unknown shape '" + shape + "'; expected sphere, cylinder or quad");
}

Scene read_scene(const JsonNode& root, const std::filesystem::path& folder)
{
    root.allow_keys({"version", "camera", "background", "ambient_light", "textures", "materials",
                     "lights", "objects"});
    if (const JsonNode version = root.at("version"); version.number() != 1.0) {
        version.fail("expected 1, the only version there is");
    }

    Scene scene;
    scene.camera = read_camera(root.at("camera"));
    read_optional(root, "background", scene.background, &JsonNode::color);
    read_optional(root, "ambient_light", scene.ambient_light, &JsonNode::color);

    Textures textures;
    if (const std::optional<JsonNode> list = root.find("textures")) {
        for (const auto& [name, texture] : list->members()) {
            textures.emplace(name, read_texture(texture, folder));
        }
    }

    if (const std::optional<JsonNode> lights = root.find("lights")) {
        for (const JsonNode& light : lights->elements()) {
            add_light(scene, light, textures);
        }
    }

    std::map<std::string, Material> materials;
    if (const std::optional<JsonNode> list = root.find("materials")) {
        for (const auto& [name, material] : list->members()) {
            materials.emplace(name, read_material(material, textures));
        }
    }

    for (const JsonNode& object : root.at("objects").elements()) {
        object.allow_keys({"shape", "material", "transform"});
        const Material material = find_named(materials, "material", object.at("material"));
        scene.add_object(make_shape(object.at("shape"), read_optional_transform(object)),
                         material);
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
        return read_scene(JsonNode{json, ""}, path.parent_path());
    } catch (const Json::exception& error) {
        throw std::runtime_error(path.string() + ": " + plain_message(error));
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

}  // namespace lt
