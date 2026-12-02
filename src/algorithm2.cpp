
#include "algorithm2.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

Algorithm2::Algorithm2(const Graph& graph)
    : Algorithm2(
          graph,
          0,
          graph.vertexCount() - 1
      )
{
}

Algorithm2::Algorithm2(
    const Graph& graph,
    int source,
    int target
)
    : graph_(graph),
      source_(source),
      target_(target),
      cuts_(),
      hybridThreshold_(4),
      runStatistics_(),
      storeCuts_(true),
      totalCutCount_(0),
      fingerprint_()
{
    if (graph_.vertexCount() < 2) {
        throw std::invalid_argument(
            "graph must contain at least two vertices"
        );
    }

    if (!graph_.validVertex(source_) ||
        !graph_.validVertex(target_)) {
        throw std::invalid_argument(
            "invalid source or target vertex"
        );
    }

    if (source_ == target_) {
        throw std::invalid_argument(
            "source and target must be different"
        );
    }
}

void Algorithm2::run_enumerate_2020()
{
    cuts_.clear();
    totalCutCount_ = 0;
    fingerprint_.reset();
    enumerateWithStrategy(0);
}

void Algorithm2::run_enumerate_articulation()
{
    cuts_.clear();
    totalCutCount_ = 0;
    fingerprint_.reset();
    enumerateWithStrategy(1);
}

void Algorithm2::run_enumerate_hybrid()
{
    cuts_.clear();
    totalCutCount_ = 0;
    fingerprint_.reset();
    enumerateWithStrategy(2);
}

void Algorithm2::run_enumerate_hybrid(std::size_t threshold)
{
    setHybridThreshold(threshold);
    run_enumerate_hybrid();
}

void Algorithm2::setHybridThreshold(std::size_t threshold)
{
    if (threshold == 0) {
        throw std::invalid_argument("hybrid threshold must be greater than zero");
    }
    hybridThreshold_ = threshold;
}

std::size_t Algorithm2::getHybridThreshold() const
{
    return hybridThreshold_;
}

const BranchStatistics& Algorithm2::getRunStatistics() const
{
    return runStatistics_;
}

const std::vector<Cut>& Algorithm2::cuts() const
{
    return cuts_;
}

std::size_t Algorithm2::cutCount() const
{
    return totalCutCount_;
}

void Algorithm2::setStoreCuts(bool enabled)
{
    storeCuts_ = enabled;
    if (!enabled) {
        cuts_.clear();
    }
}

const CutFingerprint& Algorithm2::getCutFingerprint() const
{
    return fingerprint_;
}

void Algorithm2::recordCut(const Cut& cut)
{
    std::uint64_t edgeXor = 0;
    std::uint64_t edgeSum = 0;
    for (int edgeId : cut.edges()) {
        std::uint64_t z = static_cast<std::uint64_t>(edgeId) + 0x9e3779b97f4a7c15ULL;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        z ^= (z >> 31);
        edgeXor ^= z;
        edgeSum += z;
    }
    std::uint64_t h = edgeXor ^ (edgeSum + 0x517cc1b727220a95ULL);
    h ^= static_cast<std::uint64_t>(cut.edgeCount()) * 0x9e3779b185ebca87ULL;
    h ^= static_cast<std::uint64_t>(cut.size()) * 0xc2b2ae3d27d4eb4fULL;
    h = (h ^ (h >> 33)) * 0xff51afd7ed558ccdULL;
    h = (h ^ (h >> 33)) * 0xc4ceb9fe1a85ec53ULL;
    h ^= (h >> 33);

    auto mix = [](std::uint64_t x) {
        x += 0x9e3779b97f4a7c15ULL;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        return x ^ (x >> 31);
    };
    const std::uint64_t h1 = mix(h);
    const std::uint64_t h2 = mix(h ^ 0x243f6a8885a308d3ULL);
    const std::uint64_t h3 = mix(h ^ 0x13198a2e03707344ULL);
    fingerprint_.xorHash ^= h1;
    fingerprint_.sumHash += h2;
    fingerprint_.squaredSumHash += h3 * h3;
    ++totalCutCount_;
    ++runStatistics_.minimalCuts;
    if (storeCuts_) {
        cuts_.push_back(cut);
    }
}

// Keep the original internal entry point aligned with the articulation variant.
void Algorithm2::enumerateAllCuts()
{
    enumerateWithStrategy(1);
}

// Run one of the three canonical recursive enumeration strategies.
// strategy: 0 = 2020, 1 = articulation, 2 = hybrid.

