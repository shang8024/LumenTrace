#include "support.h"

#include "core/box.h"
#include "core/image.h"
#include "core/ray.h"
#include "core/sampler.h"
#include "core/transform.h"
#include "io/scene_file.h"
#include "render/integrator.h"
#include "render/renderer.h"
#include "scene/bvh.h"
#include "scene/scene.h"
#include "scene/shape.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <vector>

using namespace lt;

namespace {

class Random {
public:
    double uniform(double low, double high) { return low + (high - low) * rng_.uniform(); }

    Vec3 point(double low, double high)
    {
        const double x = uniform(low, high);
        const double y = uniform(low, high);
        const double z = uniform(low, high);
        return {x, y, z};
    }

    // Now and then straight along an axis or a plane.
    Ray ray(double low, double high)
    {
        const Vec3 origin = point(low, high);
        const auto component = [&] {
            const double value = uniform(-1, 1);
            return value < -0.8 ? 0.0 : value > 0.8 ? -0.0 : value;
        };
        Vec3 direction;
        while (dot(direction, direction) == 0.0) {
            direction.x = component();
            direction.y = component();
            direction.z = component();
        }
        return {origin, normalized(direction)};
    }

private:
    Rng rng_{5};
};

Box box_around(Vec3 center, Vec3 half_size)
{
    return {center - half_size, center + half_size};
}

// Small boxes all over the place.
std::vector<Box> scattered_boxes(std::size_t count, Random& random)
{
    std::vector<Box> boxes;
    for (std::size_t i = 0; i < count; ++i) {
        const Vec3 center = random.point(-10, 10);
        boxes.push_back(box_around(center, random.point(0.0, 0.5)));
    }
    return boxes;
}

// Where a ray comes into a box, or infinity if it stays outside from t_min to t_max.
double entry(const Box& box, const Ray& ray, double t_min, double t_max)
{
    const auto narrow = [&](double origin, double direction, double low, double high) {
        if (direction == 0.0) {
            t_max = low <= origin && origin <= high ? t_max : -infinity;
            return;
        }
        const double a = (low - origin) / direction;
        const double b = (high - origin) / direction;
        t_min = std::max(t_min, std::min(a, b));
        t_max = std::min(t_max, std::max(a, b));
    };
    narrow(ray.origin.x, ray.direction.x, box.low.x, box.high.x);
    narrow(ray.origin.y, ray.direction.y, box.low.y, box.high.y);
    narrow(ray.origin.z, ray.direction.z, box.low.z, box.high.z);
    return t_min <= t_max ? t_min : infinity;
}

// The tree for some items that are boxes. It gets them a little larger.
Bvh tree_of(std::vector<Box> boxes)
{
    for (Box& box : boxes) {
        const Vec3 margins{1e-9, 1e-9, 1e-9};
        box = {box.low - margins, box.high + margins};
    }
    return Bvh(boxes);
}

// The search must try each box that a ray goes through, and none twice. This is how many
// it tried that the ray does not go through.
int check_tries(std::span<const Box> boxes, const Bvh& bvh, const Ray& ray, double t_min,
                double t_max)
{
    std::vector<int> times(boxes.size());
    bvh.search(ray, t_min, t_max, [&](std::size_t item) {
        ++times.at(item);
        return t_max;
    });

    int needless = 0;
    int wrong = 0;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        const bool needed = entry(boxes[i], ray, t_min, t_max) < infinity;
        wrong += needed ? times[i] != 1 : times[i] > 1;
        needless += needed ? 0 : times[i];
    }
    CHECK(wrong == 0);
    return needless;
}

struct Found {
    double t = infinity;
    int tried = 0;
};

// Objects of every shape, placed in every way.
Scene crowded_scene(int count, Random& random)
{
    const auto angle = [&] { return random.uniform(0, 360); };
    Scene scene;
    for (int i = 0; i < count; ++i) {
        const Transform size = Transform::scale(random.point(0.1, 1.5));
        const Transform turn = Transform::rotate_x(angle()) * Transform::rotate_y(angle());
        const Transform placement = Transform::translate(random.point(-5, 5)) * turn * size;
        if (i % 3 == 0) {
            scene.add_object(std::make_unique<Sphere>(placement));
        } else if (i % 3 == 1) {
            scene.add_object(std::make_unique<Quad>(placement));
        } else {
            scene.add_object(std::make_unique<Cylinder>(placement));
        }
    }
    return scene;
}

