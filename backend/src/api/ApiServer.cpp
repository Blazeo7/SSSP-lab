#include "api/ApiServer.hpp"

#include <exception>
#include <stdexcept>

#include "api/Router.hpp"
#include "api/controllers/Http.hpp"
#include "api/dto/JsonReader.hpp"
#include "api/dto/Responses.hpp"

namespace sp::api {

namespace {

constexpr std::size_t kMaxPayloadBytes = 16 * 1024 * 1024;

std::string_view statusCode(int status) {
  switch (status) {
    case 404: return "not_found";
    case 405: return "method_not_allowed";
    case 413: return "payload_too_large";
    default: return status >= 500 ? "internal_error" : "bad_request";
  }
}

}  // namespace

ApiServer::ApiServer()
    : simulation_controller_(simulation_service_), benchmark_controller_(benchmark_service_) {
  configure();
}

void ApiServer::configure() {
  server_.set_payload_max_length(kMaxPayloadBytes);

  // The UI is served from a different origin during development.
  server_.set_default_headers({
      {"Access-Control-Allow-Origin", "*"},
      {"Access-Control-Allow-Methods", "GET, POST, OPTIONS"},
      {"Access-Control-Allow-Headers", "Content-Type"},
  });
  server_.Options(".*", [](const httplib::Request&, httplib::Response& res) { res.status = 204; });

  Router::registerRoutes(server_, Controllers{algorithm_controller_, graph_controller_,
                                              simulation_controller_, benchmark_controller_});

  server_.set_exception_handler(
      [](const httplib::Request&, httplib::Response& res, const std::exception_ptr& ep) {
        try {
          std::rethrow_exception(ep);
        } catch (const ValidationError& e) {
          sendJson(res, Responses::error("validation_error", e.message(), e.field()), 400);
        } catch (const std::invalid_argument& e) {
          // Domain preconditions (e.g. Graph::add_edge) that slipped past validation.
          sendJson(res, Responses::error("invalid_argument", e.what()), 400);
        } catch (const std::out_of_range& e) {
          sendJson(res, Responses::error("invalid_argument", e.what()), 400);
        } catch (const std::bad_alloc&) {
          sendJson(res, Responses::error("internal_error", "out of memory"), 500);
        } catch (const std::exception& e) {
          sendJson(res, Responses::error("internal_error", e.what()), 500);
        } catch (...) {
          sendJson(res, Responses::error("internal_error", "unknown error"), 500);
        }
      });

  // Errors produced by httplib itself (unknown route, oversized body, ...) have no body yet.
  server_.set_error_handler([](const httplib::Request& req, httplib::Response& res) {
    if (res.body.empty()) {
      const std::string message =
          res.status == 404 ? "no route for " + req.method + " " + req.path : "request failed";
      sendJson(res, Responses::error(statusCode(res.status), message), res.status);
    }
    return httplib::Server::HandlerResponse::Handled;
  });
}

bool ApiServer::listen(const std::string& host, int port) {
  return server_.listen(host, port);
}

int ApiServer::bindToAnyPort(const std::string& host) {
  return server_.bind_to_any_port(host);
}

bool ApiServer::listenAfterBind() {
  return server_.listen_after_bind();
}

void ApiServer::stop() {
  server_.stop();
}

}  // namespace sp::api
