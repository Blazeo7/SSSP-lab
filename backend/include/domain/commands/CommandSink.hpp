#pragma once

#include <vector>

#include "domain/commands/DijkstraCommand.hpp"

namespace sp {

// Used by the visualizer.
class VectorCommandSink {
 public:
  static constexpr bool enabled = true;

  explicit VectorCommandSink(std::vector<DijkstraCommand>& commands) : commands_(commands) {}

  void emit(const DijkstraCommand& command) { commands_.push_back(command); }

 private:
  std::vector<DijkstraCommand>& commands_;
};

// Used during benchmarks.
class NullCommandSink {
 public:
  static constexpr bool enabled = false;

  void emit(const DijkstraCommand&) noexcept {}
};

}  // namespace sp
