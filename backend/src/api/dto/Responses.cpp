#include "api/dto/Responses.hpp"

#include <cmath>
#include <string>
#include <variant>

#include "application/algorithms/AlgorithmCatalog.hpp"

namespace sp::api {

namespace {

Json distance(double value) {
  return std::isinf(value) ? Json(nullptr) : Json(value);
}

Json vertex(int value) {
  return value < 0 ? Json(nullptr) : Json(value);
}

std::string_view actionId(DijkstraAction action) {
  switch (action) {
    case DijkstraAction::SourceInitialized: return "source_initialized";
    case DijkstraAction::VertexExtracted: return "vertex_extracted";
    case DijkstraAction::EdgeExamined: return "edge_examined";
    case DijkstraAction::EdgeRelaxed: return "edge_relaxed";
    case DijkstraAction::EdgeNotRelaxed: return "edge_not_relaxed";
    case DijkstraAction::VertexSettled: return "vertex_settled";
    case DijkstraAction::AlgorithmFinished: return "algorithm_finished";
  }
  return "unknown";
}

}  // namespace

Json Responses::catalog() {
  Json algorithms = Json::array();
  for (const auto& algorithm : AlgorithmCatalog::algorithms()) {
    Json queues = Json::array();
    for (auto queue : algorithm.supported_queues) {
      queues.push_back(AlgorithmCatalog::toId(queue));
    }
    algorithms.push_back({{"id", algorithm.id},
                          {"name", algorithm.name},
                          {"queues", queues},
                          {"traceable", algorithm.traceable}});
  }

  Json queues = Json::array();
  for (const auto& queue : AlgorithmCatalog::queues()) {
    queues.push_back({{"id", queue.id}, {"name", queue.name}});
  }

  return {{"algorithms", algorithms}, {"queues", queues}};
}

Json Responses::generators() {
  Json generators = Json::array();
  for (const auto& info : GraphGenerator::generators()) {
    generators.push_back(
        {{"id", info.id}, {"name", info.name}, {"description", info.description}});
  }
  return {{"generators", generators}};
}

Json Responses::graph(const GraphConfig& graph) {
  Json edges = Json::array();
  for (const auto& edge : graph.edges) {
    edges.push_back({{"from", edge.from}, {"to", edge.to}, {"weight", edge.weight}});
  }
  return {{"vertexCount", graph.vertex_count}, {"directed", graph.directed}, {"edges", edges}};
}

Json Responses::step(std::size_t index, const DijkstraCommand& c) {
  Json json{{"index", index}, {"action", actionId(c.action)}};

  switch (c.action) {
    case DijkstraAction::SourceInitialized:
    case DijkstraAction::VertexExtracted:
      json["vertex"] = c.vertex;
      json["oldDistance"] = distance(c.old_distance);
      json["newDistance"] = distance(c.new_distance);
      break;
    case DijkstraAction::EdgeExamined:
      json["vertex"] = c.vertex;
      json["otherVertex"] = c.other_vertex;
      json["edgeWeight"] = c.edge_weight;
      break;
    case DijkstraAction::EdgeRelaxed:
    case DijkstraAction::EdgeNotRelaxed:
      json["vertex"] = c.vertex;
      json["otherVertex"] = c.other_vertex;
      json["edgeWeight"] = c.edge_weight;
      json["oldDistance"] = distance(c.old_distance);
      json["newDistance"] = distance(c.new_distance);
      break;
    case DijkstraAction::VertexSettled:
      json["vertex"] = c.vertex;
      break;
    case DijkstraAction::AlgorithmFinished:
      break;
  }
  return json;
}

namespace {

std::string_view actionId(DuanAction action) {
  switch (action) {
    case DuanAction::AlgorithmStarted: return "algorithm_started";
    case DuanAction::CallStarted: return "call_started";
    case DuanAction::PivotRound: return "pivot_round";
    case DuanAction::EdgeRelaxed: return "edge_relaxed";
    case DuanAction::PivotsChosen: return "pivots_chosen";
    case DuanAction::QueueInserted: return "queue_inserted";
    case DuanAction::QueuePrepended: return "queue_prepended";
    case DuanAction::QueuePulled: return "queue_pulled";
    case DuanAction::VertexExtracted: return "vertex_extracted";
    case DuanAction::VerticesCompleted: return "vertices_completed";
    case DuanAction::CallFinished: return "call_finished";
    case DuanAction::AlgorithmFinished: return "algorithm_finished";
  }
  return "unknown";
}

Json distances(const std::vector<double>& values) {
  Json array = Json::array();
  for (double value : values) {
    array.push_back(distance(value));
  }
  return array;
}

}  // namespace

Json Responses::step(std::size_t index, const DuanCommand& c) {
  Json json{{"index", index}, {"action", actionId(c.action)}};

  switch (c.action) {
    case DuanAction::AlgorithmStarted:
      json["k"] = c.parameters.k;
      json["t"] = c.parameters.t;
      json["levels"] = c.level;
      break;
    case DuanAction::CallStarted:
      json["level"] = c.level;
      json["bound"] = distance(c.bound);
      json["sources"] = c.vertices;
      break;
    case DuanAction::PivotRound:
      json["level"] = c.level;
      json["round"] = c.round;
      json["vertices"] = c.vertices;
      break;
    case DuanAction::EdgeRelaxed:
      json["level"] = c.level;
      json["vertex"] = c.vertex;
      json["otherVertex"] = c.other_vertex;
      json["edgeWeight"] = c.edge_weight;
      json["oldDistance"] = distance(c.old_distance);
      json["newDistance"] = distance(c.new_distance);
      break;
    case DuanAction::PivotsChosen:
      json["level"] = c.level;
      json["pivots"] = c.vertices;
      json["reached"] = c.others;
      json["overflow"] = c.overflow;
      break;
    case DuanAction::QueueInserted:
      json["level"] = c.level;
      json["vertex"] = c.vertex;
      json["key"] = distance(c.new_distance);
      break;
    case DuanAction::QueuePrepended:
      json["level"] = c.level;
      json["vertices"] = c.vertices;
      json["keys"] = distances(c.keys);
      break;
    case DuanAction::QueuePulled:
      json["level"] = c.level;
      json["batch"] = c.vertices;
      json["bound"] = distance(c.bound);
      break;
    case DuanAction::VertexExtracted:
      json["vertex"] = c.vertex;
      json["distance"] = distance(c.new_distance);
      break;
    case DuanAction::VerticesCompleted:
      json["level"] = c.level;
      json["vertices"] = c.vertices;
      break;
    case DuanAction::CallFinished:
      json["level"] = c.level;
      json["bound"] = distance(c.bound);
      json["completed"] = c.vertices;
      break;
    case DuanAction::AlgorithmFinished:
      break;
  }
  return json;
}

Json Responses::simulation(const SimulationResult& result) {
  Json steps = Json::array();
  std::visit(
      [&steps](const auto& commands) {
        for (std::size_t i = 0; i < commands.size(); ++i) {
          steps.push_back(step(i, commands[i]));
        }
      },
      result.events);

  Json distances = Json::array();
  for (double d : result.distances) {
    distances.push_back(distance(d));
  }
  Json predecessors = Json::array();
  for (int p : result.predecessors) {
    predecessors.push_back(vertex(p));
  }

  return {
      {"algorithm", AlgorithmCatalog::toId(result.config.algorithm)},
      {"queue", AlgorithmCatalog::toId(result.config.queue)},
      {"source", result.config.source},
      {"stepCount", steps.size()},
      {"steps", steps},
      {"result", {{"distances", distances}, {"predecessors", predecessors}}},
  };
}

Json Responses::benchmark(const BenchmarkConfig& config, const BenchmarkResult& result) {
  const auto& g = config.graph;
  Json graph{
      {"type", GraphGenerator::toId(g.type)},
      {"averageDegree", g.average_degree},
      {"directed", g.directed},
      {"connected", g.connected},
      {"minWeight", g.min_weight},
      {"maxWeight", g.max_weight},
      {"integerWeights", g.integer_weights},
      {"seed", g.seed},
  };

  Json measurements = Json::array();
  for (const auto& m : result.measurements) {
    measurements.push_back({
        {"algorithm", AlgorithmCatalog::toId(m.variant.algorithm)},
        {"queue", AlgorithmCatalog::toId(m.variant.queue)},
        {"vertexCount", m.vertex_count},
        {"edgeCount", m.edge_count},
        {"timesMs", m.times_ms},
        {"meanMs", m.mean_ms},
        {"medianMs", m.median_ms},
        {"minMs", m.min_ms},
        {"maxMs", m.max_ms},
        {"stddevMs", m.stddev_ms},
        {"matchesReference", m.matches_reference},
    });
  }

  return {{"graph", graph},
          {"source", 0},
          {"repetitions", config.repetitions},
          {"threads", result.threads},
          {"measurements", measurements}};
}

Json Responses::error(std::string_view code, std::string_view message, std::string_view field) {
  Json error{{"code", code}, {"message", message}};
  if (!field.empty()) {
    error["field"] = field;
  }
  return {{"error", error}};
}

}  // namespace sp::api