void Algorithm2::enumerateWithStrategy(int strategy)
{
    if (strategy < 0 || strategy > 2) {
        throw std::invalid_argument("invalid enumeration strategy");
    }

    runStatistics_.reset();
    totalCutCount_ = 0;
    fingerprint_.reset();
    cuts_.clear();
    const int n = graph_.vertexCount();

    std::vector<unsigned char> sourceSide(
        static_cast<std::size_t>(n), 0);
    std::vector<unsigned char> inT(
        static_cast<std::size_t>(n), 1);
    std::vector<unsigned char> initialForbidden(
        static_cast<std::size_t>(n), 0);

    sourceSide[source_] = 1;
    inT[source_] = 0;
    initialForbidden[target_] = 1;

    // reject disconnected initial sink shores.
    if (!isConnectedSide(inT, target_, &runStatistics_)) {
        throw std::invalid_argument(
            "G[V\\{s}] is disconnected. "
            "Use a two-terminal relevant-core instance.");
    }

    const Cut initialCut = buildCut(sourceSide);
    recordCut(initialCut);

    std::function<void(
        const std::vector<unsigned char>&,
        const std::vector<unsigned char>&,
        const std::vector<unsigned char>&,
        const Cut&)> search;

    search = [&, strategy](
        const std::vector<unsigned char>& currentSourceSide,
        const std::vector<unsigned char>& currentT,
        const std::vector<unsigned char>& forbidden,
        const Cut& currentCut) {

        ++runStatistics_.branches;

        // Build the boundary of the current source shore in T.
        std::vector<int> boundary;
        boundary.reserve(static_cast<std::size_t>(n));

        for (int v = 0; v < n; ++v) {
            if (!currentT[v] ||
                forbidden[v] ||
                v == target_) {
                continue;
            }

            for (int neighbor : graph_.neighbors(v)) {
                if (currentSourceSide[neighbor]) {
                    boundary.push_back(v);
                    break;
                }
            }
        }

        runStatistics_.candidates += boundary.size();

        if (boundary.empty()) {
            return;
        }

        // Strategy 0: Algorithm 2 (2020).
        // Test candidates individually, preserving the Python rejection logic.
        if (strategy == 0) {
            std::vector<unsigned char> localExplored = forbidden;
            localExplored[target_] = 1;

            std::vector<unsigned char> rejected(
                static_cast<std::size_t>(n), 0);

            while (true) {
                int v = -1;

                // Select the smallest eligible boundary vertex.
                for (int candidate : boundary) {
                    if (!localExplored[candidate] &&
                        !rejected[candidate]) {
                        v = candidate;
                        break;
                    }
                }

                if (v == -1) {
                    return;
                }

                std::vector<unsigned char> childSourceSide =
                    currentSourceSide;
                std::vector<unsigned char> childT = currentT;

                childSourceSide[v] = 1;
                childT[v] = 0;

                // Python rejects a disconnected child without recursing.
                if (!isConnectedSide(childT, target_, &runStatistics_)) {
                    rejected[v] = 1;
                    continue;
                }

                // Python resets the temporary rejected set after a feasible child.
                std::fill(rejected.begin(), rejected.end(), 0);

                Cut childCut = currentCut;

                // Toggle every edge incident to v (XOR update).
                for (int edgeId = 0;
                     edgeId < graph_.edgeCount();
                     ++edgeId) {
                    const auto edge = graph_.edge(edgeId);

                    if (edge.first != v && edge.second != v) {
                        continue;
                    }

                    if (childCut.contains(edgeId)) {
                        childCut.removeEdge(edgeId);
                    } else {
                        childCut.addEdge(edgeId);
                    }
                }

                recordCut(childCut);

                // Pass the current explored set, before marking v explored,
                // exactly as in the Python implementation.
                search(
                    childSourceSide,
                    childT,
                    localExplored,
                    childCut);

                localExplored[v] = 1;
            }
        }

        // Strategy 1: articulation-point enumeration.
        // Strategy 2: hybrid enumeration.
        std::vector<int> candidates;
        candidates.reserve(boundary.size());

        for (int v : boundary) {
            candidates.push_back(v);
        }

        std::vector<int> feasible;

        if (strategy == 1) {
            // Remove articulation points before branching.
            ++runStatistics_.articulationCalls;
            const std::vector<unsigned char> articulation =
                findArticulationPoints(currentT);

            for (int v : candidates) {
                if (!articulation[v]) {
                    feasible.push_back(v);
                }
            }
        } else {
            // Hybrid: choose the feasibility oracle using candidate count.
            if (candidates.size() >= hybridThreshold_) {
                ++runStatistics_.articulationCalls;
                const std::vector<unsigned char> articulation =
                    findArticulationPoints(currentT);

                for (int v : candidates) {
                    if (!articulation[v]) {
                        feasible.push_back(v);
                    }
                }
            } else {
                // Check each candidate by testing connectivity of T \ {v}.
                for (int v : candidates) {
                    std::vector<unsigned char> childT = currentT;
                    childT[v] = 0;

                    if (isConnectedSide(childT, target_, &runStatistics_)) {
                        feasible.push_back(v);
                    }
                }
            }
        }

        // Canonical sibling order: ascending vertex identifiers.
        // Only feasible siblings contribute to the inherited forbidden set.
        std::vector<unsigned char> earlier(
            static_cast<std::size_t>(n), 0);

        for (int v : feasible) {
            std::vector<unsigned char> childSourceSide =
                currentSourceSide;
            std::vector<unsigned char> childT = currentT;
            std::vector<unsigned char> childForbidden = forbidden;

            childSourceSide[v] = 1;
            childT[v] = 0;

            for (int u = 0; u < n; ++u) {
                if (earlier[u]) {
                    childForbidden[u] = 1;
                }
            }

            Cut childCut = currentCut;

            // Toggle every edge incident to v.
            for (int edgeId = 0;
                 edgeId < graph_.edgeCount();
                 ++edgeId) {
                const auto edge = graph_.edge(edgeId);

                if (edge.first != v && edge.second != v) {
                    continue;
                }

                if (childCut.contains(edgeId)) {
                    childCut.removeEdge(edgeId);
                } else {
                    childCut.addEdge(edgeId);
                }
            }

            // Python emits only feasible children and recurses only into them.
            recordCut(childCut);

            search(
                childSourceSide,
                childT,
                childForbidden,
                childCut);

            earlier[v] = 1;
        }
    };

    search(sourceSide, inT, initialForbidden, initialCut);
}

