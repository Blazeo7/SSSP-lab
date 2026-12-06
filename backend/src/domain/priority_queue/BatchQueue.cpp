#include "domain/priority_queue/BatchQueue.hpp"

#include <algorithm>
#include <iterator>

namespace sp {

namespace {

bool byKey(const BatchQueue::Entry& lhs, const BatchQueue::Entry& rhs) {
  return lhs.key < rhs.key;
}

}  // namespace

BatchQueue::BatchQueue(int vertex_count) : locations_(static_cast<std::size_t>(vertex_count)) {}

void BatchQueue::reset(std::size_t batch_size, double bound) {
  clear();
  batch_size_ = std::max<std::size_t>(batch_size, 1);
  bound_ = bound;
}

bool BatchQueue::empty() const noexcept {
  return size_ == 0;
}

std::size_t BatchQueue::size() const noexcept {
  return size_;
}

bool BatchQueue::contains(int vertex) const {
  return locations_[vertex].block >= 0;
}

void BatchQueue::insert(int vertex, double key) {
  const Location location = locations_[vertex];
  if (location.block >= 0) {
    if (blocks_[location.block].entries[location.index].key <= key) {
      return;
    }
    remove(vertex);
  }

  // The first block whose upper bound is >= key. Every key is below the bound, so a missing block
  // means all D1 blocks were pulled; a new last block covers up to the bound again.
  int block = findInserted(key);
  if (block == kNone) {
    block = newBlock(bound_);
    addInserted(bound_, block);
  }

  auto& entries = blocks_[block].entries;
  locations_[vertex] = {block, static_cast<int>(entries.size())};
  entries.push_back({vertex, key});
  ++size_;

  if (entries.size() > blocks_[block].split_at) {
    split(block);
  }
}

void BatchQueue::batchPrepend(std::span<const Entry> entries) {
  staged_.clear();
  for (const Entry& entry : entries) {
    const Location location = locations_[entry.vertex];
    if (location.block == kStaged) {
      staged_[location.index].key = std::min(staged_[location.index].key, entry.key);
      continue;
    }
    if (location.block >= 0) {
      if (blocks_[location.block].entries[location.index].key <= entry.key) {
        continue;
      }
      remove(entry.vertex);
    }
    locations_[entry.vertex] = {kStaged, static_cast<int>(staged_.size())};
    staged_.push_back(entry);
  }
  if (staged_.empty()) {
    return;
  }
  size_ += staged_.size();

  // One block if it fits, otherwise blocks of at most ceil(M / 2) split at medians.
  const std::size_t chunk = staged_.size() <= batch_size_
                                ? staged_.size()
                                : std::max<std::size_t>(1, (batch_size_ + 1) / 2);
  new_blocks_.clear();
  buildBlocks(0, staged_.size(), chunk);
  for (auto it = new_blocks_.rbegin(); it != new_blocks_.rend(); ++it) {
    prepended_.push_back(*it);
  }
}

double BatchQueue::pull(std::vector<int>& out) {
  out.clear();
  candidates_.clear();

  // The M smallest entries lie in the first blocks of D0 and D1 that hold at least M entries each:
  // every later block of a sequence is >= all of that sequence's earlier blocks.
  std::size_t from_prepended = 0;
  while (!prepended_.empty() && from_prepended < batch_size_) {
    const int block = prepended_.back();
    prepended_.pop_back();
    for (const Entry& entry : blocks_[block].entries) {
      candidates_.push_back({entry, false});
    }
    from_prepended += blocks_[block].entries.size();
    releaseBlock(block);
  }

  std::size_t from_inserted = 0;
  double last_upper = bound_;
  while (!inserted_.empty() && from_inserted < batch_size_) {
    const auto [upper, block] = inserted_.back();
    inserted_.pop_back();
    for (const Entry& entry : blocks_[block].entries) {
      candidates_.push_back({entry, true});
    }
    from_inserted += blocks_[block].entries.size();
    last_upper = upper;
    releaseBlock(block);
  }

  if (candidates_.empty()) {
    return bound_;
  }

  const std::size_t count = std::min(batch_size_, candidates_.size());
  std::nth_element(candidates_.begin(), candidates_.begin() + (count - 1), candidates_.end(),
                   [](const Candidate& lhs, const Candidate& rhs) {
                     return lhs.entry.key < rhs.entry.key;
                   });
  const double threshold = candidates_[count - 1].entry.key;

  leftover_prepended_.clear();
  leftover_inserted_.clear();
  for (const Candidate& candidate : candidates_) {
    if (candidate.entry.key <= threshold) {
      out.push_back(candidate.entry.vertex);
      locations_[candidate.entry.vertex] = {};
      --size_;
    } else if (candidate.from_inserted) {
      leftover_inserted_.push_back(candidate.entry);
    } else {
      leftover_prepended_.push_back(candidate.entry);
    }
  }

  // The rest goes back to the front of the sequence it came from. D1 bounds stay distinct: every
  // remaining D1 block has an upper bound above `last_upper`.
  if (!leftover_prepended_.empty()) {
    const int block = newBlock(threshold);
    fillBlock(block, leftover_prepended_);
    prepended_.push_back(block);
  }
  if (!leftover_inserted_.empty()) {
    const int block = newBlock(last_upper);
    fillBlock(block, leftover_inserted_);
    inserted_.push_back({last_upper, block});  // the new front: below every remaining bound
  }

  takeEqual(threshold, out);
  return frontMinimum();
}

void BatchQueue::erase(int vertex) {
  if (contains(vertex)) {
    remove(vertex);
  }
}

void BatchQueue::clear() {
  for (const int block : prepended_) {
    releaseBlock(block);
  }
  for (const auto& [upper, block] : inserted_) {
    releaseBlock(block);
  }
  prepended_.clear();
  inserted_.clear();
  size_ = 0;
}

// The D1 block a key belongs to: the one with the smallest upper bound >= key, or kNone.
int BatchQueue::findInserted(double key) const {
  // Bounds descend from front to back, so the blocks with bound >= key form a prefix.
  const auto end = std::partition_point(inserted_.begin(), inserted_.end(),
                                        [key](const auto& block) { return block.first >= key; });
  return end == inserted_.begin() ? kNone : std::prev(end)->second;
}

// Adds a D1 block at the position its (distinct) upper bound sorts to. D1 holds a few hundred
// blocks at most (about N / M), so shifting the vector is cheap.
void BatchQueue::addInserted(double upper, int block) {
  const auto position = std::partition_point(
      inserted_.begin(), inserted_.end(), [upper](const auto& entry) { return entry.first > upper; });
  inserted_.insert(position, {upper, block});
}

int BatchQueue::newBlock(double upper) {
  int block;
  if (free_blocks_.empty()) {
    block = static_cast<int>(blocks_.size());
    blocks_.emplace_back();
  } else {
    block = free_blocks_.back();
    free_blocks_.pop_back();
  }
  blocks_[block].upper = upper;
  blocks_[block].split_at = batch_size_;
  return block;
}

// Forgets the block's entries (their locations included) and recycles its storage.
void BatchQueue::releaseBlock(int block) {
  for (const Entry& entry : blocks_[block].entries) {
    if (locations_[entry.vertex].block == block) {
      locations_[entry.vertex] = {};
    }
  }
  blocks_[block].entries.clear();
  free_blocks_.push_back(block);
}

void BatchQueue::fillBlock(int block, std::span<const Entry> entries) {
  blocks_[block].entries.assign(entries.begin(), entries.end());
  reindex(block);
}

void BatchQueue::reindex(int block) {
  const auto& entries = blocks_[block].entries;
  for (std::size_t i = 0; i < entries.size(); ++i) {
    locations_[entries[i].vertex] = {block, static_cast<int>(i)};
  }
}

void BatchQueue::remove(int vertex) {
  const Location location = locations_[vertex];
  auto& entries = blocks_[location.block].entries;
  if (static_cast<std::size_t>(location.index) + 1 != entries.size()) {
    entries[location.index] = entries.back();
    locations_[entries[location.index].vertex].index = location.index;
  }
  entries.pop_back();
  locations_[vertex] = {};
  --size_;
}

// Splits a D1 block at its median: the smaller part becomes a new block just before it. A group of
// keys equal to the median stays on one side, whichever balances the split better, so the later
// block's keys are strictly above the new block's bound and bounds stay distinct.
//
// With many equal keys the split can be lopsided, or impossible if all keys are equal. A block
// that stays large then waits for max(M/2, size/2) more entries before the next attempt, so split
// work stays amortized O(1) per insert instead of O(M) for every insert into that block.
void BatchQueue::split(int block) {
  auto& entries = blocks_[block].entries;
  const std::size_t size = entries.size();
  std::nth_element(entries.begin(), entries.begin() + static_cast<std::ptrdiff_t>(size / 2),
                   entries.end(), byKey);
  const double median = entries[size / 2].key;

  // Arrange as [< median][== median][> median]; either boundary of the middle group can split.
  const auto less = std::partition(entries.begin(), entries.end(),
                                   [median](const Entry& entry) { return entry.key < median; });
  const auto equal = std::partition(less, entries.end(),
                                    [median](const Entry& entry) { return entry.key == median; });
  const auto balance = [size](std::size_t lower) { return std::min(lower, size - lower); };
  const std::size_t below = static_cast<std::size_t>(less - entries.begin());
  const std::size_t through = static_cast<std::size_t>(equal - entries.begin());
  const std::size_t lower_size = balance(below) >= balance(through) ? below : through;

  const auto waitFor = [this](std::size_t remaining) {
    return std::max(batch_size_, remaining + std::max(batch_size_ / 2, remaining / 2));
  };

  if (lower_size == 0 || lower_size == size) {  // every key equal
    blocks_[block].split_at = waitFor(size);
    reindex(block);
    return;
  }

  const auto boundary = entries.begin() + static_cast<std::ptrdiff_t>(lower_size);
  const double lower_upper =
      lower_size == through ? median : std::max_element(entries.begin(), boundary, byKey)->key;
  const int lower = newBlock(lower_upper);  // may reallocate blocks_
  auto& source = blocks_[block].entries;
  const auto source_boundary = source.begin() + static_cast<std::ptrdiff_t>(lower_size);
  blocks_[lower].entries.assign(source.begin(), source_boundary);
  source.erase(source.begin(), source_boundary);
  blocks_[lower].split_at = waitFor(lower_size);
  blocks_[block].split_at = waitFor(source.size());
  reindex(lower);
  reindex(block);
  addInserted(lower_upper, lower);
}

// Recursively splits staged_[begin, end) at medians into blocks of at most `chunk` entries,
// appending them to new_blocks_ in increasing order.
void BatchQueue::buildBlocks(std::size_t begin, std::size_t end, std::size_t chunk) {
  if (end - begin <= chunk) {
    const auto first = staged_.begin() + static_cast<std::ptrdiff_t>(begin);
    const auto last = staged_.begin() + static_cast<std::ptrdiff_t>(end);
    const int block = newBlock(std::max_element(first, last, byKey)->key);
    fillBlock(block, {first, last});
    new_blocks_.push_back(block);
    return;
  }

  const std::size_t middle = begin + (end - begin) / 2;
  std::nth_element(staged_.begin() + static_cast<std::ptrdiff_t>(begin),
                   staged_.begin() + static_cast<std::ptrdiff_t>(middle),
                   staged_.begin() + static_cast<std::ptrdiff_t>(end), byKey);
  buildBlocks(begin, middle, chunk);
  buildBlocks(middle, end, chunk);
}

// Takes every remaining entry equal to `key` (the largest key just pulled). Such entries can only
// sit in the front blocks: a block that keeps a larger entry is followed only by larger ones.
void BatchQueue::takeEqual(double key, std::vector<int>& out) {
  const auto drain = [&](int block) {
    auto& entries = blocks_[block].entries;
    for (std::size_t i = 0; i < entries.size();) {
      if (entries[i].key == key) {
        out.push_back(entries[i].vertex);
        remove(entries[i].vertex);
      } else {
        ++i;
      }
    }
    return entries.empty();
  };

  while (!prepended_.empty() && drain(prepended_.back())) {
    releaseBlock(prepended_.back());
    prepended_.pop_back();
  }
  while (!inserted_.empty() && drain(inserted_.back().second)) {
    releaseBlock(inserted_.back().second);
    inserted_.pop_back();
  }
}

// The smallest key left: each sequence keeps its minimum in its first non-empty block.
double BatchQueue::frontMinimum() {
  while (!prepended_.empty() && blocks_[prepended_.back()].entries.empty()) {
    releaseBlock(prepended_.back());
    prepended_.pop_back();
  }
  while (!inserted_.empty() && blocks_[inserted_.back().second].entries.empty()) {
    releaseBlock(inserted_.back().second);
    inserted_.pop_back();
  }

  double minimum = bound_;
  if (!prepended_.empty()) {
    const auto& entries = blocks_[prepended_.back()].entries;
    minimum = std::min(minimum, std::min_element(entries.begin(), entries.end(), byKey)->key);
  }
  if (!inserted_.empty()) {
    const auto& entries = blocks_[inserted_.back().second].entries;
    minimum = std::min(minimum, std::min_element(entries.begin(), entries.end(), byKey)->key);
  }
  return minimum;
}

}  // namespace sp
