# Sequential minimal s–t cut enumeration

Code and data for *Articulation-Based and Hybrid Algorithms for Enumerating
Minimal s–t Cuts in Undirected Networks*, by Majid Forghani-elahabad,
Mohammad K. Fallah, and Min Xie. The benchmarks compare the 2020 method, the
articulation-based algorithm (ABA), and Hybrid with threshold 2 (Hybrid-2).

## Build and check

The solver and small-graph tests can be built on Windows or Linux with a
C++17 compiler and CMake 3.15 or newer. The full timing driver uses Windows
process controls and is built on Windows only.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

To check a single graph on Linux, run:

```sh
./build/serial_check experiments/graphs/pilot/BA_n14_d04_r001.txt Hybrid 2
```

On Windows, use `build/Release/serial_check.exe` for a multi-configuration
generator or `build/serial_check.exe` for a single-configuration generator.
The checker also accepts `2020` and `ABA` without a threshold argument.
It reports the reduced graph dimensions, cut count, and three fingerprints.
The pilot result is
`14,24,480,eaaf133a5f778a50,11e6975b91f8da61,a016f4e48c03a7a6`.

## Run the Windows benchmark

The archived comparison was run on a 64-bit Windows 11 Home (26H2,
build 26300.10075) system with an Intel Core Ultra 7 258V and 32 GB of RAM.
It used MSYS2 GCC 16.2.0, C++17 and `-O3`. To build the driver with MSYS2
`g++` in PowerShell, run these commands from the repository root:

```powershell
New-Item -ItemType Directory -Force build | Out-Null
$solverSources = @(Get-ChildItem src -Recurse -Filter *.cpp | ForEach-Object { $_.FullName })
g++ -O3 -std=c++17 -Isrc experiments/main.cpp $solverSources -o build/experiment_algorithm2.exe -lpsapi
.\build\experiment_algorithm2.exe experiments/graphs/pilot
```

Use a local path with ASCII characters for the Windows worker launcher.
The pilot should produce nine complete rows, all with 480 cuts and matching
fingerprints. After a successful pilot, run the two benchmarks separately:

```powershell
.\build\experiment_algorithm2.exe experiments/graphs/random/test
.\build\experiment_algorithm2.exe experiments/graphs/sndlib
```

If built with a multi-configuration CMake generator, use the executable
under `build/Release/`. The driver schedules three repetitions per method
and input, rotating the execution order. It applies a 7,200-second wall
limit and an 8 GiB process-memory limit per worker. After a timeout, later
repetitions of that method on the same instance are marked
`skipped_after_timeout`; the other methods continue. Two full runs produce
1,728 and 324 data rows, respectively, including noncompletions and skips.
New logs are stored in the selected input directory's `result/` subfolder.
The SNDlib suite can take many hours.

Use `elapsed_ms` for timing completed runs. It measures enumeration and
count-and-fingerprint updates, not process startup, loading, preprocessing,
or writing results. `worker_wall_ms` and `cpu_time_ms` measure the worker
process separately. `peak_memory_bytes` reports peak working set, not the
quantity used to enforce the process-memory limit.

## Data and analysis

- `experiments/graphs/random/test/`: 192 original graph files and their
  generation manifests, in four graph families. Use the archived files to
  reproduce the experiments; the generators are provided for reference.
- `experiments/graphs/sndlib/`: 36 original SNDlib-derived graph files with
  terminal mappings, provenance and the TopoHub license.
- `results/random.csv` and `results/sndlib.csv`: unmodified per-run records
  for the final comparison. Use the instance-ID prefixes or manifests for
  family and topology; the driver does not populate family/model tags
  when they are absent from the graph comments.
- `experiments/graphs/random/calibration/` and `results/calibration/`:
  inputs and records for the earlier threshold study. The initial, extended,
  and focused logs correspond to `random_theta`, `random_theta2`, and
  `random_theta3`, respectively. These records contain counts, not
  fingerprints. The final benchmark driver fixes the threshold at 2 and
  does not reproduce the earlier timing sweep.

The graph files designate the first and last vertices as source and sink.
The loader preserves both terminals while repeatedly pruning nonterminal
leaves and retaining the blocks on the route between the terminals in the
block-cut tree. The logged dimensions refer to the reduced graph.

From the repository root, verify the archived timings and fingerprints,
recompute the speedup and completion summaries, and draw the random-network
performance profile:

```sh
python -m pip install -r requirements.txt
python scripts/analyze_benchmarks.py --profile figures/random_performance_profile.png
```

Without `--profile`, the script prints the comparison and calibration
summaries and uses only the Python standard library. For the benchmark
comparisons it uses medians of complete triplicates and does not substitute
the time limit for missing runtimes. The earlier calibration is summarized
separately using graphs with a successful run at every threshold tested in
that stage.