// Enumerate children in the fixed vertex order.
// Vertices are ordered by their integer identifiers.
void Algorithm2::enumerateRecursive(
    std::vector<unsigned char> sourceSide,
    std::vector<unsigned char> inT,
    std::vector<unsigned char> forbidden,
    const Cut& currentCut
)
{
    const int n = graph_.vertexCount();

    const std::vector<unsigned char> articulation =
        findArticulationPoints(inT);

    std::vector<int> Q;
    Q.reserve(static_cast<std::size_t>(n));

    // Build bd(S,T) \ (F union AP(G[T]) union {t}).
    for (int v = 0; v < n; ++v) {
        if (!inT[v] ||
            forbidden[v] ||
            articulation[v] ||
            v == target_) {
            continue;
        }

        bool boundaryVertex = false;

        for (int neighbor : graph_.neighbors(v)) {
            if (sourceSide[neighbor]) {
                boundaryVertex = true;
                break;
            }
        }

        if (boundaryVertex) {
            Q.push_back(v);
        }
    }

    // Q is already sorted by vertex identifier.
    for (std::size_t j = 0; j < Q.size(); ++j) {
        const int v = Q[j];

        std::vector<unsigned char> childSourceSide =
            sourceSide;

        std::vector<unsigned char> childT = inT;

        std::vector<unsigned char> childForbidden =
            forbidden;

        childSourceSide[v] = 1;
        childT[v] = 0;

        // Update the cut by toggling every edge incident to v.
        // This implements the XOR update of the pseudocode.
        Cut childCut = currentCut;

        for (int edgeId = 0;
             edgeId < graph_.edgeCount();
             ++edgeId) {
            const auto [u, w] = graph_.edge(edgeId);

            if (u != v && w != v) {
                continue;
            }

            if (childCut.contains(edgeId)) {
                childCut.removeEdge(edgeId);
            } else {
                childCut.addEdge(edgeId);
            }
        }

        // F_j = F union {v_i : i < j}.
        for (std::size_t i = 0; i < j; ++i) {
            childForbidden[Q[i]] = 1;
        }

        // Since v is not an articulation point of connected
        // G[T], G[T \ {v}] remains connected.
        cuts_.push_back(childCut);

        enumerateRecursive(
            std::move(childSourceSide),
            std::move(childT),
            std::move(childForbidden),
            childCut
        );
    }
}

