#include "scene/scene.h"

#include "core/box.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace lt {
namespace {

// With fewer objects than this a tree takes longer than to try them all.
constexpr std::size_t min_bvh_objects = 8;

Lamp make_lamp(const Shape& shape, const Material& material, std::size_t object)
{
    // Each of these points stands for a patch of the surface, 1 / density large. Seen from
    // straight in front it has its emission times its area for an intensity. From the side it
    // has less, and from behind none, which makes a quarter on average over all directions.
    constexpr int side = 16;
    Color total;
    for (int row = 0; row < side; ++row) {
        for (int column = 0; column < side; ++column) {
            const SurfacePoint point =
                *shape.sample_surface((column + 0.5) / side, (row + 0.5) / side);
            total += material.emission_at(point.uv) *
                     (material.alpha_at(point.uv) / point.density);
        }
    }
    const Box box = shape.bounds();
    return {.object = object,
            .center = box.center(),
            .radius = 0.5 * length(box.high - box.low),
            .intensity = total * (0.25 / (side * side))};
}

}  // namespace

void Material::apply_normal_map(Hit& hit) const
{
    if (!normal_map) {
        return;
    }

    const Color texel = normal_map->sample(hit.uv);
    const auto component = [](double value) { return 2.0 * std::clamp(value, 0.0, 1.0) - 1.0; };
    const Vec3 in_map{component(texel.r), component(texel.g), component(texel.b)};

    // Keep the normal where the new one would not point out of the surface, or where
    // nothing says which way is right.
    const Vec3 normal = hit.shading_normal;
    const Vec3 tangent_u = hit.tangent_u - normal * dot(normal, hit.tangent_u);
    if (!(in_map.z > 0.0 && length(tangent_u) > 0.0)) {
        return;
    }

    // The map's right and up, at right angles to the normal and to each other.
    const Vec3 right = normalized(tangent_u);
    const Vec3 across = cross(normal, right);
    const Vec3 up = dot(across, hit.tangent_v) < 0.0 ? -across : across;
    hit.shading_normal = normalized(right * in_map.x + up * in_map.y + normal * in_map.z);
}

void Scene::add_object(std::unique_ptr<Shape> shape, Material material)
{
    if (material.is_emissive() && shape->can_be_sampled()) {
        lamps_.push_back(make_lamp(*shape, material, objects_.size()));
    }
    objects_.push_back({std::move(shape), std::move(material)});
    bvh_.reset();
}

void Scene::add_area_light(const Transform& object_to_world, Color intensity,
                           std::shared_ptr<const Texture> texture)
{
    add_object(std::make_unique<Quad>(object_to_world),
               Material{.ambient = 0.0, .emission = intensity, .texture = std::move(texture)});
}

void Scene::build_bvh()
{
    if (objects_.size() < min_bvh_objects) {
        return;
    }
    std::vector<Box> boxes;
    boxes.reserve(objects_.size());
    for (const SceneObject& object : objects_) {
        boxes.push_back(object.shape->bounds());
    }
    bvh_.emplace(boxes);
}

template <typename TryObject>
void Scene::search(const Ray& ray, double t_min, double t_max, TryObject try_object) const
{
    if (bvh_) {
        bvh_->search(ray, t_min, t_max,
                     [&](std::size_t number) { return try_object(objects_[number]); });
        return;
    }
    for (const SceneObject& object : objects_) {
        if (try_object(object) < t_min) {
            return;
        }
    }
}

std::optional<Hit> Scene::closest_hit(const Ray& ray, double t_min, double t_max) const
{
    const SceneObject* closest = nullptr;
    Crossing crossing;
    search(ray, t_min, t_max, [&](const SceneObject& object) {
        // Shrink the search range, so that the next object must be nearer to count. Just as
        // near is enough for one that was added before. So the order of the objects in the
        // tree makes no difference.
        const bool was_before = closest && &object < closest;
        const double limit = was_before ? std::nextafter(t_max, infinity) : t_max;
        if (const auto nearer = object.shape->find_crossing(ray, t_min, limit)) {
            closest = &object;
            crossing = *nearer;
            t_max = nearer->t;
        }
        return t_max;
    });
    if (!closest) {
        return std::nullopt;
    }

    Hit hit = closest->shape->hit_at(ray, crossing);
    hit.material = &closest->material;
    closest->material.apply_normal_map(hit);
    return hit;
}

double Scene::visibility(const Ray& ray, double t_min, double t_max) const
{
    double share = 1.0;
    search(ray, t_min, t_max, [&](const SceneObject& object) {
        // What gets past one hit can meet the same object again.
        double start = t_min;
        while (const auto crossing = object.shape->find_crossing(ray, start, t_max)) {
            const Material& material = object.material;
            share *= material.alpha_map
                         ? 1.0 - material.alpha_at(object.shape->hit_at(ray, *crossing).uv)
                         : 0.0;
            if (share == 0.0) {
                return -infinity;
            }
            start = crossing->t;
        }
        return t_max;
    });
    return share;
}

}  // namespace lt
