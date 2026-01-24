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

// Memory travels between the cores of a processor in lines of 64 bytes. When threads
// write to the same line they wait for it, even if they write to different parts. So
// each batch has a line to itself.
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
            // Taking numbers one by one shares them best, but an atomic addition can take
            // as long as a short task. So take several until other threads come to help.
            const bool alone = next_batch < batches.size();
            const int size = alone ? std::max(1, batch_size / 16) : 1;
            const int begin = batch.next.fetch_add(size);
            if (begin >= batch.end) {
                return;
            }
            task(begin, std::min(begin + size, batch.end));
        }
    };

    // What each thread does.
    const auto work = [&] {
        try {
            for (std::size_t i = next_batch++; i < batches.size(); i = next_batch++) {
                finish(batches[i]);
            }

            // Help the others.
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
