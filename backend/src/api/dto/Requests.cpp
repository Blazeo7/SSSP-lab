#include "api/dto/Requests.hpp"

namespace sp::api {

namespace {

std::string indexPath(const std::string& base, std::size_t index) {
  return base + "[" + std::to_string(index) + "]";
}

}  // namespace

GraphDto GraphDto::fromJson(const JsonReader& json) {
  GraphDto dto;
  dto.graph.vertex_count = json.required<int>("vertexCount");
  dto.graph.directed = json.optional<bool>("directed", true);

  const Json& edges = json.array("edges");
  dto.graph.edges.reserve(edges.size());
  for (std::size_t i = 0; i < edges.size(); ++i) {
    const JsonReader edge(edges[i], indexPath(json.fieldPath("edges"), i));
    dto.graph.edges.push_back(
        {edge.required<int>("from"), edge.required<int>("to"), edge.required<double>("weight")});
  }
  return dto;
}

GeneratorDto GeneratorDto::fromJson(const JsonReader& json) {
  GeneratorDto dto;
  dto.type = json.optional<std::string>("type", "random");
  if (json.has("vertexCount")) {
    dto.vertex_count = json.required<int>("vertexCount");
  }
  dto.average_degree = json.optional<double>("averageDegree", 4.0);
  dto.directed = json.optional<bool>("directed", true);
  dto.connected = json.optional<bool>("connected", true);
  dto.min_weight = json.optional<double>("minWeight", 1.0);
  dto.max_weight = json.optional<double>("maxWeight", 100.0);
  dto.integer_weights = json.optional<bool>("integerWeights", true);
  dto.seed = json.optional<std::uint64_t>("seed", 42);
  return dto;
}

SimulationRequestDto SimulationRequestDto::fromJson(const Json& body) {
  const JsonReader json(body, "");
  SimulationRequestDto dto;
  dto.algorithm = json.optional<std::string>("algorithm", "dijkstra");
  dto.queue = json.optional<std::string>("queue", "binary_heap");
  dto.source = json.optional<int>("source", 0);
  dto.graph = GraphDto::fromJson(json.object("graph"));
  if (json.has("parameters")) {
    const JsonReader parameters = json.object("parameters");
    dto.parameters =
        DuanParametersDto{parameters.required<int>("k"), parameters.required<int>("t")};
  }
  return dto;
}

BenchmarkRequestDto BenchmarkRequestDto::fromJson(const Json& body) {
  const JsonReader json(body, "");
  BenchmarkRequestDto dto;
  dto.graph = GeneratorDto::fromJson(json.object("graph"));
  dto.repetitions = json.optional<int>("repetitions", 5);
  dto.threads = json.optional<int>("threads", 1);

  const Json& counts = json.array("vertexCounts");
  for (std::size_t i = 0; i < counts.size(); ++i) {
    dto.vertex_counts.push_back(JsonReader::convert<int>(counts[i], indexPath("vertexCounts", i)));
  }

  if (json.has("variants")) {
    const Json& variants = json.array("variants");
    dto.variants.emplace();
    for (std::size_t i = 0; i < variants.size(); ++i) {
      const JsonReader variant(variants[i], indexPath("variants", i));
      dto.variants->push_back(
          {variant.required<std::string>("algorithm"), variant.required<std::string>("queue")});
    }
  }
  return dto;
}

}  // namespace sp::api
