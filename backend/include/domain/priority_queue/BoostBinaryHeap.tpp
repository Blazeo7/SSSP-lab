#include "domain/priority_queue/BoostBinaryHeap.hpp"

namespace sp {

template <typename T, typename Compare>
bool BoostBinaryHeap<T, Compare>::empty() const noexcept {
  return heap_.empty();
}

template <typename T, typename Compare>
std::size_t BoostBinaryHeap<T, Compare>::size() const noexcept {
  return heap_.size();
}

template <typename T, typename Compare>
const typename BoostBinaryHeap<T, Compare>::Value& BoostBinaryHeap<T, Compare>::top() const {
  if (heap_.empty()) {
    throw std::out_of_range("Priority queue is empty");
  }

  return heap_.top();
}

template <typename T, typename Compare>
typename BoostBinaryHeap<T, Compare>::Handle BoostBinaryHeap<T, Compare>::push(const Value& value) {
  return heap_.push(value);
}

template <typename T, typename Compare>
typename BoostBinaryHeap<T, Compare>::Value BoostBinaryHeap<T, Compare>::pop() {
  if (heap_.empty()) {
    throw std::out_of_range("Priority queue is empty");
  }

  Value minimum = heap_.top();
  heap_.pop();

  return minimum;
}

template <typename T, typename Compare>
void BoostBinaryHeap<T, Compare>::decreaseKey(Handle handle, double newPriority) {
  if (newPriority > (*handle).priority) {
    throw std::invalid_argument("New priority must not be greater than the current priority");
  }

  (*handle).priority = newPriority;
  heap_.update(handle);
}

template <typename T, typename Compare>
void BoostBinaryHeap<T, Compare>::clear() {
  heap_.clear();
}

}  // namespace sp
