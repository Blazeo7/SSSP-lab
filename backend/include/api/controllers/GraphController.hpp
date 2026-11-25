#pragma once

#include <httplib.h>

namespace sp::api {

// GET  /api/graphs/generators — available graph families.
// POST /api/graphs/generate   — small generated graph for the visualizer.
class GraphController {
 public:
  void generators(const httplib::Request& request, httplib::Response& response) const;
  void generate(const httplib::Request& request, httplib::Response& response) const;
};

}  // namespace sp::api
