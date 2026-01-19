#include "io/scene_file.h"

#include "geometry/cylinder.h"
#include "geometry/quad.h"
#include "geometry/sphere.h"
#include "io/files.h"
#include "math/transform.h"

#include <nlohmann/json.hpp>

#include <algorithm>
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

Camera read_camera(const Node& node)
{
    node.allow_keys({"position", "look_at", "up", "fov"});
    const Vec3 position = node.at("position").vector();
    const Vec3 target = node.at("look_at").vector();
    const std::optional<Node> up = node.find("up");
    const double fov = node.at("fov").number();
    return make_from(node, [&] {
        return Camera(position, target - position, up ? up->vector() : Vec3{0.0, 1.0, 0.0}, fov);
    });
}

Material read_material(const Node& node)
{
    node.allow_keys({"color", "ambient", "diffuse", "specular", "shininess", "reflectivity"});
    Material material;
    if (const std::optional<Node> color = node.find("color")) {
        material.color = color->color();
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
    return material;
}

PointLight read_light(const Node& node)
{
    node.allow_keys({"type", "position", "intensity"});
    const Node type = node.at("type");
    if (type.text() != "point") {
        type.fail("unknown light '" + type.text() + "'; expected point");
    }

    PointLight light;
    light.position = node.at("position").vector();
    if (const std::optional<Node> intensity = node.find("intensity")) {
        light.intensity = intensity->color();
    }
    return light;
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

    const Node axes = node.at("axes");
    const std::vector<Node> axis = axes.elements();
    if (axis.size() != 3) {
        axes.fail("expected 3 axes");
    }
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

Scene read_scene(const Node& root)
{
    root.allow_keys(
        {"version", "camera", "background", "ambient_light", "materials", "lights", "objects"});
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
    if (const std::optional<Node> lights = root.find("lights")) {
        for (const Node& light : lights->elements()) {
            scene.lights.push_back(read_light(light));
        }
    }

    std::map<std::string, Material> materials;
    if (const std::optional<Node> list = root.find("materials")) {
        for (const auto& [name, material] : list->members()) {
            materials.emplace(name, read_material(material));
        }
    }

    for (const Node& object : root.at("objects").elements()) {
        object.allow_keys({"shape", "material", "transform"});
        const Node name = object.at("material");
        const auto material = materials.find(name.text());
        if (material == materials.end()) {
            name.fail("there is no material '" + name.text() + "'");
        }

        const std::optional<Node> steps = object.find("transform");
        const Transform placement = steps ? read_transform(*steps) : Transform{};
        scene.add(make_shape(object.at("shape"), placement), material->second);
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
        return read_scene(Node{json, ""});
    } catch (const Json::exception& error) {
        throw std::runtime_error(path.string() + ": " + plain_message(error));
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

}  // namespace lt
