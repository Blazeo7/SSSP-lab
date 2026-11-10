#pragma once

#include <cstddef>
#include <stdexcept>

#include <boost/heap/fibonacci_heap.hpp>

#include "domain/priority_queue/QueueEntry.hpp"

namespace sp {

template <typename T, typename Compare>
class BoostFibonacciHeap {
 public:
  using Value = T;

  using Heap = boost::heap::
      fibonacci_heap<Value, boost::heap::compare<Compare>, boost::heap::mutable_<true> >;

  using Handle = Heap::handle_type;

  BoostFibonacciHeap() = default;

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
  Heap heap_;
};

}  // namespace sp

#include "domain/priority_queue/BoostFibonacciHeap.tpp"