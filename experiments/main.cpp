
#include "../src/algorithm2.h"
#include "../src/graph.h"
#include "timeout_policy.h"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <new>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr DWORD TIME_LIMIT_MS = 7200UL * 1000UL;
constexpr int HYBRID_THETA = 2;
static_assert(sizeof(SIZE_T) >= 8, "Build for 64-bit Windows");
constexpr SIZE_T MEMORY_LIMIT_BYTES =
    static_cast<SIZE_T>(8ULL * 1024ULL * 1024ULL * 1024ULL);

struct Instance {
    fs::path path;
    std::string id;
    int n = 0;
    int d = 0;
    int repetitionId = 0;
};

struct RunData {
    std::string status = "error";
    std::uint64_t cutCount = 0;
    std::string fingerprintXor;
    std::string fingerprintSum;
    std::string fingerprintSquared;
    std::uint64_t candidates = 0;
    std::uint64_t branches = 0;
    std::uint64_t connectivityTests = 0;
    std::uint64_t articulationCalls = 0;
    double elapsedMs = 0.0;
    double workerWallMs = 0.0;
    double cpuMs = 0.0;
    std::uint64_t peakMemoryBytes = 0;
};

bool parseInstance(const fs::path& path, Instance& out) {
    if (path.extension() != ".txt" ||
        path.filename() == "LICENSE_TopoHub.txt" ||
        path.filename() == "SOURCE_PROVENANCE.txt" ||
        path.filename().string().find(".worker.txt") != std::string::npos) return false;

    out.path = path;
    out.id = path.stem().string();
    out.n = 0;
    out.d = 0;
    out.repetitionId = 0;

    return true;
}

std::string quoteArg(const std::string& value) {
    std::string result = "\"";

    for (char c : value) {
        if (c == '"') result += '\\';
        result += c;
    }

    result += '"';
    return result;
}

std::string algorithmName(int algorithm) {
    if (algorithm == 0) return "2020";
    if (algorithm == 1) return "ABA";
    return "Hybrid-2";
}

void writeWorkerResult(const fs::path& path, const RunData& data) {
    std::ofstream out(path, std::ios::trunc);

    out << data.status << '\n'
        << data.cutCount << '\n'
        << data.fingerprintXor << '\n'
        << data.fingerprintSum << '\n'
        << data.fingerprintSquared << '\n'
        << data.candidates << '\n'
        << data.branches << '\n'
        << data.connectivityTests << '\n'
        << data.articulationCalls << '\n'
        << std::setprecision(17)
        << data.elapsedMs << '\n';
}

RunData readWorkerResult(const fs::path& path) {
    RunData data;
    std::ifstream in(path);

    if (!in) return data;

    std::getline(in, data.status);

    in >> data.cutCount;
    in.ignore((std::numeric_limits<std::streamsize>::max)(), '\n');

    std::getline(in, data.fingerprintXor);
    std::getline(in, data.fingerprintSum);
    std::getline(in, data.fingerprintSquared);

    in >> data.candidates
       >> data.branches
       >> data.connectivityTests
       >> data.articulationCalls
       >> data.elapsedMs;

    if (!in || (data.status == "complete" &&
        (!std::isfinite(data.elapsedMs) || data.elapsedMs <= 0 ||
         data.fingerprintXor.size() != 16 || data.fingerprintSum.size() != 16 ||
         data.fingerprintSquared.size() != 16))) return RunData{};

    return data;
}

