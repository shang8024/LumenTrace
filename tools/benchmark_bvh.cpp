// Measures how much sooner a picture is done with the tree that finds what a ray hits (see
// Bvh):
//
//     lumentrace_benchmark_bvh
//
// The build makes it with -DLUMENTRACE_BUILD_BENCHMARKS=ON.
//
// It renders scenes with more and more objects, with the tree and without, on one thread. The
// last scene takes a minute or two without it.

#include "core/sampler.h"
#include "core/vec.h"
#include "render/integrator.h"
#include "render/renderer.h"
#include "scene/scene.h"
#include "scene/shape.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace lt;

namespace {

// Balls all over a cube, in even light. The more there are the smaller they are, so that
// together they fill as much of the cube.
Scene crowded_scene(int balls)
{
    Rng rng(1);
    const auto coordinate = [&] { return 2.0 * rng.uniform() - 1.0; };
    const double radius = 0.5 / std::cbrt(balls);

    Scene scene;
    scene.camera = Camera({0, 0, 4}, {0, 0, -1}, {0, 1, 0}, 35);
    scene.background = {1, 1, 1};
    for (int i = 0; i < balls; ++i) {
        const double x = coordinate();
        const double y = coordinate();
        const double z = coordinate();
        scene.add_object(std::make_unique<Sphere>(Vec3{x, y, z}, radius),
                         Material{.diffuse = 0.8});
    }
    return scene;
}

// How many milliseconds a small picture takes: the mean over as many as fit in a second, but
// at least one.
double time_to_render(const Scene& scene)
{
    using Clock = std::chrono::steady_clock;
    const PathIntegrator integrator(5);
    const Clock::time_point start = Clock::now();
    for (int pictures = 1;; ++pictures) {
        render(scene, integrator, {.width = 64, .height = 64});
        const std::chrono::duration<double> seconds = Clock::now() - start;
        if (seconds.count() >= 1.0) {
            return 1000.0 * seconds.count() / pictures;
        }
    }
}

}  // namespace

int main()
{
    std::printf("Objects  Without (ms)  With (ms)  Speed-up\n");
    for (const int balls : {10, 100, 1000, 10000, 100000}) {
        Scene scene = crowded_scene(balls);
        const double without = time_to_render(scene);
        scene.build_bvh();
        const double with = time_to_render(scene);
        std::printf("%7d  %12.1f  %9.1f  %8.1f\n", balls, without, with, without / with);
        std::fflush(stdout);
    }
    return 0;
}
