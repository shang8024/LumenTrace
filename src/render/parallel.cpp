#include "render/parallel.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

namespace lt {

void parallel_for(int count, int threads, const std::function<void(int)>& task)
{
    std::atomic<int> next = 0;
    std::exception_ptr error;
    std::mutex error_mutex;

    // What each thread does.
    const auto work = [&] {
        try {
            for (int index = next++; index < count; index = next++) {
                task(index);
            }
        } catch (...) {
            next = count;
            const std::lock_guard lock(error_mutex);
            error = std::current_exception();
        }
    };

    std::vector<std::thread> helpers;
    try {
        for (int i = 1; i < std::min(threads, count); ++i) {
            helpers.emplace_back(work);
        }
    } catch (const std::system_error&) {
        // The system has no more threads to give. Make do with the ones there are.
    }
    work();
    for (std::thread& helper : helpers) {
        helper.join();
    }

    if (error) {
        std::rethrow_exception(error);
    }
}

}  // namespace lt
