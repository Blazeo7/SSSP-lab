#pragma once

#include <variant>
#include <vector>

#include "domain/commands/DijkstraCommand.hpp"
#include "domain/commands/DuanCommand.hpp"

namespace sp {

// The step trace of one simulation; each algorithm has its own command type.
using Trace = std::variant<std::vector<DijkstraCommand>, std::vector<DuanCommand>>;

}  // namespace sp
