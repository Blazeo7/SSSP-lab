#include "api/controllers/AlgorithmController.hpp"

#include "api/controllers/Http.hpp"
#include "api/dto/Responses.hpp"

namespace sp::api {

void AlgorithmController::list(const httplib::Request&, httplib::Response& response) const {
  sendJson(response, Responses::catalog());
}

}  // namespace sp::api
