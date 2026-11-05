#pragma once

#include <cstddef>
#include <limits>
#include <vector>

namespace sp {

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

  // Removes all elements.
  void clear();

 private:
  Compare compare_;

  static constexpr std::size_t npos = std::numeric_limits<std::size_t>::max();

  std::vector<Value> heap_;
  std::vector<std::size_t> position_;

  void siftUp(std::size_t index);
  void siftDown(std::size_t index);
  void swapElements(std::size_t first, std::size_t second);
  void validateHandle(Handle handle) const;
};

}  // namespace sp

#include "priority_queue/CustomBinaryHeap.tpp"