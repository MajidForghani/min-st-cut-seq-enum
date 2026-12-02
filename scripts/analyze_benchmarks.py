"""Validate the archived runs and reproduce the benchmark summaries."""

import argparse
import csv
import json
import math
from collections import Counter, defaultdict
from pathlib import Path
from statistics import geometric_mean, median

ALGORITHMS = ("2020", "ABA", "Hybrid-2")
OUTPUT_FIELDS = ("minimal_cut_count", "fingerprint_xor", "fingerprint_sum",
                 "fingerprint_squared_sum")
ROOT = Path(__file__).resolve().parents[1]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read_suite(path, inputs):
    groups = defaultdict(list)
    with path.open(newline="", encoding="utf-8-sig") as stream:
        for row in csv.DictReader(stream):
            groups[row["instance_id"]].append(row)
    graph_paths = {p.stem: p for p in inputs.rglob("*.txt")
                   if p.stem.startswith(("BA_", "ER_", "RR_", "WS_", "SND_"))}
    require(set(groups) == set(graph_paths), f"{path}: missing or extra input IDs")
    times, statuses = {}, Counter()
    for instance, rows in sorted(groups.items()):
        orders = {(a, str(k)): str(1 + (i - k + 1) % 3)
                  for k in (1, 2, 3) for i, a in enumerate(ALGORITHMS)}
        observed = {(r["algorithm"], r["repetition"]): r["execution_order"] for r in rows}
        require(len(rows) == 9 and observed == orders, f"{instance}: repetition/order mismatch")
        original = next(line.split() for line in graph_paths[instance]
                        .read_text(encoding="utf-8-sig").splitlines()
                        if line.strip() and not line.lstrip().startswith("#"))
        n, m = int(rows[0]["n"]), int(rows[0]["m"])
        require(2 <= n <= int(original[0]) and 1 <= m <= int(original[1])
                and {(r["n"], r["m"], r["source"], r["sink"]) for r in rows}
                == {(str(n), str(m), "0", str(n - 1))}, f"{instance}: dimensions or terminals")
        times[instance] = {}
        signatures = set()
        for algorithm in ALGORITHMS:
            elapsed = []
            had_timeout = False
            spans = sorted((r for r in rows if r["algorithm"] == algorithm),
                           key=lambda r: r["repetition"])
            for r in spans:
                status = r["status"]
                statuses[status] += 1
                require(r["theta"] == ("2" if algorithm == "Hybrid-2" else ""),
                        f"{instance}: threshold mismatch")
                require(had_timeout == (status == "skipped_after_timeout"),
                        f"{instance}: skipped repetition without matching timeout")
                if status == "timeout":
                    had_timeout = True
                if status == "complete":
                    time = float(r["elapsed_ms"])
                    require(math.isfinite(time) and time > 0, f"{instance}: invalid time")
                    signature = tuple(r[k] for k in OUTPUT_FIELDS)
                    require(int(signature[0]) > 0 and
                            all(len(x) == 16 and 0 <= int(x, 16) < 2**64 for x in signature[1:]),
                            f"{instance}: invalid cut count or fingerprint")
                    signatures.add(signature)
                    elapsed.append(time)
                else:
                    require(not r["elapsed_ms"] and not any(r[k] for k in OUTPUT_FIELDS),
                            f"{instance}: noncompletion has completion measurements")
            if len(elapsed) == 3:
                times[instance][algorithm] = median(elapsed)
        require(len(signatures) == 1, f"{instance}: inconsistent cut counts or fingerprints")
    return times, statuses


def paired_summary(group, algorithms):
    baseline = algorithms[0]
    pairs = [t for t in group if all(a in t for a in algorithms)]
    return {
        "paired_instances": len(pairs),
        "all_repetitions_complete": {a: sum(a in t for t in group) for a in algorithms},
        "speedup": {a: geometric_mean(t[baseline]/t[a] for t in pairs)
                    for a in algorithms[1:]} if pairs else {},
        "faster_than_baseline": {a: sum(t[a] < t[baseline] for t in pairs)
                                 for a in algorithms[1:]},
        "fastest": {a: sum(t[a] == min(t[b] for b in algorithms) for t in pairs)
                    for a in algorithms},
    }


