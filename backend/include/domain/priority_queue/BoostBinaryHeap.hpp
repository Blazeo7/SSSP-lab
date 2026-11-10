#pragma once

#include <boost/heap/d_ary_heap.hpp>

#include <cstddef>
#include <stdexcept>

namespace sp {

template <typename T, typename Compare>
class BoostBinaryHeap {
 public:
  using Value = T;

  using Heap = boost::heap::d_ary_heap<Value,
                                       boost::heap::arity<2>,
                                       boost::heap::compare<Compare>,
                                       boost::heap::mutable_<true> >;

  using Handle = Heap::handle_type;

  BoostBinaryHeap() = default;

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

#include "domain/priority_queue/BoostBinaryHeap.tpp"
