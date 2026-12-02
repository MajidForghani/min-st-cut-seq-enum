#include "algorithm2.h"
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv) {
    if (argc < 3 || argc > 4) {
        std::cerr << "Usage: serial_check GRAPH {2020|ABA|Hybrid} [theta]\n";
        return 2;
    }
    try {
        const std::string method = argv[2];
        Graph graph;
        if (!graph.loadFromFile(argv[1]) || graph.vertexCount() < 2)
            throw std::runtime_error("Could not load the graph");
        Algorithm2 solver(graph, 0, graph.vertexCount() - 1);
        solver.setStoreCuts(false);
        if (method == "2020" && argc == 3) solver.run_enumerate_2020();
        else if (method == "ABA" && argc == 3) solver.run_enumerate_articulation();
        else if (method == "Hybrid") {
            std::size_t pos = 0;
            const std::string arg = argc == 4 ? argv[3] : "2";
            const auto theta = std::stoul(arg, &pos);
            if (!theta || pos != arg.size() || arg.find_first_not_of("0123456789") != std::string::npos)
                throw std::runtime_error("theta must be a positive integer");
            solver.run_enumerate_hybrid(theta);
        } else throw std::runtime_error("Invalid method or arguments");
        const auto& f = solver.getCutFingerprint();
        std::cout << graph.vertexCount() << ',' << graph.edgeCount() << ',' << solver.cutCount()
                  << std::hex << std::setfill('0') << ',' << std::setw(16) << f.xorHash
                  << ',' << std::setw(16) << f.sumHash << ',' << std::setw(16) << f.squaredSumHash << '\n';
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
