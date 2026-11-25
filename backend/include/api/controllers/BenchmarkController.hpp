#pragma once

#include <httplib.h>

#include "application/services/BenchmarkService.hpp"

namespace sp::api {

// POST /api/benchmarks — times every (algorithm, queue) variant on generated graphs of
// increasing size. Synchronous: the response arrives when all measurements are done.
class BenchmarkController {
 public:
  explicit BenchmarkController(BenchmarkService& service) : service_(service) {}

  void run(const httplib::Request& request, httplib::Response& response) const;

 private:
  BenchmarkService& service_;
};

}  // namespace sp::api
