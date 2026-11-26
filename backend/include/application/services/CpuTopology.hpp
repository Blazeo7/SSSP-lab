#pragma once

#include <vector>

namespace sp {

// Linux CPU topology (sched_getaffinity + /sys/devices/system/cpu), used to pin benchmark workers.

// One logical CPU per physical core the process may run on (SMT siblings skipped), ascending.
// Empty when the topology is not readable (e.g. the nix build sandbox has no /sys).
[[nodiscard]] std::vector<int> physicalCoreCpus();

// physicalCoreCpus() without the core of CPU 0, which stays free for the server and the OS.
// A single-core machine keeps its only core. Without topology it falls back to the first allowed
// CPU alone (sequential), since SMT siblings can't be told apart.
[[nodiscard]] std::vector<int> benchmarkWorkerCpus();

// Restricts the calling thread to `cpu`. Throws std::system_error on failure.
void pinCurrentThread(int cpu);

}  // namespace sp
