#pragma once

#include <functional>

namespace lt {

// Call task(begin, end) for the numbers from 0 to count - 1 on several threads. They are
// split into batches of batch_size in a row, and one call stays inside a batch. A thread
// that runs out of batches helps the others with theirs. The caller's thread is one of
// the threads, so with 1 no other is started. If a call throws, no more calls start, and
// the exception comes out of this function.
void parallel_for(int count, int batch_size, int threads,
                  const std::function<void(int, int)>& task);

}  // namespace lt
