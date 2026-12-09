#pragma once

#include <functional>

namespace lt {

// Call task(begin, end) on half-open ranges within batches; the caller also runs tasks.
// Worker exceptions propagate after the threads join.
void parallel_for(int count, int batch_size, int threads,
                  const std::function<void(int, int)>& task);

}  // namespace lt
