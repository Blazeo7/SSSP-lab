#pragma once

#include <string>

#include <httplib.h>

#include "api/controllers/AlgorithmController.hpp"
#include "api/controllers/BenchmarkController.hpp"
#include "api/controllers/GraphController.hpp"
#include "api/controllers/SimulationController.hpp"
#include "application/services/BenchmarkService.hpp"
#include "application/services/SimulationService.hpp"

namespace sp::api {

// Composition root of the HTTP layer: owns services and controllers, registers routes and
// translates exceptions into JSON error responses.
class ApiServer {
 public:
  ApiServer();

  ApiServer(const ApiServer&) = delete;
  ApiServer& operator=(const ApiServer&) = delete;

  // Blocks until stop() is called. Returns false if the address could not be bound.
  bool listen(const std::string& host, int port);
  // Binds to a free port (used by tests); returns the port or -1.
  int bindToAnyPort(const std::string& host);
  bool listenAfterBind();
  void stop();

 private:
  void configure();

  SimulationService simulation_service_;
  BenchmarkService benchmark_service_;

  AlgorithmController algorithm_controller_;
  GraphController graph_controller_;
  SimulationController simulation_controller_;
  BenchmarkController benchmark_controller_;

  httplib::Server server_;
};

}  // namespace sp::api
