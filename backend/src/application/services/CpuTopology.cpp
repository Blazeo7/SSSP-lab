#include "application/services/CpuTopology.hpp"

#include <pthread.h>
#include <sched.h>

#include <cerrno>
#include <compare>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>

namespace sp {

namespace {

struct CoreId {
  int package;
  int core;
  auto operator<=>(const CoreId&) const = default;
};

int readTopology(int cpu, const std::string& field) {
  const std::string path =
      "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/topology/" + field;
  std::ifstream in(path);
  int value = -1;
  if (!(in >> value)) {
    throw std::runtime_error("Cannot read " + path);
  }
  return value;
}

CoreId coreOf(int cpu) {
  return {readTopology(cpu, "physical_package_id"), readTopology(cpu, "core_id")};
}

std::vector<int> allowedCpus() {
  cpu_set_t set;
  CPU_ZERO(&set);
  if (sched_getaffinity(0, sizeof(set), &set) != 0) {
    throw std::system_error(errno, std::generic_category(), "sched_getaffinity");
  }
  std::vector<int> cpus;
  for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
    if (CPU_ISSET(cpu, &set)) {
      cpus.push_back(cpu);
    }
  }
  return cpus;
}

}  // namespace

std::vector<int> physicalCoreCpus() {
  std::set<CoreId> seen;
  std::vector<int> cpus;
  for (int cpu : allowedCpus()) {
    if (seen.insert(coreOf(cpu)).second) {
      cpus.push_back(cpu);
    }
  }
  return cpus;
}

std::vector<int> benchmarkWorkerCpus() {
  std::vector<int> cpus = physicalCoreCpus();
  if (cpus.size() <= 1) {
    return cpus;
  }
  const CoreId reserved = coreOf(0);
  std::erase_if(cpus, [&](int cpu) { return coreOf(cpu) == reserved; });
  return cpus;
}

void pinCurrentThread(int cpu) {
  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(cpu, &set);
  if (const int error = pthread_setaffinity_np(pthread_self(), sizeof(set), &set); error != 0) {
    throw std::system_error(error, std::generic_category(), "pthread_setaffinity_np");
  }
}

}  // namespace sp
