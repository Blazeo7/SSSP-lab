#pragma once

#include <cstddef>
#include <vector>

#include "graph/Edge.hpp"

namespace sp {

class Graph {
public:
    explicit Graph(int vertex_count, bool directed = true);

    void add_edge(int from, int to, double weight);

    [[nodiscard]] int vertex_count() const noexcept;
    [[nodiscard]] std::size_t edge_count() const noexcept;
    [[nodiscard]] bool directed() const noexcept;
    [[nodiscard]] const std::vector<Edge>& neighbors(int vertex) const;

private:
    void validate_vertex(int vertex) const;

    int vertex_count_{0};
    bool directed_{true};
    std::size_t edge_count_{0};
    std::vector<std::vector<Edge>> adjacency_;
};

} // namespace sp
