#include "scene.h"

#include <cmath>
#include <iostream>
#include <utility>
#include <stdexcept>

namespace {

bool expect_hit(const Object3D& object, const Ray& ray, double t_min, double t_max, double expected)
{
    const auto hit = object.intersect(ray, t_min, t_max);
    return hit && std::abs(hit->t - expected) < 1e-12;
}

}  // namespace

int main()
{
    const Sphere round({0, 0, 3}, 1.0);
    if (!expect_hit(round, {{0, 0, 0}, {0, 0, 1}}, 0, 10, 2)) {
        std::cerr << "Expected the front hit on the original round sphere\n";
        return 1;
    }

    const Sphere stretched(AffineTransform({2, 0, 0}, {0, 0.5, 0}, {0, 0, 1.5}, {3, 1, 5}));
    const Ray forward{{3, 1, 0}, {0, 0, 2}};
    if (!expect_hit(stretched, forward, 0, 10, 1.75) ||
        !expect_hit(stretched, forward, 2, 10, 3.25) ||
        stretched.intersect(forward, 0, 1) ||
        !expect_hit(stretched, {{3, 1, 5}, {0, 0, 2}}, 0, 10, 0.75)) {
        std::cerr << "Incorrect hit interval for a translated, stretched sphere\n";
        return 1;
    }

    const Sphere sheared(AffineTransform({0, 2, 0}, {-1, 1, 0}, {0, 1, -3}, {4, -2, 7}));
    if (!expect_hit(sheared, {{4, -5, 16}, {0, 2, -6}}, 0, 10, 1) ||
        sheared.intersect({{4, -1, 16}, {0, 2, -6}}, 0, 10)) {
        std::cerr << "Incorrect hit or miss for the sheared, reflected sphere\n";
        return 1;
    }

    const AffineTransform square_transform({2, 0, 0}, {1, 1, 0}, {0, 0, 1}, {0, 0, 5});
    const Plane square(square_transform);
    const Ray center{{0, 0, 0}, {0, 0, 1}};
    if (!expect_hit(square, center, 0, 10, 5) ||
        !expect_hit(square, {{3, 1, 0}, {0, 0, 1}}, 0, 10, 5) ||
        square.intersect({{3.1, 1, 0}, {0, 0, 1}}, 0, 10) ||
        square.intersect({{0, 0, 0}, {1, 0, 0}}, 0, 10) ||
        square.intersect(center, 0, 4)) {
        std::cerr << "Incorrect hit, edge, or miss for the transformed square\n";
        return 1;
    }

    Scene scene{};
    scene.objects.push_back(std::make_unique<Plane>(square_transform));
    scene.objects.push_back(std::make_unique<Sphere>(Vec3{0, 0, 3}, 1.0));
    const Object3D* sphere = scene.objects.back().get();
    const auto first = scene.closest_hit(center, 0, 10);
    std::swap(scene.objects[0], scene.objects[1]);
    const auto reversed = scene.closest_hit(center, 0, 10);
    if (!first || first->object != sphere || first->hit.t != 2 ||
        !reversed || reversed->object != sphere || reversed->hit.t != 2) {
        std::cerr << "Expected the nearest sphere in either object order\n";
        return 1;
    }

    try {
        const AffineTransform singular({1, 0, 0}, {1, 0, 0}, {0, 0, 1}, {0, 0, 0});
        static_cast<void>(singular);
    } catch (const std::invalid_argument&) {
        return 0;
    }

    std::cerr << "Expected a singular transform to be rejected\n";
    return 1;
}
