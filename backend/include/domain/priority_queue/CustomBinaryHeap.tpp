#pragma once

#include "domain/priority_queue/CustomBinaryHeap.hpp"

#include <cmath>
#include <stdexcept>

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
typename CustomBinaryHeap<T, Compare>::Handle CustomBinaryHeap<T, Compare>::push(
    const Value& value) {
  if (std::isnan(value.priority)) {
    throw std::invalid_argument("Priority cannot be NaN");
  }

  const Handle handle = value.nodeId;
  if (handle >= position_.size()) {
    position_.resize(handle + 1, npos);
  }
  if (position_[handle] != npos) {
    throw std::invalid_argument("Node is already present in the priority queue");
  }

  heap_.push_back(value);
  position_[handle] = heap_.size() - 1;
  siftUp(heap_.size() - 1);
  return handle;
}

template <typename T, typename Compare>
typename CustomBinaryHeap<T, Compare>::Value CustomBinaryHeap<T, Compare>::pop() {
  if (heap_.empty()) {
    throw std::out_of_range("Priority queue is empty");
  }

  const Value minimum = heap_.front();
  position_[minimum.nodeId] = npos;

  const Value last = heap_.back();
  heap_.pop_back();
  if (!heap_.empty()) {
    place(0, last);
    siftDown(0);
  }
  return minimum;
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::decreaseKey(Handle handle, double newPriority) {
  if (std::isnan(newPriority)) {
    throw std::invalid_argument("Priority cannot be NaN");
  }
  if (handle >= position_.size() || position_[handle] == npos) {
    throw std::invalid_argument("Invalid or expired priority queue handle");
  }

  const std::size_t index = position_[handle];
  if (newPriority > heap_[index].priority) {
    throw std::invalid_argument("New priority must not be greater than the current priority");
  }

  heap_[index].priority = newPriority;
  siftUp(index);
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::clear() {
  for (const Value& value : heap_) {
    position_[value.nodeId] = npos;
  }
  heap_.clear();
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::siftUp(std::size_t index) {
  const Value moving = heap_[index];
  while (index > 0) {
    const std::size_t parent = (index - 1) / 2;
    // compare_(a, b) is true when a has lower precedence than b (max-heap convention).
    if (!compare_(heap_[parent], moving)) {
      break;
    }
    place(index, heap_[parent]);
    index = parent;
  }
  place(index, moving);
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::siftDown(std::size_t index) {
  const std::size_t count = heap_.size();
  const Value moving = heap_[index];
  while (true) {
    std::size_t child = 2 * index + 1;
    if (child >= count) {
      break;
    }
    if (child + 1 < count && compare_(heap_[child], heap_[child + 1])) {
      ++child;
    }
    if (!compare_(moving, heap_[child])) {
      break;
    }
    place(index, heap_[child]);
    index = child;
  }
  place(index, moving);
}

template <typename T, typename Compare>
void CustomBinaryHeap<T, Compare>::place(std::size_t index, const Value& value) {
  heap_[index] = value;
  position_[value.nodeId] = index;
}

}  // namespace sp
