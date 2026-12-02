
#include "graph.h"

#include <fstream>
#include <algorithm>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <queue>
#include <vector>
#include <utility>

Graph::Graph()
    : vertex_count_(0) {
}

Graph::Graph(int vertex_count)
    : vertex_count_(0) {
    setVertexCount(vertex_count);
}

void Graph::clear() {
    vertex_count_ = 0;
    edges_.clear();
    adjacency_.clear();
}

void Graph::setVertexCount(int vertex_count) {
    if (vertex_count < 0) {
        throw std::invalid_argument("vertex count cannot be negative");
    }

    vertex_count_ = vertex_count;
    adjacency_.assign(vertex_count_, {});
    edges_.clear();
}

void Graph::addEdge(int u, int v) {
    ensureVertex(u);
    ensureVertex(v);

    if (u == v) {
        throw std::invalid_argument("self-loops are not supported");
    }

    edges_.emplace_back(u, v);

    adjacency_[u].push_back(v);
    adjacency_[v].push_back(u);
}

bool Graph::loadFromFile(const std::string& filename) {
    std::ifstream input(filename);

    if (!input.is_open()) {
        return false;
    }

    std::string line;
    int vertex_count = -1;
    int edge_count = -1;

    // Read the first non-comment line.
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }

        std::istringstream iss(line);

        if (!(iss >> vertex_count >> edge_count)) {
            return false;
        }

        break;
    }

    if (vertex_count < 0 || edge_count < 0) {
        return false;
    }

    clear();
    setVertexCount(vertex_count);

    int edges_read = 0;

    while (edges_read < edge_count && std::getline(input, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }

        std::istringstream iss(line);

        int u;
        int v;

        if (!(iss >> u >> v)) {
            clear();
            return false;
        }

        if (!validVertex(u) || !validVertex(v) || u == v) {
            clear();
            return false;
        }

        addEdge(u, v);
        ++edges_read;
    }

    if (edges_read != edge_count) {
        clear();
        return false;
    }

    // Remove non-terminal degree-one vertices.
    // Vertex 0 is the source and the last vertex is the sink.
    if (vertex_count_ >= 2) {
        removeNonTerminalDegreeOneVertices(
            0,
            vertex_count_ - 1
        );
        if (!retainTerminalBlocks(0, vertex_count_ - 1)) {
            clear();
            return false;
        }
    }

    return true;
}

void Graph::removeNonTerminalDegreeOneVertices(int source, int sink) {
    if (!validVertex(source) || !validVertex(sink) || source == sink) {
        throw std::invalid_argument("invalid source or sink");
    }

    // Initially, all vertices are active.
    std::vector<bool> active(vertex_count_, true);

    // Current degree of each vertex.
    std::vector<int> degree(vertex_count_, 0);

    for (int v = 0; v < vertex_count_; ++v) {
        degree[v] = static_cast<int>(adjacency_[v].size());
    }

    // Queue of non-terminal degree-one vertices.
    std::queue<int> candidates;

    for (int v = 0; v < vertex_count_; ++v) {
        if (v != source && v != sink && degree[v] == 1) {
            candidates.push(v);
        }
    }

    // Repeatedly remove degree-one vertices.
    while (!candidates.empty()) {
        int v = candidates.front();
        candidates.pop();

        // Skip vertices that have already been removed
        // or whose degree is no longer one.
        if (!active[v] || degree[v] != 1) {
            continue;
        }

        // Find the only active neighbor.
        int neighbor = -1;

        for (int u : adjacency_[v]) {
            if (active[u]) {
                neighbor = u;
                break;
            }
        }

        if (neighbor == -1) {
            continue;
        }

        // Remove vertex v.
        active[v] = false;
        degree[v] = 0;

        // Its neighbor loses one incident edge.
        --degree[neighbor];

        // The neighbor may now become a degree-one
        // non-terminal vertex.
        if (neighbor != source &&
            neighbor != sink &&
            degree[neighbor] == 1) {

            candidates.push(neighbor);
        }
    }

    // Create a mapping from old vertex IDs to new vertex IDs.
    // The original order is preserved.
    std::vector<int> new_id(vertex_count_, -1);

    int new_vertex_count = 0;

    for (int v = 0; v < vertex_count_; ++v) {
        if (active[v]) {
            new_id[v] = new_vertex_count;
            ++new_vertex_count;
        }
    }

    // Rebuild the graph using only active vertices.
    Graph reduced_graph(new_vertex_count);

    for (const auto& e : edges_) {
        int u = e.first;
        int v = e.second;

        if (active[u] && active[v]) {
            reduced_graph.addEdge(new_id[u], new_id[v]);
        }
    }

    // Replace the current graph with the reduced graph.
    vertex_count_ = reduced_graph.vertex_count_;
    edges_ = std::move(reduced_graph.edges_);
    adjacency_ = std::move(reduced_graph.adjacency_);
}