// Find articulation points of the induced subgraph G[T].
std::vector<unsigned char> Algorithm2::findArticulationPoints(
    const std::vector<unsigned char>& inT
) const
{
    const int n = graph_.vertexCount();

    std::vector<int> discovery(
        static_cast<std::size_t>(n),
        -1
    );

    std::vector<int> low(
        static_cast<std::size_t>(n),
        -1
    );

    std::vector<unsigned char> articulation(
        static_cast<std::size_t>(n),
        0
    );

    int timer = 0;

    for (int v = 0; v < n; ++v) {
        if (inT[v] && discovery[v] == -1) {
            articulationDfs(
                v,
                -1,
                inT,
                discovery,
                low,
                articulation,
                timer
            );
        }
    }

    return articulation;
}

void Algorithm2::articulationDfs(
    int vertex,
    int parent,
    const std::vector<unsigned char>& inT,
    std::vector<int>& discovery,
    std::vector<int>& low,
    std::vector<unsigned char>& articulation,
    int& timer
) const
{
    discovery[vertex] = timer;
    low[vertex] = timer;
    ++timer;

    int children = 0;

    for (int neighbor : graph_.neighbors(vertex)) {
        if (!inT[neighbor]) {
            continue;
        }

        if (discovery[neighbor] == -1) {
            ++children;

            articulationDfs(
                neighbor,
                vertex,
                inT,
                discovery,
                low,
                articulation,
                timer
            );

            low[vertex] = std::min(
                low[vertex],
                low[neighbor]
            );

            if (parent != -1 &&
                low[neighbor] >= discovery[vertex]) {
                articulation[vertex] = 1;
            }
        } else if (neighbor != parent) {
            low[vertex] = std::min(
                low[vertex],
                discovery[neighbor]
            );
        }
    }

    if (parent == -1 && children > 1) {
        articulation[vertex] = 1;
    }
}

bool Algorithm2::isConnectedSide(
    const std::vector<unsigned char>& side,
    int startVertex,
    BranchStatistics* statistics
) const
{
    if (statistics != nullptr) {
        ++statistics->connectivityTests;
    }

    if (!graph_.validVertex(startVertex) ||
        !side[startVertex]) {
        return false;
    }

    std::vector<unsigned char> visited(
        static_cast<std::size_t>(graph_.vertexCount()),
        0
    );

    std::vector<int> queue;
    queue.reserve(
        static_cast<std::size_t>(graph_.vertexCount())
    );

    queue.push_back(startVertex);
    visited[startVertex] = 1;

    std::size_t position = 0;
    std::size_t visitedCount = 0;
    std::size_t expectedCount = 0;

    for (int v = 0; v < graph_.vertexCount(); ++v) {
        if (side[v]) {
            ++expectedCount;
        }
    }

    while (position < queue.size()) {
        const int current = queue[position++];
        ++visitedCount;

        for (int neighbor : graph_.neighbors(current)) {
            if (!side[neighbor] || visited[neighbor]) {
                continue;
            }

            visited[neighbor] = 1;
            queue.push_back(neighbor);
        }
    }

    return visitedCount == expectedCount;
}

Cut Algorithm2::buildCut(
    const std::vector<unsigned char>& sourceSide
) const
{
    Cut cut(graph_.edgeCount());

    for (int edgeId = 0;
         edgeId < graph_.edgeCount();
         ++edgeId) {
        const auto [u, v] = graph_.edge(edgeId);

        if (sourceSide[u] != sourceSide[v]) {
            cut.addEdge(edgeId);
        }
    }

    return cut;
}

bool Algorithm2::isMinimalSTCut(
    const std::vector<unsigned char>& sourceSide,
    BranchStatistics* statistics
) const
{
    if (statistics != nullptr) {
        ++statistics->minimalityTests;
    }

    if (!sourceSide[source_] || sourceSide[target_]) {
        return false;
    }

    if (!isConnectedSide(
            sourceSide,
            source_,
            statistics)) {
        return false;
    }

    std::vector<unsigned char> targetSide(
        static_cast<std::size_t>(graph_.vertexCount()),
        0
    );

    for (int v = 0; v < graph_.vertexCount(); ++v) {
        targetSide[v] = !sourceSide[v];
    }

    return isConnectedSide(
        targetSide,
        target_,
        statistics
    );
}

void Algorithm2::enumerateSourceSides(
    int vertexIndex,
    std::vector<unsigned char>& sourceSide
)
{
    const int n = graph_.vertexCount();

    if (vertexIndex >= n) {
        if (!isMinimalSTCut(sourceSide, nullptr)) {
            return;
        }

        const Cut candidate = buildCut(sourceSide);

        if (!containsCut(cuts_, candidate)) {
            cuts_.push_back(candidate);
        }

        return;
    }

    if (vertexIndex == source_ ||
        vertexIndex == target_) {
        enumerateSourceSides(vertexIndex + 1, sourceSide);
        return;
    }

    sourceSide[vertexIndex] = 0;

    enumerateSourceSides(vertexIndex + 1, sourceSide);

    sourceSide[vertexIndex] = 1;

    enumerateSourceSides(vertexIndex + 1, sourceSide);

    sourceSide[vertexIndex] = 0;
}

