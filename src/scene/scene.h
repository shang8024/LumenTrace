#pragma once

#include "core/ray.h"
#include "core/transform.h"
#include "core/vec.h"
#include "scene/bvh.h"
#include "scene/camera.h"
#include "scene/shape.h"
#include "scene/texture.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

namespace lt {

// How a surface answers to light. Every share except ambient is off by default.
struct Material {
    // Of the surface. Glass has it inside too: it is what is left of white light
    // that has gone one unit through the glass.
    Color color{1.0, 1.0, 1.0};

    double ambient = 1.0;     // Share of the scene's ambient light the surface returns.
    double diffuse = 0.0;     // Share of a lamp's light scattered evenly, in the surface colour.
    double specular = 0.0;    // Strength of the highlight, in the lamp's colour.
    double shininess = 32.0;  // A higher value gives a smaller highlight.

    // How much of the surface is a mirror and how much is glass. Neither is below 0, and
    // they add up to at most 1. The shading above makes up the rest.
    double reflectivity = 0.0;
    double transparency = 0.0;

    double ior = 1.5;  // The glass's index of refraction, at least 1.

    // Light that the front of the surface gives off. It makes the object a light for
    // the rest of the scene, if its shape has Shape::sample_surface.
    Color emission{0.0, 0.0, 0.0};

    // Filters the colours above, if there is one.
    std::shared_ptr<const Texture> texture{};

    // How much of the surface there is at each place, if it has holes: the red of this
    // texture, from 0 for a hole to 1 for a place that hides all that is behind it.
    std::shared_ptr<const Texture> alpha_map{};

    // Where the surface seems to face at each place, if it is to look rough. Red, green
    // and blue from 0 to 1 stand for -1 to 1 along Hit::tangent_u, along Hit::tangent_v
    // and out of the surface. So (0.5, 0.5, 1) is straight out.
    std::shared_ptr<const Texture> normal_map{};

    Color color_at(Vec2 uv) const { return texture ? color * texture->sample(uv) : color; }
    Color emission_at(Vec2 uv) const
    {
        return texture ? emission * texture->sample(uv) : emission;
    }
    double alpha_at(Vec2 uv) const
    {
        return alpha_map ? std::clamp(alpha_map->sample(uv).r, 0.0, 1.0) : 1.0;
    }
    bool is_emissive() const { return emission.r > 0.0 || emission.g > 0.0 || emission.b > 0.0; }

    // Turn the shading normal of a hit the way that the normal map says, if there is one.
    void apply_normal_map(Hit& hit) const;
};

// Light from a single point, the same in every direction. In the Phong model
// (direct_lighting) it is as bright at every distance. The path tracer takes the
// intensity to be the power for each unit of solid angle, and a surface gets it divided
// by the square of the distance.
struct PointLight {
    Vec3 position;
    Color intensity{1.0, 1.0, 1.0};
};

// A surface in the scene: where it is and what it looks like.
struct SceneObject {
    std::unique_ptr<Shape> shape;
    Material material;
};

// An object that is a lamp: it gives off light, and its shape has Shape::sample_surface. This
// is what it is like as a point light, which is enough to say roughly how much it lights a
// place.
struct Lamp {
    std::size_t object = 0;  // Its number among Scene::objects().

    // A ball that holds the lamp.
    Vec3 center;
    double radius = 0.0;

    // As PointLight::intensity is to the path tracer: the light in one direction, on average
    // over all directions.
    Color intensity;
};

class Scene {
public:
    Camera camera;
    Color background;  // Seen where a ray leaves the scene.
    Color ambient_light{1.0, 1.0, 1.0};
    std::vector<PointLight> point_lights;

    const std::vector<SceneObject>& objects() const { return objects_; }

    // The objects that are lamps.
    const std::vector<Lamp>& lamps() const { return lamps_; }

    // This takes away the tree of build_bvh.
    void add_object(std::unique_ptr<Shape> shape, Material material = {});

    // Add an area light: a Quad with this transform whose front gives off light and whose
    // back is black. The intensity is that of all of it, so a place that sees half of it
    // gets half as much. The texture, if there is one, filters the light.
    void add_area_light(const Transform& object_to_world, Color intensity = {1.0, 1.0, 1.0},
                        std::shared_ptr<const Texture> texture = {});

    // Put the objects into a tree (see Bvh), so that a ray is tried on few of them instead
    // of on all. What it hits stays the same. Without more than a few objects this does
    // nothing, as it takes less time to try them all.
    void build_bvh();

    // The nearest hit on any object with t_min < t < t_max. Of two in the same place, it is
    // the one on the object that was added first. It has the object's material, and its
    // shading normal has been turned by the material's normal map.
    std::optional<Hit> closest_hit(const Ray& ray, double t_min, double t_max) const;

    // The share of light that gets past everything hit with t_min < t < t_max. Stops at
    // the first hit that lets nothing through, so it is cheaper than closest_hit.
    double visibility(const Ray& ray, double t_min, double t_max) const;

private:
    // Calls try_object(object) for the objects that the ray may hit. It returns t_max as
    // the try_item of Bvh::search does.
    template <typename TryObject>
    void search(const Ray& ray, double t_min, double t_max, TryObject try_object) const;

    std::vector<SceneObject> objects_;
    std::vector<Lamp> lamps_;
    std::optional<Bvh> bvh_;
};

}  // namespace lt
