#include "support.h"

#include "io/scene_file.h"
#include "render/integrator.h"
#include "render/parallel.h"
#include "render/renderer.h"
#include "scene/presets.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <iterator>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

using namespace lt;

namespace {

// A place where threads wait for each other.
class Meeting {
public:
    explicit Meeting(int threads) : missing_(threads) {}

    // Wait until all the threads are here. If they do not come, false.
    bool arrive()
    {
        std::unique_lock lock(mutex_);
        --missing_;
        changed_.notify_all();

        // With wait_for, the thread sanitizer of GCC 11 reports errors that are none.
        const auto limit =
            std::chrono::system_clock::now() + std::chrono::seconds(given_up_ ? 0 : 10);
        const bool all_here = changed_.wait_until(lock, limit, [&] { return missing_ <= 0; });
        given_up_ = given_up_ || !all_here;
        return all_here;
    }

private:
    std::mutex mutex_;
    std::condition_variable changed_;
    int missing_;
    bool given_up_ = false;
};

// Counts the threads that use it.
class ThreadCounter {
public:
    // Whether this thread is here for the first time.
    bool add()
    {
        const std::lock_guard lock(mutex_);
        return threads_.insert(std::this_thread::get_id()).second;
    }

    int count()
    {
        const std::lock_guard lock(mutex_);
        return static_cast<int>(threads_.size());
    }

private:
    std::mutex mutex_;
    std::set<std::thread::id> threads_;
};

// Makes each thread of a render wait for the others at its first sample.
class MeetingIntegrator final : public Integrator {
public:
    explicit MeetingIntegrator(int threads) : meeting_(threads) {}

    Color radiance(const Scene&, const Ray&, Sampler&) const override
    {
        if (counter_.add()) {
            meeting_.arrive();
        }
        return {};
    }

    int threads() const { return counter_.count(); }

private:
    mutable Meeting meeting_;
    mutable ThreadCounter counter_;
};

// Shows the direction of each ray.
class DirectionIntegrator final : public Integrator {
public:
    Color radiance(const Scene&, const Ray& ray, Sampler&) const override
    {
        return {ray.direction.x, ray.direction.y, ray.direction.z};
    }
};

class FailingIntegrator final : public Integrator {
public:
    Color radiance(const Scene&, const Ray&, Sampler&) const override
    {
        throw std::runtime_error("no light");
    }
};

}  // namespace

TEST_CASE("parallel: every call is made once")
{
    for (const int count : {0, 1, 2, 7, 1000}) {
        for (const int threads : {1, 2, 3, 16}) {
            std::vector<std::atomic<int>> calls(static_cast<std::size_t>(count));
            parallel_for(count, threads,
                         [&](int index) { ++calls.at(static_cast<std::size_t>(index)); });
            CHECK(std::all_of(calls.begin(), calls.end(),
                              [](const std::atomic<int>& number) { return number == 1; }));
        }
    }
}

TEST_CASE("parallel: the threads work at the same time")
{
    for (const int threads : {2, 5}) {
        Meeting meeting(threads);
        std::atomic<int> met = 0;
        parallel_for(threads, threads, [&](int) { met += meeting.arrive() ? 1 : 0; });
        CHECK(met == threads);
    }
}

TEST_CASE("parallel: there are no more threads than asked for")
{
    for (const int threads : {1, 3}) {
        ThreadCounter counter;
        parallel_for(40, threads, [&](int) {
            counter.add();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        });
        CHECK(counter.count() <= threads);

        // One of them is this one.
        CHECK(!counter.add());
    }
}

TEST_CASE("parallel: an exception ends the work and comes out")
{
    for (const int threads : {1, 4}) {
        std::atomic<int> calls = 0;
        const auto task = [&](int index) {
            ++calls;
            if (index == 5) {
                throw std::runtime_error("five");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        };
        CHECK_THROWS_AS(parallel_for(1000, threads, task), std::runtime_error);
        CHECK(calls >= 6);
        CHECK(calls < 1000);
    }

    // Many at a time.
    const auto fail = [](int) { throw std::runtime_error("all"); };
    CHECK_THROWS_AS(parallel_for(100, 8, fail), std::runtime_error);
}

TEST_CASE("threads: a render uses as many as it is told to")
{
    for (const int threads : {1, 4}) {
        const MeetingIntegrator integrator(threads);
        static_cast<void>(
            render(Scene{}, integrator, {.width = 64, .height = 64, .threads = threads}));
        CHECK(integrator.threads() == threads);
    }

    for (const int threads : {0, -1}) {
        CHECK_THROWS_AS(render(Scene{}, AmbientIntegrator{}, {.threads = threads}),
                        std::invalid_argument);
    }
}

TEST_CASE("threads: the image is the same with any number")
{
    const Scene mirror = make_scene("mirror");
    const Scene soft_shadows = load_scene(test::scene_path("soft-shadows.json"));
    for (const Scene* scene : {&mirror, &soft_shadows}) {
        const auto rendered = [&](int threads) {
            return render(*scene, WhittedIntegrator{5},
                          {.width = 50, .height = 37, .samples_per_pixel = 4, .threads = threads});
        };
        const Image expected = rendered(1);
        for (const int threads : {2, 3, 7, 16, 64}) {
            CHECK(test::same_pixels(rendered(threads), expected));
        }
    }
}

TEST_CASE("threads: an image of any size is rendered in full")
{
    const Scene scene;
    for (const auto& [width, height] :
         {std::pair{1, 1}, {15, 17}, {16, 32}, {17, 33}, {50, 18}, {100, 1}, {1, 100}}) {
        const Image image =
            render(scene, DirectionIntegrator{}, {.width = width, .height = height, .threads = 3});
        REQUIRE(image.width() == width && image.height() == height);
        const double aspect = static_cast<double>(width) / height;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const double image_x = (2.0 * x + 1.0) / width - 1.0;
                const double image_y = 1.0 - (2.0 * y + 1.0) / height;
                const Vec3 direction = scene.camera.ray_at(image_x, image_y, aspect).direction;
                CHECK_COLOR(image.at(x, y), direction.x, direction.y, direction.z);
            }
        }
    }
}

TEST_CASE("threads: an exception in an integrator comes out of the render")
{
    for (const int threads : {1, 4}) {
        CHECK_THROWS_AS(render(Scene{}, FailingIntegrator{},
                               {.width = 64, .height = 64, .threads = threads}),
                        std::runtime_error);
    }
}
