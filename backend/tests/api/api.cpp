#include <gtest/gtest.h>

#include <thread>

#include <httplib.h>

#include "api/ApiServer.hpp"
#include "api/controllers/SimulationController.hpp"
#include "api/dto/JsonReader.hpp"
#include "api/dto/Requests.hpp"
#include "api/validation/RequestValidator.hpp"

namespace {

using sp::api::Json;

Json lineGraphRequest() {
  return Json::parse(R"({
    "algorithm": "dijkstra",
    "queue": "binary_heap",
    "source": 0,
    "graph": {
      "vertexCount": 4,
      "directed": true,
      "edges": [
        { "from": 0, "to": 1, "weight": 2 },
        { "from": 1, "to": 2, "weight": 3 }
      ]
    }
  })");
}

std::string validationField(const Json& body) {
  try {
    (void)sp::api::RequestValidator::validate(sp::api::SimulationRequestDto::fromJson(body));
  } catch (const sp::api::ValidationError& e) {
    return e.field();
  }
  return "<no error>";
}

TEST(RequestValidatorTest, ReportsFieldPathOfInvalidValue) {
  Json body = lineGraphRequest();
  body["graph"]["edges"][1]["weight"] = -1;
  EXPECT_EQ(validationField(body), "graph.edges[1].weight");

  body = lineGraphRequest();
  body["graph"]["edges"][0]["to"] = 9;
  EXPECT_EQ(validationField(body), "graph.edges[0].to");

  body = lineGraphRequest();
  body["graph"]["edges"][0]["from"] = "zero";
  EXPECT_EQ(validationField(body), "graph.edges[0].from");

  body = lineGraphRequest();
  body["queue"] = "pairing_heap";
  EXPECT_EQ(validationField(body), "queue");

  body = lineGraphRequest();
  body["source"] = 4;
  EXPECT_EQ(validationField(body), "source");

  body = lineGraphRequest();
  body.erase("graph");
  EXPECT_EQ(validationField(body), "graph");
}

TEST(RequestValidatorTest, BenchmarkDefaultsToAllVariants) {
  const Json body = Json::parse(R"({ "graph": { "type": "grid" }, "vertexCounts": [100] })");
  const auto config =
      sp::api::RequestValidator::validate(sp::api::BenchmarkRequestDto::fromJson(body));
  EXPECT_EQ(config.variants.size(), 6u);  // 2 algorithms x 3 queues
  EXPECT_EQ(config.repetitions, 5);
  EXPECT_EQ(config.threads, 1);
}

TEST(RequestValidatorTest, BenchmarkRejectsNegativeThreads) {
  const Json body =
      Json::parse(R"({ "graph": { "type": "grid" }, "vertexCounts": [100], "threads": -1 })");
  try {
    (void)sp::api::RequestValidator::validate(sp::api::BenchmarkRequestDto::fromJson(body));
    FAIL() << "expected ValidationError";
  } catch (const sp::api::ValidationError& e) {
    EXPECT_EQ(e.field(), "threads");
  }
}

TEST(RequestValidatorTest, BenchmarkRejectsOversizedGraph) {
  const Json body =
      Json::parse(R"({ "graph": { "type": "complete" }, "vertexCounts": [100, 100000] })");
  try {
    (void)sp::api::RequestValidator::validate(sp::api::BenchmarkRequestDto::fromJson(body));
    FAIL() << "expected ValidationError";
  } catch (const sp::api::ValidationError& e) {
    EXPECT_EQ(e.field(), "vertexCounts[1]");
  }
}

TEST(RequestValidatorTest, SimulationChecksDuanParameters) {
  Json body = lineGraphRequest();
  body["parameters"] = {{"k", 2}, {"t", 1}};
  EXPECT_EQ(validationField(body), "parameters");  // dijkstra takes none

  body["algorithm"] = "duan";
  EXPECT_EQ(validationField(body), "<no error>");
  body["parameters"]["k"] = 0;
  EXPECT_EQ(validationField(body), "parameters.k");
  body["parameters"] = {{"k", 2}, {"t", 9}};
  EXPECT_EQ(validationField(body), "parameters.t");
}

TEST(SimulationControllerTest, ReturnsDuanTrace) {
  sp::SimulationService service;
  sp::api::SimulationController controller(service);

  Json body = lineGraphRequest();
  body["algorithm"] = "duan";
  body["parameters"] = {{"k", 2}, {"t", 1}};
  httplib::Request request;
  request.body = body.dump();
  httplib::Response response;
  controller.simulate(request, response);

  ASSERT_EQ(response.status, 200);
  const Json result = Json::parse(response.body);
  const Json& steps = result["steps"];
  EXPECT_EQ(result["algorithm"], "duan");
  EXPECT_EQ(steps.front()["action"], "algorithm_started");
  EXPECT_EQ(steps.front()["k"], 2);
  EXPECT_EQ(steps.front()["levels"], 2);  // ceil(log2 4) / t
  EXPECT_EQ(steps[1]["action"], "call_started");
  EXPECT_TRUE(steps[1]["bound"].is_null());  // the top call's bound is infinite
  EXPECT_EQ(steps.back()["action"], "algorithm_finished");
  EXPECT_EQ(result["result"]["distances"], Json::parse("[0.0, 2.0, 5.0, null]"));
}

