#pragma once

#include <concepts>
#include <cstddef>

namespace sp {

template <typename Q>
concept PriorityQueue = requires(Q queue,
                                 const Q constQueue,
                                 const typename Q::Value& value,
                                 typename Q::Handle handle,
                                 double priority) {
  typename Q::Value;
  typename Q::Handle;

  { constQueue.empty() } -> std::convertible_to<bool>;
  { constQueue.size() } -> std::convertible_to<std::size_t>;

  { constQueue.top() } -> std::same_as<const typename Q::Value&>;

  { queue.push(value) } -> std::same_as<typename Q::Handle>;

  { queue.pop() } -> std::same_as<typename Q::Value>;

  { queue.decreaseKey(handle, priority) } -> std::same_as<void>;

  { queue.clear() } -> std::same_as<void>;
};

}  // namespace sp