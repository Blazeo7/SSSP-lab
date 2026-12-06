#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace sp {

// The partial-order queue D of Duan et al. (arXiv 2504.17033, Lemma 3.3).
//
// Entries live in blocks of about M entries. The blocks are ordered (every key of a block is <=
// every key of the next one), but the entries inside a block are not. Two block sequences exist:
// - D0: blocks added by batchPrepend, smallest first;
// - D1: blocks filled by insert, looked up by their upper bound. A block over M entries is split
//   at its median (keeping groups of equal keys together).
// pull only selects the M smallest entries from the front blocks; nothing is ever fully sorted.
//
// Each vertex appears at most once, with the smallest key it was given. Removal is lazy: emptied
// blocks stay until they reach the front.
class BatchQueue {
 public:
  struct Entry {
    int vertex;
    double key;
  };

  explicit BatchQueue(int vertex_count);

  // Initialize(M, B): empties the queue. Pulls take M entries; every key must stay below `bound`.
  void reset(std::size_t batch_size, double bound);

  [[nodiscard]] bool empty() const noexcept;
  [[nodiscard]] std::size_t size() const noexcept;
  [[nodiscard]] bool contains(int vertex) const;

  // Adds the vertex, or lowers its key. A key not below the stored one is ignored.
  void insert(int vertex, double key);

  // Adds entries whose keys are all smaller than every key already in the queue.
  void batchPrepend(std::span<const Entry> entries);

  // Moves the M smallest entries into `out` (as vertices), plus every other entry whose key equals
  // the largest one taken, so a group of equal keys is never split. Returns the smallest key left,
  // or the bound if the queue is now empty; every key taken is strictly below it.
  double pull(std::vector<int>& out);

  void erase(int vertex);
  void clear();

 private:
  struct Block {
    std::vector<Entry> entries;
    double upper{0.0};
    // A D1 block splits once it holds more entries than this: M, or more after a split that a
    // group of equal keys made lopsided (see split()).
    std::size_t split_at{0};
  };

  struct Location {
    int block{kNone};
    int index{0};
  };

  // Gathered by pull: an entry and whether it came from D1.
  struct Candidate {
    Entry entry;
    bool from_inserted;
  };

  static constexpr int kNone = -1;
  // Staged by batchPrepend; `index` points into staged_.
  static constexpr int kStaged = -2;

  std::size_t batch_size_{1};
  double bound_{0.0};
  std::size_t size_{0};

  std::vector<Block> blocks_;
  std::vector<int> free_blocks_;
  std::vector<Location> locations_;

  // Both sequences are vectors stored back to front, so the front block is back() and taking it
  // is pop_back(). Vectors keep their capacity across runs, unlike std::deque / std::set nodes.
  std::vector<int> prepended_;                       // D0
  std::vector<std::pair<double, int>> inserted_;     // D1: (upper bound, block), bounds distinct

  std::vector<Entry> staged_;
  std::vector<int> new_blocks_;
  std::vector<Candidate> candidates_;
  std::vector<Entry> leftover_prepended_;
  std::vector<Entry> leftover_inserted_;

  int newBlock(double upper);
  void releaseBlock(int block);
  void fillBlock(int block, std::span<const Entry> entries);
  void reindex(int block);
  void remove(int vertex);

  [[nodiscard]] int findInserted(double key) const;
  void addInserted(double upper, int block);

  void split(int block);
  void buildBlocks(std::size_t begin, std::size_t end, std::size_t chunk);
  void takeEqual(double key, std::vector<int>& out);
  [[nodiscard]] double frontMinimum();
};

}  // namespace sp