// The nearest box that a ray comes into, as if the boxes were solid.
Found nearest(std::span<const Box> boxes, const Bvh& bvh, const Ray& ray)
{
    Found found;
    bvh.search(ray, 0.0, infinity, [&](std::size_t item) {
        ++found.tried;
        found.t = std::min(found.t, entry(boxes[item], ray, 0.0, found.t));
        return found.t;
    });
    return found;
}

}  // namespace

TEST_CASE("bvh: a ray is tried on each item whose box it goes through")
{
    Random random;
    for (const std::size_t count : {0u, 1u, 2u, 3u, 9u, 40u, 1000u}) {
        const std::vector<Box> boxes = scattered_boxes(count, random);
        const Bvh bvh = tree_of(boxes);
        int needless = 0;
        for (int i = 0; i < 300; ++i) {
            const Ray ray = random.ray(-12, 12);
            const double t_min = random.uniform(0, 5);
            needless += check_tries(boxes, bvh, ray, t_min, t_min + random.uniform(0, 30));
        }

        // On few others. One thousand items have their leaves nearly all to themselves.
        CHECK(needless <= 300 * 8);
        CHECK(count < 1000 || needless < 300);
    }
}

TEST_CASE("bvh: the nearest item is found without trying those behind it")
{
    Random random;
    const std::vector<Box> boxes = scattered_boxes(5000, random);
    const Bvh bvh = tree_of(boxes);
    int tried = 0;
    int in_the_way = 0;
    for (int i = 0; i < 300; ++i) {
        const Ray ray = random.ray(-12, 12);
        double expected = infinity;
        for (const Box& box : boxes) {
            const double t = entry(box, ray, 0.0, infinity);
            expected = std::min(expected, t);
            in_the_way += t < infinity ? 1 : 0;
        }
        const Found found = nearest(boxes, bvh, ray);
        CHECK(found.t == expected);
        tried += found.tried;
    }
    CHECK(tried < in_the_way / 2);

    // A row of boxes, seen from either end and from between two of them.
    std::vector<Box> row;
    for (int i = 0; i < 100; ++i) {
        row.push_back(box_around({3.0 * i, 0, 0}, {1, 1, 1}));
    }
    const Bvh row_bvh = tree_of(row);
    for (const Ray& ray : {Ray{{-5, 0, 0}, {1, 0, 0}}, Ray{{305, 0, 0}, {-1, 0, 0}},
                           Ray{{151.5, 0, 0}, {1, 0, 0}}, Ray{{151.5, 0, 0}, {-1, 0, 0}}}) {
        const Found found = nearest(row, row_bvh, ray);
        CHECK(found.t < 8.0);
        CHECK(found.tried <= 8);
    }
}

TEST_CASE("bvh: a search ends when it is told to")
{
    const Bvh bvh = tree_of(std::vector<Box>(100, box_around({0, 0, 0}, {1, 1, 1})));
    int tried = 0;
    bvh.search({{-5, 0, 0}, {1, 0, 0}}, 0.0, infinity, [&](std::size_t) {
        ++tried;
        return tried == 20 ? -infinity : infinity;
    });
    CHECK(tried == 20);
}

TEST_CASE("bvh: boxes of every kind can be found")
{
    Random random;
    std::vector<std::vector<Box>> kinds;

    // Many in one place, and many that are only a point.
    kinds.emplace_back(300, box_around({1, 2, 3}, {1, 0.5, 2}));
    kinds.emplace_back(300, box_around({1, 2, 3}, {0, 0, 0}));

    // Flat ones, such as those of squares.
    kinds.emplace_back();
    for (int i = 0; i < 300; ++i) {
        kinds.back().push_back(box_around(random.point(-3, 3), {0, 1, 1}));
    }

    // Each one half as large as the one before, which makes a deep tree.
    kinds.emplace_back();
    for (int i = 0; i < 300; ++i) {
        const double size = 5.0 * std::pow(0.5, i);
        kinds.back().push_back(box_around({size, size, size}, {size, size, size}));
    }

    // Large ones among small ones.
    kinds.push_back(scattered_boxes(300, random));
    for (int i = 0; i < 300; i += 10) {
        kinds.back()[static_cast<std::size_t>(i)] =
            box_around(random.point(-2, 2), random.point(0, 9));
    }

    for (const std::vector<Box>& boxes : kinds) {
        const Bvh bvh = tree_of(boxes);
        for (int i = 0; i < 300; ++i) {
            check_tries(boxes, bvh, random.ray(-6, 6), 0.0, infinity);

            // Straight at one of them.
            const Vec3 target = boxes[static_cast<std::size_t>(i)].center();
            const Vec3 origin = random.point(-6, 6);
            check_tries(boxes, bvh, {origin, normalized(target - origin)}, 0.0, infinity);
        }
    }
}

