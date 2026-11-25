#pragma once

#include <httplib.h>

#include "application/services/SimulationService.hpp"

namespace sp::api {

// POST /api/simulations — runs the chosen algorithm on a client graph and returns the full
// step trace plus final distances/predecessors. Stateless: the client owns playback.
class SimulationController {
 public:
  explicit SimulationController(const SimulationService& service) : service_(service) {}

  void simulate(const httplib::Request& request, httplib::Response& response) const;

 private:
  const SimulationService& service_;
};

}  // namespace sp::api
