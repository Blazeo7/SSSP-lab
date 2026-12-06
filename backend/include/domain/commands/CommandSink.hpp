#pragma once

#include <vector>

namespace sp {

// Used by the visualizer: appends every command to a vector the caller owns.
template <typename Command>
class VectorCommandSink {
 public:
  static constexpr bool enabled = true;

  explicit VectorCommandSink(std::vector<Command>& commands) : commands_(commands) {}

  void emit(const Command& command) { commands_.push_back(command); }

 private:
  std::vector<Command>& commands_;
};

// Used during benchmarks: `enabled = false` lets algorithms skip building commands entirely.
class NullCommandSink {
 public:
  static constexpr bool enabled = false;

  template <typename Command>
  void emit(const Command&) noexcept {}
};

}  // namespace sp
