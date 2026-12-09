#include "render/parallel.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

namespace lt {
namespace {

// Put batch counters on separate cache lines to avoid false sharing.
struct alignas(64) Batch {
    std::atomic<int> next = 0;  // The first number that no call is for yet.
    int end = 0;
};

}  // namespace

void parallel_for(int count, int batch_size, int threads,
                  const std::function<void(int, int)>& task)
{
    std::vector<Batch> batches(static_cast<std::size_t>((count + batch_size - 1) / batch_size));
    int first = 0;
    for (Batch& batch : batches) {
        batch.next = first;
        batch.end = std::min(first + batch_size, count);
        first = batch.end;
    }

    std::atomic<std::size_t> next_batch = 0;
    std::exception_ptr error;
    std::mutex error_mutex;

    const auto finish = [&](Batch& batch) {
        while (true) {
            // Claim chunks before work stealing begins to reduce atomic contention.
            const bool alone = next_batch < batches.size();
            const int size = alone ? std::max(1, batch_size / 16) : 1;
            const int begin = batch.next.fetch_add(size);
            if (begin >= batch.end) {
                return;
            }
            task(begin, std::min(begin + size, batch.end));
        }
    };

    const auto work = [&] {
        try {
            for (std::size_t i = next_batch++; i < batches.size(); i = next_batch++) {
                finish(batches[i]);
            }

            for (Batch& batch : batches) {
                if (batch.next < batch.end) {
                    finish(batch);
                }
            }
        } catch (...) {
            for (Batch& batch : batches) {
                batch.next = batch.end;
            }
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
        // Continue with the threads that started successfully.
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