int workerMain(const fs::path& graphPath,
               int algorithm,
               const fs::path& resultPath) {
    RunData result;

    try {
        Graph graph;

        if (!graph.loadFromFile(graphPath.string())) {
            result.status = "error";
            writeWorkerResult(resultPath, result);
            return 2;
        }

        const int source = 0;
        const int sink = graph.vertexCount() - 1;

        Algorithm2 solver(graph, source, sink);
        solver.setStoreCuts(false);

        const auto algorithmStart = std::chrono::steady_clock::now();

		if (algorithm == 0) {
			solver.run_enumerate_2020();
		}
		else if (algorithm == 1) {
			solver.run_enumerate_articulation();
		}
		else {
			solver.run_enumerate_hybrid(HYBRID_THETA);
		}

		const auto algorithmEnd = std::chrono::steady_clock::now();

		result.elapsedMs =
			std::chrono::duration<double, std::milli>(
				algorithmEnd - algorithmStart
			).count();

        const BranchStatistics& stats = solver.getRunStatistics();
        const CutFingerprint& fp = solver.getCutFingerprint();

        result.status = "complete";
        result.cutCount = solver.cutCount();

        std::ostringstream a, b, c;

        a << std::hex << std::setfill('0')
          << std::setw(16) << fp.xorHash;

        b << std::hex << std::setfill('0')
          << std::setw(16) << fp.sumHash;

        c << std::hex << std::setfill('0')
          << std::setw(16) << fp.squaredSumHash;

        result.fingerprintXor = a.str();
        result.fingerprintSum = b.str();
        result.fingerprintSquared = c.str();

        result.candidates = stats.candidates;
        result.branches = stats.branches;
        result.connectivityTests = stats.connectivityTests;
        result.articulationCalls = stats.articulationCalls;

        writeWorkerResult(resultPath, result);
        return 0;
    }
    catch (const std::bad_alloc&) {
        result.status = "memory_limit";
        writeWorkerResult(resultPath, result);
        return 3;
    }
    catch (...) {
        result.status = "error";
        writeWorkerResult(resultPath, result);
        return 4;
    }
}

RunData executeIsolated(const fs::path& executable,
                        const Instance& instance,
                        int algorithm,
                        int repetition,
                        int orderPosition,
                        const fs::path& tempDirectory) {
    RunData data;

    const fs::path resultPath = tempDirectory /
        (instance.id + "_rep" + std::to_string(repetition) +
         "_order" + std::to_string(orderPosition) + ".worker.txt");

    std::error_code ec;
    fs::remove(resultPath, ec);

    std::string command =
        quoteArg(executable.string()) + " --worker " +
        quoteArg(instance.path.string()) + " " +
        std::to_string(algorithm) + " " +
        quoteArg(resultPath.string());

    std::vector<char> commandBuffer(command.begin(), command.end());
    commandBuffer.push_back('\0');

    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);

    PROCESS_INFORMATION process{};

    const auto start = std::chrono::steady_clock::now();

    if (!CreateProcessA(
            nullptr,
            commandBuffer.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_SUSPENDED | CREATE_NO_WINDOW,
            nullptr,
            executable.parent_path().string().c_str(),
            &startup,
            &process)) {

        data.status = "error";
        return data;
    }

    HANDLE job = CreateJobObjectA(nullptr, nullptr);

    bool capped = false;
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};

        limits.BasicLimitInformation.LimitFlags =
            JOB_OBJECT_LIMIT_PROCESS_MEMORY |
            JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

        limits.ProcessMemoryLimit = MEMORY_LIMIT_BYTES;

        capped = SetInformationJobObject(
            job,
            JobObjectExtendedLimitInformation,
            &limits,
            sizeof(limits)
        ) && AssignProcessToJobObject(job, process.hProcess);
    }

    if (!capped || ResumeThread(process.hThread) == static_cast<DWORD>(-1)) {
        TerminateProcess(process.hProcess, 1);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        if (job) CloseHandle(job);
        throw std::runtime_error("Cannot apply worker memory limit or start worker");
    }
    CloseHandle(process.hThread);

    bool timedOut = false;
    std::uint64_t peakBytes = 0;

    for (;;) {
        const DWORD waitResult =
            WaitForSingleObject(process.hProcess, 500);

        PROCESS_MEMORY_COUNTERS_EX memory{};
        memory.cb = sizeof(memory);

        if (GetProcessMemoryInfo(
                process.hProcess,
                reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                sizeof(memory))) {

            peakBytes = (std::max)(
                peakBytes,
                static_cast<std::uint64_t>(memory.PeakWorkingSetSize)
            );
        }

        const auto now = std::chrono::steady_clock::now();

        data.workerWallMs =
            std::chrono::duration<double, std::milli>(now - start).count();

        if (waitResult == WAIT_OBJECT_0) {
            break;
        }

        if (waitResult == WAIT_FAILED) {
            CloseHandle(job);
            CloseHandle(process.hProcess);
            throw std::runtime_error("Could not wait for the worker process");
        }
        if (data.workerWallMs >= TIME_LIMIT_MS) {
            timedOut = true;

            if (!TerminateJobObject(job, 124) &&
                !TerminateProcess(process.hProcess, 124)) {
                CloseHandle(job);
                CloseHandle(process.hProcess);
                throw std::runtime_error("Could not stop the timed-out worker");
            }

            WaitForSingleObject(process.hProcess, INFINITE);
            break;
        }
    }

    FILETIME creation{}, exit{}, kernel{}, user{};

    if (GetProcessTimes(
            process.hProcess,
            &creation,
            &exit,
            &kernel,
            &user)) {

        ULARGE_INTEGER k{}, u{};

        k.LowPart = kernel.dwLowDateTime;
        k.HighPart = kernel.dwHighDateTime;

        u.LowPart = user.dwLowDateTime;
        u.HighPart = user.dwHighDateTime;

        data.cpuMs =
            static_cast<double>(k.QuadPart + u.QuadPart) / 10000.0;
    }

    DWORD exitCode = 1;
    GetExitCodeProcess(process.hProcess, &exitCode);

    CloseHandle(process.hProcess);

    if (job) {
        CloseHandle(job);
    }

    data.peakMemoryBytes = peakBytes;

    if (timedOut) {
        data.status = "timeout";
    }
    else {
        RunData worker = readWorkerResult(resultPath);

        data.status = worker.status;
        data.cutCount = worker.cutCount;
        data.fingerprintXor = worker.fingerprintXor;
        data.fingerprintSum = worker.fingerprintSum;
        data.fingerprintSquared = worker.fingerprintSquared;
        data.candidates = worker.candidates;
        data.branches = worker.branches;
        data.connectivityTests = worker.connectivityTests;
        data.articulationCalls = worker.articulationCalls;
		data.elapsedMs = worker.elapsedMs;

        if (exitCode != 0 && data.status == "complete") {
            data.status = "error";
        }

        if (exitCode == 8 ||
            exitCode == 0xC0000017UL ||
            exitCode == 0xC000012DUL) {

            data.status = "memory_limit";
        }
    }

    fs::remove(resultPath, ec);

    return data;
}