TEST(SimulationControllerTest, ReturnsStepsAndNullForUnreachable) {
  sp::SimulationService service;
  sp::api::SimulationController controller(service);

  httplib::Request request;
  request.body = lineGraphRequest().dump();
  httplib::Response response;
  controller.simulate(request, response);

  ASSERT_EQ(response.status, 200);
  const Json body = Json::parse(response.body);
  EXPECT_EQ(body["stepCount"], body["steps"].size());
  EXPECT_EQ(body["steps"].front()["action"], "source_initialized");
  EXPECT_TRUE(body["steps"].front()["oldDistance"].is_null());
  EXPECT_EQ(body["steps"].back()["action"], "algorithm_finished");
  EXPECT_EQ(body["result"]["distances"], Json::parse("[0.0, 2.0, 5.0, null]"));
  EXPECT_EQ(body["result"]["predecessors"], Json::parse("[null, 0, 1, null]"));
}

class ApiServerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    port_ = server_.bindToAnyPort("127.0.0.1");
    ASSERT_GT(port_, 0);
    thread_ = std::thread([this] { server_.listenAfterBind(); });
  }

  void TearDown() override {
    server_.stop();
    if (thread_.joinable()) thread_.join();
  }

  httplib::Client client() const { return httplib::Client("127.0.0.1", port_); }

  sp::api::ApiServer server_;
  int port_{-1};
  std::thread thread_;
};

TEST_F(ApiServerTest, EndToEnd) {
  auto cli = client();

  auto health = cli.Get("/api/health");
  ASSERT_TRUE(health);
  EXPECT_EQ(health->status, 200);

  auto catalog = cli.Get("/api/algorithms");
  ASSERT_TRUE(catalog);
  const Json algorithms = Json::parse(catalog->body)["algorithms"];
  EXPECT_EQ(algorithms[0]["id"], "dijkstra");
  EXPECT_EQ(algorithms[0]["traceable"], true);
  EXPECT_EQ(algorithms[1]["id"], "duan");
  EXPECT_EQ(algorithms[1]["traceable"], true);

  auto generated = cli.Post("/api/graphs/generate", R"({"type":"grid","vertexCount":9})",
                            "application/json");
  ASSERT_TRUE(generated);
  ASSERT_EQ(generated->status, 200);
  const Json graph = Json::parse(generated->body);
  EXPECT_EQ(graph["vertexCount"], 9);

  Json simulation{{"queue", "fibonacci_heap"}, {"graph", graph}};
  auto simulated = cli.Post("/api/simulations", simulation.dump(), "application/json");
  ASSERT_TRUE(simulated);
  EXPECT_EQ(simulated->status, 200);

  auto benchmark = cli.Post("/api/benchmarks",
                            R"({"graph":{"type":"random"},"vertexCounts":[100],"repetitions":1})",
                            "application/json");
  ASSERT_TRUE(benchmark);
  ASSERT_EQ(benchmark->status, 200);
  const Json measured = Json::parse(benchmark->body);
  EXPECT_EQ(measured["measurements"].size(), 6u);  // 2 algorithms x 3 queues
  EXPECT_EQ(measured["threads"], 1);  // one repetition needs one worker
}

TEST_F(ApiServerTest, ErrorsAreJson) {
  auto cli = client();

  auto malformed = cli.Post("/api/simulations", "{not json", "application/json");
  ASSERT_TRUE(malformed);
  EXPECT_EQ(malformed->status, 400);
  EXPECT_EQ(Json::parse(malformed->body)["error"]["code"], "validation_error");

  Json invalid = lineGraphRequest();
  invalid["source"] = -1;
  auto rejected = cli.Post("/api/simulations", invalid.dump(), "application/json");
  ASSERT_TRUE(rejected);
  EXPECT_EQ(rejected->status, 400);
  EXPECT_EQ(Json::parse(rejected->body)["error"]["field"], "source");

  auto missing = cli.Get("/api/nope");
  ASSERT_TRUE(missing);
  EXPECT_EQ(missing->status, 404);
  EXPECT_EQ(Json::parse(missing->body)["error"]["code"], "not_found");
}

}  // namespace
