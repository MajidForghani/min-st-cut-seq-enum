#include "algorithm2.h"
#include <iostream>
#include <functional>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

bool connected(const Graph& g, unsigned shore, int start) {
    unsigned seen = 1u << start;
    std::vector<int> queue{start};
    for (std::size_t i = 0; i < queue.size(); ++i) {
        for (int v : g.neighbors(queue[i])) {
            const unsigned bit = 1u << v;
            if ((shore & bit) && !(seen & bit)) {
                seen |= bit;
                queue.push_back(v);
            }
        }
    }
    return seen == shore;
}

int main() {
    unsigned checked = 0;
    for (int n = 2; n <= 5; ++n) {
        const unsigned full = (1u << n) - 1;
        std::vector<std::pair<int, int>> edges;
        for (int u = 0; u < n; ++u)
            for (int v = u + 1; v < n; ++v) edges.emplace_back(u, v);
        for (unsigned mask = 1; mask < (1u << edges.size()); ++mask) {
            Graph g(n);
            for (unsigned i = 0; i < edges.size(); ++i)
                if (mask & (1u << i)) g.addEdge(edges[i].first, edges[i].second);
            unsigned relevant = 0;
            std::function<void(int, unsigned)> visit = [&](int u, unsigned seen) {
                if (u == n - 1) {
                    relevant |= seen;
                    return;
                }
                for (int v : g.neighbors(u))
                    if (!(seen & (1u << v))) visit(v, seen | (1u << v));
            };
            visit(0, 1);
            if (relevant != full) continue;
            std::set<unsigned> expected;
            for (unsigned s = 1; s < (1u << (n - 1)); s += 2) {
                if (!connected(g, s, 0) || !connected(g, full ^ s, n - 1)) continue;
                unsigned cut = 0;
                for (int i = 0; i < g.edgeCount(); ++i) {
                    auto [u, v] = g.edge(i);
                    if (((s >> u) ^ (s >> v)) & 1u) cut |= 1u << i;
                }
                expected.insert(cut);
            }
            Algorithm2 solver(g, 0, n - 1);
            solver.setStoreCuts(true);
            for (unsigned method = 0; method <= 4; ++method) {
                if (method == 0) solver.run_enumerate_2020();
                else if (method == 1) solver.run_enumerate_articulation();
                else solver.run_enumerate_hybrid(method - 1);
                std::set<unsigned> actual;
                for (const auto& cut : solver.cuts()) {
                    unsigned bits = 0;
                    for (int i = 0; i < g.edgeCount(); ++i)
                        if (cut.contains(i)) bits |= 1u << i;
                    actual.insert(bits);
                }
                if (actual != expected || solver.cuts().size() != expected.size() ||
                    solver.cutCount() != expected.size()) {
                    std::cerr << "Mismatch: n=" << n << ", mask=" << mask
                              << ", method=" << method << '\n';
                    return 1;
                }
            }
            ++checked;
        }
    }
    std::cout << "Exact cut-set agreement on " << checked << " small graphs.\n";
}
