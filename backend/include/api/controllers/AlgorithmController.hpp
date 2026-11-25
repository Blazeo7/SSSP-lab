#pragma once

#include <httplib.h>

namespace sp::api {

// GET /api/algorithms — algorithms, priority queues and which combinations are supported.
class AlgorithmController {
 public:
  void list(const httplib::Request& request, httplib::Response& response) const;
};

}  // namespace sp::api
