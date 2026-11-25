#pragma once

#include <cstddef>
#include <limits>
#include <vector>

namespace sp {

// Indexed binary min-heap written without external libraries.
// Values need `nodeId` (dense, used as the handle) and `priority` members.
// A position table maps each nodeId to its heap slot, so decreaseKey is O(log n).
// Sifting moves a "hole" instead of swapping, which halves the writes.
template <typename T, typename Compare>
class CustomBinaryHeap {
 public:
  using Value = T;
  using Handle = std::size_t;

  CustomBinaryHeap() = default;

  [[nodiscard]] bool empty() const noexcept;
  [[nodiscard]] std::size_t size() const noexcept;
  [[nodiscard]] const Value& top() const;
  [[nodiscard]] Handle push(const Value& value);
  [[nodiscard]] Value pop();

  // Updates the priority of an existing element.
  void decreaseKey(Handle handle, double newPriority);

  // Removes all elements. Keeps the allocated buffers for reuse.
  void clear();

 private:
  static constexpr std::size_t npos = std::numeric_limits<std::size_t>::max();

  Compare compare_;
  std::vector<Value> heap_;
  std::vector<std::size_t> position_;

  void siftUp(std::size_t index);
  void siftDown(std::size_t index);
  void place(std::size_t index, const Value& value);
};

}  // namespace sp

#include "domain/priority_queue/CustomBinaryHeap.tpp"
