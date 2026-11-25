#include "api/Router.hpp"

#include "api/controllers/Http.hpp"

namespace sp::api {

void Router::registerRoutes(httplib::Server& server, const Controllers& c) {
  // Lambdas capture `c` by value: it is a small struct of references to controllers owned by
  // ApiServer, while the struct itself is usually a temporary.
  using httplib::Request;
  using httplib::Response;

  server.Get("/api/health", [](const Request&, Response& res) {
    sendJson(res, {{"status", "ok"}});
  });

  server.Get("/api/algorithms",
             [c](const Request& req, Response& res) { c.algorithms.list(req, res); });

  server.Get("/api/graphs/generators",
             [c](const Request& req, Response& res) { c.graphs.generators(req, res); });
  server.Post("/api/graphs/generate",
              [c](const Request& req, Response& res) { c.graphs.generate(req, res); });

  server.Post("/api/simulations",
              [c](const Request& req, Response& res) { c.simulations.simulate(req, res); });

  server.Post("/api/benchmarks",
              [c](const Request& req, Response& res) { c.benchmarks.run(req, res); });
}

}  // namespace sp::api
