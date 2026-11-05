#pragma once

#include <cstddef>

namespace sp {

struct QueueEntry {
  std::size_t nodeId;
  double priority;
};

struct QueueEntryCompare {
  bool operator()(const QueueEntry& lhs, const QueueEntry& rhs) const noexcept {
    return lhs.priority > rhs.priority;
  }
};

}  // namespace sp