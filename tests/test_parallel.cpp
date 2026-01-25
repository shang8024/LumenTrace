#include "support.h"

#include "io/scene_file.h"
#include "render/integrator.h"
#include "render/parallel.h"
#include "render/renderer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <functional>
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

// parallel_for with a call for each number.
void parallel_for_each(int count, int batch_size, int threads,
                       const std::function<void(int)>& task)
{
    parallel_for(count, batch_size, threads, [&](int begin, int end) {
        for (int number = begin; number < end; ++number) {
            task(number);
        }
    });
}

}  // namespace

TEST_CASE("parallel: the task is done once for each number")
{
    for (const int count : {0, 1, 2, 7, 1000}) {
        for (const int batch_size : {1, 3, 100}) {
            for (const int threads : {1, 2, 3, 16}) {
                std::vector<std::atomic<int>> times(static_cast<std::size_t>(count));
                parallel_for_each(count, batch_size, threads, [&](int number) {
                    ++times.at(static_cast<std::size_t>(number));
                });
                CHECK(std::all_of(times.begin(), times.end(),
                                  [](const std::atomic<int>& number) { return number == 1; }));
            }
        }
    }
}

TEST_CASE("parallel: the numbers of a call are in one batch")
{
    std::atomic<int> wrong = 0;
    parallel_for(1000, 70, 4, [&](int begin, int end) {
        wrong += begin < end && begin / 70 == (end - 1) / 70 ? 0 : 1;
    });
    CHECK(wrong == 0);
}

TEST_CASE("parallel: calls are for several numbers while there are batches left")
{
    std::vector<std::pair<int, int>> calls;
    parallel_for(96, 32, 1, [&](int begin, int end) { calls.emplace_back(begin, end); });
    REQUIRE(calls.size() == 16 + 16 + 32);
    CHECK(calls.at(0) == std::pair(0, 2));
    CHECK(calls.at(31) == std::pair(62, 64));
    CHECK(calls.at(32) == std::pair(64, 65));
}

TEST_CASE("parallel: the threads work at the same time")
{
    for (const int threads : {2, 5}) {
        Meeting meeting(threads);
        std::atomic<int> met = 0;
        parallel_for_each(threads, 1, threads, [&](int) { met += meeting.arrive() ? 1 : 0; });
        CHECK(met == threads);
    }
}

TEST_CASE("parallel: each thread takes a batch of its own")
{
    // The threads wait for each other at their first numbers.
    Meeting meeting(3);
    ThreadCounter counter;
    std::mutex mutex;
    std::set<int> first_numbers;
    parallel_for_each(30, 10, 3, [&](int number) {
        if (counter.add()) {
            {
                const std::lock_guard lock(mutex);
                first_numbers.insert(number);
            }
            meeting.arrive();
        }
    });
    CHECK(first_numbers == (std::set{0, 10, 20}));
}

TEST_CASE("parallel: a thread with no batch left helps the others")
{
    // Two numbers of the same batch wait for each other.
    Meeting meeting(2);
    std::atomic<int> met = 0;
    parallel_for_each(100, 10, 2, [&](int number) {
        if (number < 2) {
            met += meeting.arrive() ? 1 : 0;
        }
    });
    CHECK(met == 2);
}

TEST_CASE("parallel: there are no more threads than asked for")
{
    for (const int threads : {1, 3}) {
        ThreadCounter counter;
        parallel_for_each(40, 4, threads, [&](int) {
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
        std::atomic<int> done = 0;
        const auto task = [&](int number) {
            ++done;
            if (number == 5) {
                throw std::runtime_error("five");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        };
        CHECK_THROWS_AS(parallel_for_each(1000, 10, threads, task), std::runtime_error);
        CHECK(done >= 6);
        CHECK(done < 1000);
    }

    // Many at a time.
    const auto fail = [](int) { throw std::runtime_error("all"); };
    CHECK_THROWS_AS(parallel_for_each(100, 1, 8, fail), std::runtime_error);
}

TEST_CASE("threads: a render uses as many as it is told to")
{
    // Even when there is only a pixel for each.
    for (const int side : {64, 2}) {
        for (const int threads : {1, 4}) {
            const MeetingIntegrator integrator(threads);
            static_cast<void>(
                render(Scene{}, integrator, {.width = side, .height = side, .threads = threads}));
            CHECK(integrator.threads() == threads);
        }
    }

    for (const int threads : {0, -1}) {
        CHECK_THROWS_AS(render(Scene{}, AmbientIntegrator{}, {.threads = threads}),
                        std::invalid_argument);
    }
}

TEST_CASE("threads: the image is the same with any number")
{
    const Scene mirror = load_scene(test::scene_path("mirror.json"));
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
                const Vec3 direction =
                    scene.camera.generate_ray(image_x, image_y, aspect).direction;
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