bool Graph::retainTerminalBlocks(int source, int sink) {
    const int n = vertex_count_, m = edgeCount();
    std::vector<std::vector<std::pair<int, int>>> incident(n);
    for (int i = 0; i < m; ++i) {
        auto [u, v] = edges_[i];
        incident[u].emplace_back(v, i);
        incident[v].emplace_back(u, i);
    }
    std::vector<int> discovery(n, -1), low(n), stack, blockOf(m, -1);
    std::vector<std::vector<int>> tree(n);
    std::vector<int> lastBlock(n, -1);
    int time = 0;
    std::function<void(int, int)> visit = [&](int u, int parentEdge) {
        discovery[u] = low[u] = time++;
        for (auto [v, id] : incident[u]) {
            if (id == parentEdge) continue;
            if (discovery[v] < 0) {
                stack.push_back(id);
                visit(v, id);
                low[u] = std::min(low[u], low[v]);
                if (low[v] >= discovery[u]) {
                    const int block = static_cast<int>(tree.size());
                    tree.emplace_back();
                    int e;
                    do {
                        e = stack.back();
                        stack.pop_back();
                        blockOf[e] = block;
                        for (int w : {edges_[e].first, edges_[e].second}) {
                            if (lastBlock[w] == block) continue;
                            lastBlock[w] = block;
                            tree[block].push_back(w);
                            tree[w].push_back(block);
                        }
                    } while (e != id);
                }
            } else if (discovery[v] < discovery[u]) {
                stack.push_back(id);
                low[u] = std::min(low[u], discovery[v]);
            }
        }
    };
    visit(source, -1);
    if (discovery[sink] < 0) return false;

    // Keep only blocks on the terminal-to-terminal incidence-tree path.
    std::vector<int> parent(tree.size(), -1);
    std::queue<int> next;
    parent[source] = source;
    next.push(source);
    while (!next.empty() && parent[sink] < 0) {
        const int u = next.front();
        next.pop();
        for (int v : tree[u]) {
            if (parent[v] >= 0) continue;
            parent[v] = u;
            next.push(v);
        }
    }
    if (parent[sink] < 0) return false;
    std::vector<bool> keep(tree.size(), false);
    for (int b = sink; b != source; b = parent[b]) {
        if (b < n) continue;
        keep[b] = true;
        for (int v : tree[b]) keep[v] = true;
    }
    std::vector<int> id(n, -1);
    int count = 0;
    for (int v = 0; v < n; ++v)
        if (keep[v]) id[v] = count++;
    Graph reduced(count);
    for (int i = 0; i < m; ++i) {
        if (blockOf[i] < 0 || !keep[blockOf[i]]) continue;
        auto [u, v] = edges_[i];
        reduced.addEdge(id[u], id[v]);
    }
    *this = std::move(reduced);
    return true;
}

int Graph::vertexCount() const {
    return vertex_count_;
}

int Graph::edgeCount() const {
    return static_cast<int>(edges_.size());
}

const std::vector<int>& Graph::neighbors(int vertex) const {
    ensureVertex(vertex);
    return adjacency_[vertex];
}

const std::vector<std::pair<int, int>>& Graph::edges() const {
    return edges_;
}

std::pair<int, int> Graph::edge(int edge_id) const {
    if (!validEdge(edge_id)) {
        throw std::out_of_range("invalid edge id");
    }

    return edges_[edge_id];
}

bool Graph::hasEdge(int u, int v) const {
    ensureVertex(u);
    ensureVertex(v);

    for (int neighbor : adjacency_[u]) {
        if (neighbor == v) {
            return true;
        }
    }

    return false;
}

bool Graph::validVertex(int vertex) const {
    return vertex >= 0 && vertex < vertex_count_;
}

bool Graph::validEdge(int edge_id) const {
    return edge_id >= 0 &&
           edge_id < static_cast<int>(edges_.size());
}

void Graph::ensureVertex(int vertex) const {
    if (!validVertex(vertex)) {
        throw std::out_of_range("invalid vertex id");
    }
}
