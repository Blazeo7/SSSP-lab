#pragma once

#include <httplib.h>

#include "api/dto/JsonReader.hpp"

namespace sp::api {

// Parses the request body as JSON; a malformed body is reported as a ValidationError (400).
inline Json parseJsonBody(const httplib::Request& request) {
  if (request.body.empty()) {
    throw ValidationError("", "request body must be a JSON object");
  }
  try {
    return Json::parse(request.body);
  } catch (const Json::parse_error& e) {
    throw ValidationError("", std::string("malformed JSON: ") + e.what());
  }
}

inline void sendJson(httplib::Response& response, const Json& body, int status = 200) {
  response.status = status;
  response.set_content(body.dump(), "application/json");
}

}  // namespace sp::api
