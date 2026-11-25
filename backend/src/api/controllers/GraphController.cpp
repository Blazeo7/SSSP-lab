#include "api/controllers/GraphController.hpp"

#include "api/controllers/Http.hpp"
#include "api/dto/Requests.hpp"
#include "api/dto/Responses.hpp"
#include "api/validation/RequestValidator.hpp"
#include "application/graphs/GraphGenerator.hpp"

namespace sp::api {

void GraphController::generators(const httplib::Request&, httplib::Response& response) const {
  sendJson(response, Responses::generators());
}

void GraphController::generate(const httplib::Request& request,
                               httplib::Response& response) const {
  const Json body = parseJsonBody(request);
  const GeneratorDto dto = GeneratorDto::fromJson(JsonReader(body, ""));
  const GeneratorConfig config = RequestValidator::validateGenerate(dto);
  sendJson(response, Responses::graph(GraphGenerator::generate(config)));
}

}  // namespace sp::api
