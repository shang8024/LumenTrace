#pragma once

#include <functional>

namespace lt {

// Call task(0), task(1) and so on up to task(count - 1). Several threads share the
// calls: each takes the next one when it is done with its last. The caller's thread
// is one of them, so with 1 no other is started.
//
// If a call throws, no more calls start, and the exception comes out of this
// function.
void parallel_for(int count, int threads, const std::function<void(int)>& task);

}  // namespace lt
