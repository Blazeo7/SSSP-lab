#include "api/validation/RequestValidator.hpp"

#include <cmath>
#include <string>
#include <utility>

#include "application/algorithms/AlgorithmCatalog.hpp"

namespace sp::api {

namespace {

std::string at(const std::string& base, std::size_t index) {
  return base + "[" + std::to_string(index) + "]";
}

AlgorithmType parseAlgorithm(const std::string& id, const std::string& field) {
  if (auto type = AlgorithmCatalog::parseAlgorithm(id)) {
    return *type;
  }
  throw ValidationError(field, "unknown algorithm '" + id + "' (see GET /api/algorithms)");
}

PriorityQueueType parseQueue(const std::string& id, const std::string& field) {
  if (auto type = AlgorithmCatalog::parseQueue(id)) {
    return *type;
  }
  throw ValidationError(field, "unknown queue '" + id + "' (see GET /api/algorithms)");
}

void requireSupported(AlgorithmType algorithm, PriorityQueueType queue, const std::string& field) {
  if (!AlgorithmCatalog::supports(algorithm, queue)) {
    throw ValidationError(field, "algorithm '" + std::string(AlgorithmCatalog::toId(algorithm)) +
                                     "' does not support queue '" +
                                     std::string(AlgorithmCatalog::toId(queue)) + "'");
  }
}

void validateGraph(const GraphConfig& graph) {
  if (graph.vertex_count < 1 || graph.vertex_count > Limits::kSimulationMaxVertices) {
    throw ValidationError("graph.vertexCount", "must be between 1 and " +
                                                   std::to_string(Limits::kSimulationMaxVertices));
  }
  if (graph.edges.size() > Limits::kSimulationMaxEdges) {
    throw ValidationError("graph.edges",
                          "at most " + std::to_string(Limits::kSimulationMaxEdges) + " edges");
  }
  for (std::size_t i = 0; i < graph.edges.size(); ++i) {
    const auto& edge = graph.edges[i];
    const std::string path = at("graph.edges", i);
    if (edge.from < 0 || edge.from >= graph.vertex_count) {
      throw ValidationError(path + ".from", "vertex index out of range");
    }
    if (edge.to < 0 || edge.to >= graph.vertex_count) {
      throw ValidationError(path + ".to", "vertex index out of range");
    }
    if (!std::isfinite(edge.weight) || edge.weight < 0.0) {
      throw ValidationError(path + ".weight", "must be finite and non-negative");
    }
  }
}

GeneratorConfig toGeneratorConfig(const GeneratorDto& dto, const std::string& base) {
  GeneratorConfig config;
  if (auto type = GraphGenerator::parseType(dto.type)) {
    config.type = *type;
  } else {
    throw ValidationError(base + "type",
                          "unknown generator '" + dto.type + "' (see GET /api/graphs/generators)");
  }
  if (!std::isfinite(dto.average_degree) || dto.average_degree < 0.0) {
    throw ValidationError(base + "averageDegree", "must be finite and non-negative");
  }
  if (!std::isfinite(dto.min_weight) || dto.min_weight < 0.0) {
    throw ValidationError(base + "minWeight", "must be finite and non-negative");
  }
  if (!std::isfinite(dto.max_weight) || dto.max_weight < dto.min_weight) {
    throw ValidationError(base + "maxWeight", "must be finite and >= minWeight");
  }
  if (dto.integer_weights && std::ceil(dto.min_weight) > std::floor(dto.max_weight)) {
    throw ValidationError(base + "maxWeight", "no integer weight lies in [minWeight, maxWeight]");
  }

  config.average_degree = dto.average_degree;
  config.directed = dto.directed;
  config.connected = dto.connected;
  config.min_weight = dto.min_weight;
  config.max_weight = dto.max_weight;
  config.integer_weights = dto.integer_weights;
  config.seed = dto.seed;
  return config;
}

void checkGeneratedSize(const GeneratorConfig& config, int max_vertices, std::size_t max_edges,
                        const std::string& field) {
  if (config.vertex_count < 1 || config.vertex_count > max_vertices) {
    throw ValidationError(field, "must be between 1 and " + std::to_string(max_vertices));
  }
  const std::size_t edges = GraphGenerator::edgeCount(config);
  if (edges > max_edges) {
    throw ValidationError(field, "would generate " + std::to_string(edges) +
                                     " edges, the limit is " + std::to_string(max_edges));
  }
}

}  // namespace

SimulationInput RequestValidator::validate(SimulationRequestDto dto) {
  SimulationInput input;
  input.config.algorithm = parseAlgorithm(dto.algorithm, "algorithm");
  input.config.queue = parseQueue(dto.queue, "queue");
  requireSupported(input.config.algorithm, input.config.queue, "queue");
  if (!AlgorithmCatalog::traceable(input.config.algorithm)) {
    throw ValidationError("algorithm", "has no visualization yet");
  }
  if (dto.parameters) {
    if (input.config.algorithm != AlgorithmType::Duan) {
      throw ValidationError("parameters", "only apply to duan");
    }
    const auto [k, t] = *dto.parameters;
    if (k < 1 || k > Limits::kDuanMaxK) {
      throw ValidationError("parameters.k", "must be in 1.." + std::to_string(Limits::kDuanMaxK));
    }
    if (t < 1 || t > Limits::kDuanMaxT) {
      throw ValidationError("parameters.t", "must be in 1.." + std::to_string(Limits::kDuanMaxT));
    }
    input.config.duan_parameters = DuanParameters{k, t};
  }

  validateGraph(dto.graph.graph);
  if (dto.source < 0 || dto.source >= dto.graph.graph.vertex_count) {
    throw ValidationError("source", "must be a vertex of the graph");
  }
  input.config.source = dto.source;
  input.graph = std::move(dto.graph.graph);
  return input;
}

GeneratorConfig RequestValidator::validateGenerate(const GeneratorDto& dto) {
  GeneratorConfig config = toGeneratorConfig(dto, "");
  if (!dto.vertex_count) {
    throw ValidationError("vertexCount", "is required");
  }
  config.vertex_count = *dto.vertex_count;
  checkGeneratedSize(config, Limits::kSimulationMaxVertices, Limits::kSimulationMaxEdges,
                     "vertexCount");
  return config;
}

BenchmarkConfig RequestValidator::validate(const BenchmarkRequestDto& dto) {
  BenchmarkConfig config;
  config.graph = toGeneratorConfig(dto.graph, "graph.");

  if (dto.repetitions < 1 || dto.repetitions > Limits::kBenchmarkMaxRepetitions) {
    throw ValidationError("repetitions", "must be between 1 and " +
                                             std::to_string(Limits::kBenchmarkMaxRepetitions));
  }
  config.repetitions = dto.repetitions;

  if (dto.threads < 0 || dto.threads > Limits::kBenchmarkMaxThreads) {
    throw ValidationError("threads", "must be between 0 and " +
                                         std::to_string(Limits::kBenchmarkMaxThreads));
  }
  config.threads = dto.threads;

  if (dto.vertex_counts.empty() || dto.vertex_counts.size() > Limits::kBenchmarkMaxSizes) {
    throw ValidationError("vertexCounts", "must contain 1 to " +
                                              std::to_string(Limits::kBenchmarkMaxSizes) + " sizes");
  }
  for (std::size_t i = 0; i < dto.vertex_counts.size(); ++i) {
    GeneratorConfig sized = config.graph;
    sized.vertex_count = dto.vertex_counts[i];
    checkGeneratedSize(sized, Limits::kBenchmarkMaxVertices, Limits::kBenchmarkMaxEdges,
                       at("vertexCounts", i));
  }
  config.vertex_counts = dto.vertex_counts;

  if (dto.variants) {
    if (dto.variants->empty()) {
      throw ValidationError("variants", "must not be empty (omit it to run every combination)");
    }
    for (std::size_t i = 0; i < dto.variants->size(); ++i) {
      const auto& variant = (*dto.variants)[i];
      const std::string path = at("variants", i);
      const AlgorithmType algorithm = parseAlgorithm(variant.algorithm, path + ".algorithm");
      const PriorityQueueType queue = parseQueue(variant.queue, path + ".queue");
      requireSupported(algorithm, queue, path + ".queue");
      config.variants.push_back({algorithm, queue});
    }
  } else {
    for (const auto& algorithm : AlgorithmCatalog::algorithms()) {
      for (PriorityQueueType queue : algorithm.supported_queues) {
        config.variants.push_back({algorithm.type, queue});
      }
    }
  }
  return config;
}

}  // namespace sp::api
