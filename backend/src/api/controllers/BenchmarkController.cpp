#include "api/controllers/BenchmarkController.hpp"

#include "api/controllers/Http.hpp"
#include "api/dto/Requests.hpp"
#include "api/dto/Responses.hpp"
#include "api/validation/RequestValidator.hpp"

namespace sp::api {

void BenchmarkController::run(const httplib::Request& request, httplib::Response& response) const {
  const Json body = parseJsonBody(request);
  const BenchmarkConfig config = RequestValidator::validate(BenchmarkRequestDto::fromJson(body));
  sendJson(response, Responses::benchmark(config, service_.run(config)));
}

}  // namespace sp::api
