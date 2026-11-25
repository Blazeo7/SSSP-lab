#include "api/controllers/SimulationController.hpp"

#include "api/controllers/Http.hpp"
#include "api/dto/Requests.hpp"
#include "api/dto/Responses.hpp"
#include "api/validation/RequestValidator.hpp"

namespace sp::api {

void SimulationController::simulate(const httplib::Request& request,
                                    httplib::Response& response) const {
  const Json body = parseJsonBody(request);
  const SimulationInput input = RequestValidator::validate(SimulationRequestDto::fromJson(body));
  sendJson(response, Responses::simulation(service_.simulate(input.config, input.graph)));
}

}  // namespace sp::api
