#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <vector>

#include "domain/priority_queue/CustomBinaryHeap.hpp"
#include "domain/priority_queue/PriorityQueueConcept.hpp"
#include "domain/priority_queue/QueueEntry.hpp"

namespace {

using Heap = sp::CustomBinaryHeap<sp::QueueEntry, sp::QueueEntryCompare>;
static_assert(sp::PriorityQueue<Heap>);

TEST(CustomBinaryHeapTest, PopsInPriorityOrder) {
  Heap heap;
  const std::vector<double> priorities{5.0, 1.0, 4.0, 2.0, 3.0};
  for (std::size_t i = 0; i < priorities.size(); ++i) {
    (void)heap.push({i, priorities[i]});
  }

  EXPECT_EQ(heap.size(), 5u);
  EXPECT_EQ(heap.top().nodeId, 1u);
  std::vector<double> popped;
  while (!heap.empty()) {
    popped.push_back(heap.pop().priority);
  }
  EXPECT_EQ(popped, (std::vector<double>{1.0, 2.0, 3.0, 4.0, 5.0}));
}

TEST(CustomBinaryHeapTest, DecreaseKeyMovesToTop) {
  Heap heap;
  (void)heap.push({0, 1.0});
  (void)heap.push({1, 2.0});
  const auto handle = heap.push({2, 9.0});

  heap.decreaseKey(handle, 0.5);
  EXPECT_EQ(heap.top().nodeId, 2u);
  EXPECT_DOUBLE_EQ(heap.pop().priority, 0.5);
  EXPECT_EQ(heap.pop().nodeId, 0u);
}

TEST(CustomBinaryHeapTest, RejectsInvalidOperations) {
  Heap heap;
  EXPECT_THROW((void)heap.pop(), std::out_of_range);
  EXPECT_THROW((void)heap.top(), std::out_of_range);
  EXPECT_THROW((void)heap.push({0, NAN}), std::invalid_argument);

  const auto handle = heap.push({0, 1.0});
  EXPECT_THROW((void)heap.push({0, 2.0}), std::invalid_argument);
  EXPECT_THROW(heap.decreaseKey(handle, 3.0), std::invalid_argument);
  EXPECT_THROW(heap.decreaseKey(7, 0.0), std::invalid_argument);

  (void)heap.pop();
  EXPECT_THROW(heap.decreaseKey(handle, 0.0), std::invalid_argument);
}

TEST(CustomBinaryHeapTest, ClearAllowsReuse) {
  Heap heap;
  (void)heap.push({0, 1.0});
  (void)heap.push({1, 2.0});
  heap.clear();
  EXPECT_TRUE(heap.empty());

  (void)heap.push({1, 3.0});
  EXPECT_EQ(heap.pop().nodeId, 1u);
}

TEST(CustomBinaryHeapTest, MatchesSortedOrderOnRandomOperations) {
  std::mt19937 rng(42);
  std::uniform_real_distribution<double> dist(0.0, 1000.0);
  constexpr std::size_t count = 2000;

  Heap heap;
  std::vector<double> current(count);
  std::vector<Heap::Handle> handles(count);
  for (std::size_t i = 0; i < count; ++i) {
    current[i] = dist(rng);
    handles[i] = heap.push({i, current[i]});
  }
  for (std::size_t i = 0; i < count; i += 3) {
    current[i] /= 2.0;
    heap.decreaseKey(handles[i], current[i]);
  }

  std::sort(current.begin(), current.end());
  for (const double expected : current) {
    EXPECT_DOUBLE_EQ(heap.pop().priority, expected);
  }
  EXPECT_TRUE(heap.empty());
}

}  // namespace