void writeCsvHeader(std::ofstream& out) {
    out << "instance_id,graph_family,generation_model,n,m,source,sink,algorithm,theta,"
           "repetition,execution_order,status,elapsed_ms,cpu_time_ms,minimal_cut_count,"
           "fingerprint_xor,fingerprint_sum,fingerprint_squared_sum,candidates,branches,"
           "connectivity_tests,articulation_calls,peak_memory_bytes,worker_wall_ms\n";
}

void appendCsvRow(std::ofstream& out,
                  const Instance& instance,
                  int m,
                  int algorithm,
                  int repetition,
                  int orderPosition,
                  const RunData& data) {

    out << instance.id
        << ",unknown,unknown,"
        << instance.n << ','
        << m << ",0,"
        << (instance.n - 1) << ','
        << algorithmName(algorithm) << ',';

    if (algorithm == 2) {
        out << HYBRID_THETA;
    }

    out << ',' << repetition
        << ',' << orderPosition
        << ',' << data.status
        << ',' << std::fixed << std::setprecision(9);

    if (data.status == "skipped_after_timeout") {
        // The first comma above begins the first of 12 empty fields.
        for (int i = 1; i < 12; ++i) out << ',';
        out << '\n';
        out.flush();
        return;
    }
    if (data.status == "complete") out << data.elapsedMs;
    out << ',' << data.cpuMs << ',';
    if (data.status == "complete") {
        out << data.cutCount;
    }

    out << ',' << data.fingerprintXor
        << ',' << data.fingerprintSum
        << ',' << data.fingerprintSquared
        << ',' << data.candidates
        << ',' << data.branches
        << ',' << data.connectivityTests
        << ',' << data.articulationCalls
        << ',' << data.peakMemoryBytes << ',' << data.workerWallMs
        << '\n';

    out.flush();
}

} // namespace

