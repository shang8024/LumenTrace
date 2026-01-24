#pragma once

#include <functional>

namespace lt {

// Do a task for each number from 0 to count - 1 on several threads. A call of
// task(begin, end) is for the numbers from begin to end - 1.
//
// A thread takes a batch of batch_size numbers in a row, and the next one when it is
// done. When no batch is left, it helps the others with theirs. All the numbers of a
// call are in the same batch. The caller's thread is one of the threads, so with 1
// no other is started.
//
// If a call throws, no more calls start, and the exception comes out of this
// function.
void parallel_for(int count, int batch_size, int threads,
                  const std::function<void(int, int)>& task);

}  // namespace lt
