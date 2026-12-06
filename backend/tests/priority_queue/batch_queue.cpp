#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <random>
#include <vector>

#include "domain/priority_queue/BatchQueue.hpp"

namespace {

using Entry = sp::BatchQueue::Entry;
constexpr double INF = std::numeric_limits<double>::infinity();

TEST(BatchQueueTest, PullReturnsTheSmallestAndASeparator) {
  sp::BatchQueue queue(10);
  queue.reset(3, 100.0);
  for (auto [vertex, key] : {std::pair{0, 50.0}, {1, 20.0}, {2, 80.0}, {3, 30.0}, {4, 60.0}}) {
    queue.insert(vertex, key);
  }

  std::vector<int> pulled;
  EXPECT_EQ(queue.pull(pulled), 60.0);
  std::ranges::sort(pulled);
  EXPECT_EQ(pulled, (std::vector<int>{0, 1, 3}));
  EXPECT_EQ(queue.size(), 2u);

  EXPECT_EQ(queue.pull(pulled), 100.0);  // everything left: the bound separates
  EXPECT_TRUE(queue.empty());
}

TEST(BatchQueueTest, InsertKeepsTheSmallerKey) {
  sp::BatchQueue queue(4);
  queue.reset(1, INF);
  queue.insert(0, 5.0);
  queue.insert(0, 9.0);
  queue.insert(1, 7.0);
  queue.insert(0, 3.0);

  std::vector<int> pulled;
  EXPECT_EQ(queue.pull(pulled), 7.0);
  EXPECT_EQ(pulled, std::vector<int>{0});
}

TEST(BatchQueueTest, BatchPrependGoesFirst) {
  sp::BatchQueue queue(10);
  queue.reset(2, INF);
  queue.insert(0, 40.0);
  queue.insert(1, 50.0);
  const std::vector<Entry> front{{2, 10.0}, {3, 5.0}, {4, 12.0}, {2, 8.0}};
  queue.batchPrepend(front);

  std::vector<int> pulled;
  EXPECT_EQ(queue.pull(pulled), 12.0);
  std::ranges::sort(pulled);
  EXPECT_EQ(pulled, (std::vector<int>{2, 3}));
}

TEST(BatchQueueTest, PullNeverSplitsEqualKeys) {
  sp::BatchQueue queue(10);
  queue.reset(2, INF);
  for (int v = 0; v < 5; ++v) {
    queue.insert(v, 7.0);
  }
  queue.insert(5, 9.0);

  std::vector<int> pulled;
  EXPECT_EQ(queue.pull(pulled), 9.0);
  EXPECT_EQ(pulled.size(), 5u);
}

// Random operations against a map of vertex -> smallest key. A pull must return exactly the
// entries up to the m-th smallest key (m = min(M, size)), and the next key (or the bound).
TEST(BatchQueueTest, MatchesReferenceModel) {
  std::mt19937_64 rng(11);
  for (int round = 0; round < 300; ++round) {
    const int n = 1 + static_cast<int>(rng() % 60);
    const std::size_t batch_size = 1 + rng() % 8;
    const double bound = 1000.0;
    const int key_range = rng() % 2 ? 5 : 900;  // few distinct keys -> many ties

    sp::BatchQueue queue(n);
    queue.reset(batch_size, bound);
    std::map<int, double> model;
    // Pulled keys only grow, so prepends use keys between the last pull and the queue's minimum.
    double floor = 0.0;

    for (int step = 0; step < 400; ++step) {
      const auto op = rng() % 10;
      if (op < 5) {
        const int v = static_cast<int>(rng() % n);
        const double key = floor + static_cast<double>(rng() % key_range);
        if (key >= bound) continue;
        queue.insert(v, key);
        auto [it, added] = model.try_emplace(v, key);
        if (!added) it->second = std::min(it->second, key);
      } else if (op < 7) {
        double minimum = bound;
        for (const auto& [v, key] : model) minimum = std::min(minimum, key);
        if (minimum <= floor) continue;
        std::vector<Entry> entries;
        const int count = static_cast<int>(rng() % 12);
        for (int i = 0; i < count; ++i) {
          const int v = static_cast<int>(rng() % n);
          std::uniform_real_distribution<double> below(floor, minimum);
          const double key = std::floor(below(rng));
          if (key >= minimum || key < floor) continue;
          entries.push_back({v, key});
        }
        queue.batchPrepend(entries);
        for (const Entry& e : entries) {
          auto [it, added] = model.try_emplace(e.vertex, e.key);
          if (!added) it->second = std::min(it->second, e.key);
        }
      } else if (op < 8) {
        const int v = static_cast<int>(rng() % n);
        queue.erase(v);
        model.erase(v);
      } else {
        std::vector<double> keys;
        for (const auto& [v, key] : model) keys.push_back(key);
        std::ranges::sort(keys);

        std::vector<int> pulled;
        const double separator = queue.pull(pulled);
        if (keys.empty()) {
          EXPECT_TRUE(pulled.empty());
          EXPECT_EQ(separator, bound);
          continue;
        }

        const double threshold = keys[std::min(batch_size, keys.size()) - 1];
        std::vector<int> expected;
        double next = bound;
        for (const auto& [v, key] : model) {
          if (key <= threshold) {
            expected.push_back(v);
          } else {
            next = std::min(next, key);
          }
        }
        std::ranges::sort(pulled);
        ASSERT_EQ(pulled, expected) << "round " << round << " step " << step;
        ASSERT_EQ(separator, next) << "round " << round << " step " << step;
        for (const int v : expected) model.erase(v);
        floor = threshold;
      }
      ASSERT_EQ(queue.size(), model.size()) << "round " << round << " step " << step;
      ASSERT_EQ(queue.empty(), model.empty());
    }
  }
}

}  // namespace