bool Algorithm2::containsCut(
    const std::vector<Cut>& cuts,
    const Cut& candidate
) const
{
    for (const Cut& cut : cuts) {
        if (cut == candidate) {
            return true;
        }
    }

    return false;
}

std::vector<Cut> Algorithm2::enumerateRange(
    std::size_t beginMask,
    std::size_t endMask,
    BranchStatistics* statistics
) const
{
    std::vector<Cut> result;

    const int n = graph_.vertexCount();

    std::vector<int> freeVertices;
    freeVertices.reserve(
        static_cast<std::size_t>(n - 2)
    );

    for (int v = 0; v < n; ++v) {
        if (v != source_ && v != target_) {
            freeVertices.push_back(v);
        }
    }

    const std::size_t freeCount = freeVertices.size();

    if (freeCount >= std::numeric_limits<std::size_t>::digits) {
        throw std::overflow_error(
            "graph is too large for exhaustive enumeration"
        );
    }

    const std::size_t combinations =
        std::size_t{1} << freeCount;

    if (beginMask >= combinations) {
        return result;
    }

    endMask = std::min(endMask, combinations);

    if (beginMask >= endMask) {
        return result;
    }

    std::vector<unsigned char> sourceSide(
        static_cast<std::size_t>(n),
        0
    );

    for (std::size_t mask = beginMask;
         mask < endMask;
         ++mask) {
        if (statistics != nullptr) {
            ++statistics->candidates;
        }

        std::fill(sourceSide.begin(), sourceSide.end(), 0);

        sourceSide[source_] = 1;

        for (std::size_t i = 0; i < freeCount; ++i) {
            if (mask & (std::size_t{1} << i)) {
                sourceSide[freeVertices[i]] = 1;
            }
        }

        if (!isMinimalSTCut(sourceSide, statistics)) {
            continue;
        }

        result.push_back(buildCut(sourceSide));

        if (statistics != nullptr) {
            ++statistics->minimalCuts;
        }
    }

    return result;
}

void Algorithm2::initializeBranch(
    Algorithm2Branch& branch
) const
{
    branch.beginMask = 0;
    branch.endMask = 0;
    branch.statistics.reset();
}

std::vector<Algorithm2Branch> Algorithm2::splitBranches(
    int requestedBranches
) const
{
    std::vector<Algorithm2Branch> branches;

    if (requestedBranches < 1) {
        requestedBranches = 1;
    }

    const int freeVertexCount = graph_.vertexCount() - 2;

    if (freeVertexCount < 0) {
        return branches;
    }

    if (freeVertexCount >=
        static_cast<int>(std::numeric_limits<std::size_t>::digits)) {
        throw std::overflow_error(
            "graph is too large for exhaustive branch enumeration"
        );
    }

    const std::size_t totalAssignments =
        std::size_t{1} << freeVertexCount;

    const std::size_t branchCount = std::min(
        static_cast<std::size_t>(requestedBranches),
        totalAssignments
    );

    const std::size_t chunk =
        totalAssignments / branchCount +
        (totalAssignments % branchCount != 0);

    branches.reserve(branchCount);

    for (std::size_t i = 0; i < branchCount; ++i) {
        const std::size_t begin = i * chunk;
        const std::size_t end = std::min(
            totalAssignments,
            begin + chunk
        );

        if (begin >= end) {
            continue;
        }

        Algorithm2Branch branch;
        initializeBranch(branch);

        branch.beginMask = begin;
        branch.endMask = end;
        branch.statistics.branches = 1;

        branches.push_back(std::move(branch));
    }

    return branches;
}

std::vector<Algorithm2Branch> Algorithm2::createBranches(
    int requestedBranches
) const
{
    return splitBranches(requestedBranches);
}

std::vector<Cut> Algorithm2::continueFromBranch(
    Algorithm2Branch& branch
) const
{
    branch.statistics.reset();
    branch.statistics.branches = 1;

    return enumerateRange(
        branch.beginMask,
        branch.endMask,
        &branch.statistics
    );
}

std::string CutFingerprint::toString() const
{
    std::ostringstream out;
    out << std::hex << std::setfill('0')
        << std::setw(16) << xorHash << "-"
        << std::setw(16) << sumHash << "-"
        << std::setw(16) << squaredSumHash;
    return out.str();
}
