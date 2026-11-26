#pragma once

#include <vector>

namespace sp {

// Linux CPU topology (sched_getaffinity + /sys/devices/system/cpu), used to pin benchmark workers.

// One logical CPU per physical core the process may run on (SMT siblings skipped), ascending.
[[nodiscard]] std::vector<int> physicalCoreCpus();

// physicalCoreCpus() without the core of CPU 0, which stays free for the server and the OS.
// A single-core machine keeps its only core.
[[nodiscard]] std::vector<int> benchmarkWorkerCpus();

// Restricts the calling thread to `cpu`. Throws std::system_error on failure.
void pinCurrentThread(int cpu);

}  // namespace sp