def calibration_summary(path):
    with path.open(newline="", encoding="utf-8-sig") as stream:
        rows = [r for r in csv.DictReader(stream) if r["record_type"] == "RUN"]
    values = sorted({int(r["threshold"]) for r in rows})
    times = defaultdict(lambda: defaultdict(list))
    counts = defaultdict(set)
    for row in rows:
        if row["status"] == "OK":
            graph, theta = row["graph_file"], int(row["threshold"])
            times[graph][theta].append(float(row["elapsed_ms"]))
            counts[graph].add(int(row["cut_count"]))
    require(all(len(c) == 1 for c in counts.values()),
            f"{path}: inconsistent cut counts among successful runs")
    complete = [{k: median(v) for k, v in t.items()} for t in times.values()
                if set(t) == set(values)]
    return {"complete_graphs": len(complete),
            "thresholds": {k: {"total_seconds": math.fsum(t[k] for t in complete)/1000,
                               "fastest": sum(t[k] == min(t.values()) for t in complete),
                               "within_2_percent": sum(t[k] <= 1.02*min(t.values())
                                                       for t in complete)}
                           for k in values}}


def draw_profile(ratios, path):
    import matplotlib.pyplot as plt
    from matplotlib.ticker import NullLocator, PercentFormatter

    fig, ax = plt.subplots(figsize=(5, 3.2), layout="constrained")
    end = max(3.1, 1.03 * max(map(max, ratios.values())))
    for a, style in zip(ALGORITHMS, (":", "--", "-")):
        counts = Counter(ratios[a])
        x, y = [1], [0]
        for r, k in sorted(counts.items()):
            x.append(r)
            y.append(y[-1] + k)
        ax.step(x + [end], [k/len(ratios[a]) for k in y] + [1],
                where="post", color="black", linestyle=style, label=a)
    ax.set(xscale="log", xlim=(.99, end), ylim=(0, 1.025),
           xlabel=r"Runtime ratio $\tau$", ylabel="Share of instances")
    ticks = [q for q in (1, 1.25, 1.5, 2, 3, 4, 6, 8) if q <= end]
    ax.set_xticks(ticks, [str(q) for q in ticks])
    ax.xaxis.set_minor_locator(NullLocator())
    ax.yaxis.set_major_formatter(PercentFormatter(1))
    ax.grid(axis="y", color=".85")
    ax.legend(loc="lower right", frameon=False)
    path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(path, dpi=600)
    plt.close(fig)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--profile", type=Path, help="write the performance profile to this path")
    args = cli.parse_args()
    graphs = ROOT / "experiments/graphs"
    random_times, random_status = read_suite(ROOT / "results/random.csv", graphs / "random/test")
    snd_times, snd_status = read_suite(ROOT / "results/sndlib.csv", graphs / "sndlib")
    require(len(random_times) == 192 and random_status == {"complete": 1728},
            "final random suite is incomplete")
    require(len(snd_times) == 36 and
            snd_status == {"complete": 306, "timeout": 6, "skipped_after_timeout": 12},
            "unexpected SNDlib status totals")
    families = ("BA", "ER", "RR", "WS")
    topologies = ("nobel_germany", "geant", "nobel_eu", "cost266", "germany50", "ta2")
    ratios = {a: [t[a]/min(t.values()) for t in random_times.values()] for a in ALGORITHMS}
    print(json.dumps({
        "random_status": random_status, "sndlib_status": snd_status,
        "calibration": {s: calibration_summary(ROOT / "results/calibration" / (s + ".csv"))
                        for s in ("initial", "extended", "focused")},
        "random": {"all": paired_summary(list(random_times.values()), ALGORITHMS),
                   **{f: paired_summary([t for s, t in random_times.items()
                                         if s.startswith(f + "_")], ALGORITHMS)
                      for f in families}},
        "profile": {a: {q: sum(r <= q for r in ratios[a]) for q in (1, 1.10, 2)}
                    for a in ALGORITHMS},
        "sndlib": {"all": paired_summary(list(snd_times.values()), ALGORITHMS),
                   **{f: paired_summary([t for s, t in snd_times.items()
                                         if s.startswith("SND_" + f + "_")], ALGORITHMS)
                      for f in topologies}},
        "sndlib_hybrid_vs_aba": paired_summary(list(snd_times.values()), ALGORITHMS[1:]),
        "ta2_median_minutes": {s: {a: t/60000 for a, t in methods.items()}
                               for s, methods in snd_times.items() if s.startswith("SND_ta2_")},
    }, indent=2))
    if args.profile:
        draw_profile(ratios, args.profile)


if __name__ == "__main__":
    main()
