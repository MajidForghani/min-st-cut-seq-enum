#ifndef MINIMAL_CUT_ALGORITHM2_H
#define MINIMAL_CUT_ALGORITHM2_H

#include "cut.h"
#include "graph.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct BranchStatistics {
    std::size_t candidates = 0;
    std::size_t minimalCuts = 0;
    std::size_t connectivityTests = 0;
    std::size_t minimalityTests = 0;
    std::size_t repositoryQueries = 0;
    std::size_t prunedBranches = 0;
    std::size_t branches = 0;
    std::size_t articulationCalls = 0;

    void reset() {
        candidates = minimalCuts = connectivityTests = minimalityTests = 0;
        repositoryQueries = prunedBranches = branches = articulationCalls = 0;
    }
};

struct CutFingerprint {
    std::uint64_t xorHash = 0;
    std::uint64_t sumHash = 0;
    std::uint64_t squaredSumHash = 0;
    void reset() { xorHash = sumHash = squaredSumHash = 0; }
    std::string toString() const;
};

struct Algorithm2Branch {
    std::size_t beginMask = 0;
    std::size_t endMask = 0;
    BranchStatistics statistics;
};

class Algorithm2 {
public:
    explicit Algorithm2(const Graph& graph);
    Algorithm2(const Graph& graph, int source, int target);

    void run_enumerate_2020();
    void run_enumerate_articulation();
    void run_enumerate_hybrid();
    void run_enumerate_hybrid(std::size_t threshold);

    void setHybridThreshold(std::size_t threshold);
    std::size_t getHybridThreshold() const;
    const BranchStatistics& getRunStatistics() const;
    const std::vector<Cut>& cuts() const;
    std::size_t cutCount() const;

    void setStoreCuts(bool enabled);
    const CutFingerprint& getCutFingerprint() const;

    void enumerateAllCuts();
    std::vector<Algorithm2Branch> splitBranches(int requestedBranches) const;
    std::vector<Algorithm2Branch> createBranches(int requestedBranches) const;
    std::vector<Cut> continueFromBranch(Algorithm2Branch& branch) const;

private:
    const Graph& graph_;
    int source_;
    int target_;
    std::vector<Cut> cuts_;
    std::size_t hybridThreshold_;
    BranchStatistics runStatistics_;
    bool storeCuts_;
    std::size_t totalCutCount_;
    CutFingerprint fingerprint_;

    void recordCut(const Cut& cut);
    void enumerateWithStrategy(int strategy);
    void enumerateRecursive(std::vector<unsigned char> sourceSide,
                            std::vector<unsigned char> inT,
                            std::vector<unsigned char> forbidden,
                            const Cut& currentCut);
    std::vector<unsigned char> findArticulationPoints(
        const std::vector<unsigned char>& side) const;
    void articulationDfs(int vertex, int parent,
                         const std::vector<unsigned char>& side,
                         std::vector<int>& discovery,
                         std::vector<int>& low,
                         std::vector<unsigned char>& articulation,
                         int& time) const;
    bool isConnectedSide(const std::vector<unsigned char>& side,
                         int startVertex,
                         BranchStatistics* statistics) const;
    Cut buildCut(const std::vector<unsigned char>& sourceSide) const;
    bool isMinimalSTCut(const std::vector<unsigned char>& sourceSide,
                        BranchStatistics* statistics) const;
    void enumerateSourceSides(int vertexIndex,
                              std::vector<unsigned char>& sourceSide);
    bool containsCut(const std::vector<Cut>& cuts, const Cut& candidate) const;
    std::vector<Cut> enumerateRange(std::size_t beginMask,
                                    std::size_t endMask,
                                    BranchStatistics* statistics) const;
    void initializeBranch(Algorithm2Branch& branch) const;
};

#endif