int main(int argc, char* argv[]) {

    if (argc >= 2 && std::string(argv[1]) == "--worker") {
        if (argc != 5) return 10;

        return workerMain(
            argv[2],
            std::stoi(argv[3]),
            argv[4]
        );
    }

    if (argc != 2) {
        std::cerr
            << "Usage: experiment_algorithm2.exe <graph-directory>\n";
        return 1;
    }

    try {
        const fs::path graphDirectory = fs::absolute(argv[1]);

        if (!fs::exists(graphDirectory) ||
            !fs::is_directory(graphDirectory)) {

            std::cerr
                << "Graph directory does not exist or is not a directory.\n";
            return 1;
        }

        const fs::path executable = fs::absolute(argv[0]);

        const fs::path resultDirectory = graphDirectory / "result";
        const fs::path csvPath = resultDirectory /
            ("algorithm2_comparison_" + std::to_string(
                std::chrono::system_clock::now().time_since_epoch().count()) +
             "_" + std::to_string(GetCurrentProcessId()) + ".csv");

        const fs::path tempDirectory =
            graphDirectory / ".algorithm2_temp" / csvPath.stem();

        fs::create_directories(resultDirectory);
        fs::create_directories(tempDirectory);

        std::vector<Instance> instances;

        for (const auto& entry : fs::recursive_directory_iterator(
                 graphDirectory,
                 fs::directory_options::skip_permission_denied)) {

            if (!entry.is_regular_file()) {
                continue;
            }

            const fs::path normalizedPath =
                entry.path().lexically_normal();

            const fs::path normalizedResultDirectory =
                resultDirectory.lexically_normal();

            const auto relativeToResult =
                normalizedPath.lexically_relative(normalizedResultDirectory);

            if (!relativeToResult.empty() &&
                *relativeToResult.begin() != "..") {
                continue;
            }

            Instance instance;

            if (parseInstance(entry.path(), instance)) {
                instances.push_back(instance);
            }
        }

        std::sort(
            instances.begin(),
            instances.end(),
            [](const Instance& a, const Instance& b) {
                return a.path.string() < b.path.string();
            }
        );

        if (instances.empty()) {
            std::cerr << "No TXT graph files found.\n";
            return 2;
        }

        std::ofstream csv(csvPath, std::ios::trunc);

        if (!csv) {
            throw std::runtime_error("cannot create CSV output");
        }

        writeCsvHeader(csv);

        const int orders[3][3] = {
            {0, 1, 2},
            {1, 2, 0},
            {2, 0, 1}
        };

        std::size_t completed = 0;
        std::size_t skipped = 0;

        std::cout << "Found " << instances.size()
                  << " TXT files.\n";

        std::cout << "Hybrid theta: "
                  << HYBRID_THETA << '\n';

        std::cout << "Time limit per execution: 7200 seconds.\n";

        std::cout << "Output: "
                  << csvPath.string() << "\n\n";

        for (Instance& instance : instances) {

            Graph graph;
            int m = -1;

            if (graph.loadFromFile(instance.path.string())) {
                m = graph.edgeCount();
                instance.n = graph.vertexCount();
            }

            std::cout << "Instance "
                      << instance.id
                      << " (n=" << instance.n
                      << ", m=" << m << ")"
                      << " [" << instance.path.string() << "]\n";

            TimeoutPolicy timeoutPolicy;
            for (int repetition = 1; repetition <= 3; ++repetition) {

                for (int position = 0; position < 3; ++position) {

                    const int algorithm =
                        orders[repetition - 1][position];

                    std::cout << "  repetition "
                              << repetition
                              << ", order "
                              << (position + 1)
                              << ": "
                              << algorithmName(algorithm)
                              << std::flush;

                    RunData result;

                    if (timeoutPolicy.skip(algorithm)) {
                        result.status = "skipped_after_timeout";
                        ++skipped;
                    }
                    else if (m < 0 || instance.n < 2) {
                        result.status = "error";
                    }
                    else {
                        result = executeIsolated(
                            executable,
                            instance,
                            algorithm,
                            repetition,
                            position + 1,
                            tempDirectory
                        );
                        timeoutPolicy.record(algorithm, result.status);
                    }

                    appendCsvRow(
                        csv,
                        instance,
                        m,
                        algorithm,
                        repetition,
                        position + 1,
                        result
                    );

                    std::cout << " -> " << result.status;
                    if (result.status == "complete") {
                        std::cout << " (" << std::fixed << std::setprecision(1)
                                  << result.elapsedMs << " ms)";
                    }
                    std::cout << '\n';
                    if (result.status != "skipped_after_timeout") ++completed;
                }
            }
        }

        std::cout << "\nFinished "
                  << completed
                  << " attempts or input errors; "
                  << skipped << " repetitions skipped after timeout.\n";

        std::cout << "CSV: "
                  << csvPath.string()
                  << '\n';

        return 0;
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}