TEST_CASE("scene: a tree makes no difference to what a ray hits")
{
    Random random;
    for (const int count : {1, 10, 300}) {
        Scene scene = crowded_scene(count, random);
        struct Result {
            Ray ray;
            double t_max;
            std::optional<Hit> hit;
            double visibility;
        };
        std::vector<Result> results;
        for (int i = 0; i < 2000; ++i) {
            const Ray ray = random.ray(-6, 6);
            const double t_max = random.uniform(0, 20);
            results.push_back({ray, t_max, scene.closest_hit(ray, 0.0, t_max),
                               scene.visibility(ray, 0.0, t_max)});
        }

        scene.build_bvh();
        int wrong = 0;
        for (const Result& expected : results) {
            const std::optional<Hit> hit = scene.closest_hit(expected.ray, 0.0, expected.t_max);
            const bool same_hit = hit && expected.hit
                                      ? hit->shape == expected.hit->shape &&
                                            hit->t == expected.hit->t
                                      : !hit && !expected.hit;
            const double visibility = scene.visibility(expected.ray, 0.0, expected.t_max);
            wrong += same_hit && visibility == expected.visibility ? 0 : 1;
        }
        CHECK(wrong == 0);
    }
}

TEST_CASE("scene: of two objects in the same place, the one that was added first is hit")
{
    // Two squares in one plane. They overlap around x = 0, and one is more to the left.
    const Transform left = Transform::translate({-3, 0, -2}) * Transform::scale(4);
    const Transform right = Transform::translate({3, 0, -2}) * Transform::scale(4);
    for (const bool left_first : {true, false}) {
        Scene scene;
        scene.add_object(std::make_unique<Quad>(left_first ? left : right));
        scene.add_object(std::make_unique<Quad>(left_first ? right : left));
        for (int i = 0; i < 20; ++i) {
            scene.add_object(std::make_unique<Sphere>(Vec3{1.0 * i, 5, -9}, 0.1));
        }
        for (const bool with_tree : {false, true}) {
            if (with_tree) {
                scene.build_bvh();
            }
            const std::optional<Hit> hit =
                scene.closest_hit({{0, 0, 0}, {0, 0, -1}}, 0.0, infinity);
            REQUIRE(hit.has_value());
            CHECK(hit->shape == scene.objects()[0].shape.get());
        }
    }
}

TEST_CASE("scene: an object that is added after the tree was built is hit too")
{
    Random random;
    Scene scene = crowded_scene(50, random);
    scene.build_bvh();
    scene.add_object(std::make_unique<Sphere>(Vec3{0, 0, 20}, 1.0));
    const Ray ray{{0, 0, 15}, {0, 0, 1}};
    const auto is_hit = [&] {
        const std::optional<Hit> hit = scene.closest_hit(ray, 0.0, infinity);
        return hit && hit->shape == scene.objects().back().shape.get() &&
               scene.visibility(ray, 0.0, infinity) == 0.0;
    };
    CHECK(is_hit());
    scene.build_bvh();
    CHECK(is_hit());
}

TEST_CASE("scene: a tree makes no difference to a picture")
{
    // This scene has many objects, and some with holes.
    Scene scene = load_scene(test::scene_path("christmas.json"));
    const auto picture = [&] {
        return to_srgb8(render(scene, PathIntegrator{3},
                               {.width = 24, .height = 16, .samples_per_pixel = 4}));
    };
    const std::vector<unsigned char> expected = picture();
    scene.build_bvh();
    CHECK(picture() == expected);
}
