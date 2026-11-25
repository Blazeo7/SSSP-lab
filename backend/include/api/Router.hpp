#pragma once

#include <httplib.h>

#include "api/controllers/AlgorithmController.hpp"
#include "api/controllers/BenchmarkController.hpp"
#include "api/controllers/GraphController.hpp"
#include "api/controllers/SimulationController.hpp"

namespace sp::api {

struct Controllers {
  const AlgorithmController& algorithms;
  const GraphController& graphs;
  const SimulationController& simulations;
  const BenchmarkController& benchmarks;
};

// The single place that maps (method, path) -> controller action.
class Router {
 public:
  static void registerRoutes(httplib::Server& server, const Controllers& controllers);
};

}  // namespace sp::api
