#include "priority_queue/CustomBinaryHeap.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace sp {

template <typename T, typename Compare>
bool CustomBinaryHeap<T, Compare>::empty() const noexcept {
  return heap_.empty();
}

template <typename T, typename Compare>
std::size_t CustomBinaryHeap<T, Compare>::size() const noexcept {
  return heap_.size();
}

template <typename T, typename Compare>
const typename CustomBinaryHeap<T, Compare>::Value& CustomBinaryHeap<T, Compare>::top() const {
  if (heap_.empty()) {
    throw std::out_of_range("Priority queue is empty");
  }

  return heap_.front();
}

template <typename T, typename Compare>
typename CustomBinaryHeap<T, Compare>::Handle CustomBinaryHeap<T, Compare>::push(const Value& value) {
  if (std::isnan(value.priority)) {
    throw std::invalid_argument("Priority cannot be NaN");
  }

  const Handle nodeId = value.nodeId;

  if (nodeId >= position_.size()) {
    position_.resize(nodeId + 1, npos);
  }

  if (position_[nodeId] != npos) {
    throw std::invalid_argument("Node is already present in the priority queue");
  }

  heap_.push_back(value);

  const std::size_t index = heap_.size() - 1;
  position_[nodeId] = index;

  siftUp(index);

  return nodeId;
}

template <typename T, typename Compare>
typename CustomBinaryHeap<T, Compare>::Value CustomBinaryHeap<T, Compare>::pop() {
  if (heap_.empty()) {
    throw std::out_of_range("Priority queue is empty");
  }

  Value minimum = heap_.front();

  position_[minimum.nodeId] = npos;

  if (heap_.size() == 1) {
    heap_.pop_back();
    return minimum;
  }

  heap_.front() = std::move(heap_.back());
  heap_.pop_back();

  position_[heap_.front().nodeId] = 0;

  siftDown(0);

  return minimum;
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::decreaseKey(Handle handle, double newPriority) {
  if (std::isnan(newPriority)) {
    throw std::invalid_argument("Priority cannot be NaN");
  }

  validateHandle(handle);

  const std::size_t index = position_[handle];

  if (newPriority > heap_[index].priority) {
    throw std::invalid_argument(
        "New priority must not be greater "
        "than the current priority");
  }

  heap_[index].priority = newPriority;

  siftUp(index);
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::clear() {
  heap_.clear();
  position_.clear();
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::siftUp(std::size_t index) {
  while (index > 0) {
    const std::size_t parent = (index - 1) / 2;

    if (!compare_(heap_[index], heap_[parent])) {
      break;
    }

    swapElements(index, parent);

    index = parent;
  }
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::siftDown(std::size_t index) {
  const std::size_t count = heap_.size();

  while (true) {
    const std::size_t left = 2 * index + 1;
    const std::size_t right = 2 * index + 2;

    std::size_t smallest = index;

    if (left < count && compare_(heap_[left], heap_[smallest])) {
      smallest = left;
    }

    if (right < count && compare_(heap_[right], heap_[smallest])) {
      smallest = right;
    }

    if (smallest == index) {
      break;
    }

    swapElements(index, smallest);

    index = smallest;
  }
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::swapElements(std::size_t first, std::size_t second) {
  std::swap(heap_[first], heap_[second]);

  position_[heap_[first].nodeId] = first;
  position_[heap_[second].nodeId] = second;
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::validateHandle(Handle handle) const {
  if (handle >= position_.size() || position_[handle] == npos) {
    throw std::invalid_argument("Invalid or expired priority queue handle");
  }
}

}  // namespace sp