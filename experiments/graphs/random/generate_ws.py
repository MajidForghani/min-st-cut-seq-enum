import argparse
import csv
import hashlib
import random
from collections import deque
from pathlib import Path

import networkx as nx

MODEL_CODE = 'WS'
MODEL_NAME = 'Watts-Strogatz'

VERTEX_COUNTS = [14, 18, 22, 26]
AVERAGE_DEGREES = [4, 6, 8, 10]
REPETITIONS = 3
DEFAULT_MASTER_SEED = 20261104

REWIRING_PROBABILITY = 0.10


def generate_graph(n, average_degree, seed):
    neighborhood_size = average_degree
    if neighborhood_size >= n:
        raise ValueError(
            f"WS neighborhood size must be smaller than n: n={n}, k={neighborhood_size}"
        )
    if neighborhood_size % 2 != 0:
        raise ValueError("WS neighborhood size k must be even")
    return nx.connected_watts_strogatz_graph(
        n,
        neighborhood_size,
        REWIRING_PROBABILITY,
        tries=100,
        seed=seed
    )

def derive_seed(master_seed, n, average_degree, replication):
    data = f"{master_seed}:{n}:{average_degree}:{replication}".encode("utf-8")
    digest = hashlib.sha256(data).digest()
    return int.from_bytes(digest[:8], byteorder="little")


def relabel_graph(graph, source, sink, rng):
    n = graph.number_of_nodes()
    remaining_vertices = [v for v in graph.nodes if v not in (source, sink)]
    remaining_labels = list(range(1, n - 1))
    rng.shuffle(remaining_labels)

    labels = {source: 0, sink: n - 1}
    labels.update(zip(remaining_vertices, remaining_labels))

    return [(min(labels[u], labels[v]), max(labels[u], labels[v]))
            for u, v in graph.edges()]


def is_connected_graph(graph):
    return nx.is_connected(graph)


def shortest_path_distance(n, edges, source, sink):
    adjacency = [[] for _ in range(n)]
    for u, v in edges:
        adjacency[u].append(v)
        adjacency[v].append(u)

    distance = [-1] * n
    queue = deque([source])
    distance[source] = 0

    while queue:
        u = queue.popleft()
        if u == sink:
            return distance[u]
        for v in adjacency[u]:
            if distance[v] == -1:
                distance[v] = distance[u] + 1
                queue.append(v)
    return -1


def degree_statistics(n, edges):
    degrees = [0] * n
    for u, v in edges:
        degrees[u] += 1
        degrees[v] += 1
    return degrees, min(degrees), max(degrees)


def sha256_file(path):
    digest = hashlib.sha256()
    with path.open("rb") as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def canonical_graph_key(edges):
    return tuple(sorted(edges))


def shuffle_edges(edges, rng):
    result = list(edges)
    rng.shuffle(result)
    return result


def write_graph(path, model, n, m, source, sink, attempts, edges):
    with path.open("w", encoding="utf-8") as file:
        file.write(f"# {model} random graph instance\n")
        file.write(f"# n {n}\n")
        file.write(f"# m {m}\n")
        file.write(f"# source {source}\n")
        file.write(f"# sink {sink}\n")
        file.write(f"# attempts {attempts}\n")
        file.write(f"{n} {m}\n")
        for u, v in edges:
            file.write(f"{u} {v}\n")


def main():
    parser = argparse.ArgumentParser(
        description="Generate connected random graph instances."
    )
    parser.add_argument(
        "output_directory",
        help="directory for generated graph files"
    )
    args = parser.parse_args()

    output_directory = Path(args.output_directory)
    output_directory.mkdir(parents=True, exist_ok=True)
    manifest_path = output_directory / f"manifest_{MODEL_CODE}.csv"

    with manifest_path.open("w", newline="", encoding="utf-8") as manifest_file:
        writer = csv.writer(manifest_file)
        writer.writerow([
            "instance_id", "model", "n", "m", "avg_degree",
            "replication", "attempts", "source", "sink", "st_distance",
            "degree_s", "degree_t", "min_degree", "max_degree", "sha256"
        ])

        total_instances = 0

        for n in VERTEX_COUNTS:
            for average_degree in AVERAGE_DEGREES:
                accepted_graphs = set()
                m_expected = round(n * average_degree / 2)

                for replication in range(1, REPETITIONS + 1):
                    seed = derive_seed(
                        DEFAULT_MASTER_SEED, n, average_degree, replication
                    )
                    rng = random.Random(seed)
                    attempts = 0

                    while True:
                        attempts += 1
                        graph = generate_graph(n, average_degree, seed + attempts - 1)

                        if graph.number_of_nodes() != n:
                            continue
                        if not nx.is_connected(graph):
                            continue

                        source, sink = rng.sample(range(n), 2)
                        edges = relabel_graph(graph, source, sink, rng)
                        edges = shuffle_edges(edges, rng)

                        key = canonical_graph_key(edges)
                        if key in accepted_graphs:
                            continue
                        accepted_graphs.add(key)
                        break

                    source = 0
                    sink = n - 1
                    m = len(edges)

                    instance_id = (
                        f"{MODEL_CODE}_n{n}_d{average_degree:02d}"
                        f"_r{replication:03d}"
                    )
                    file_path = output_directory / f"{instance_id}.txt"

                    write_graph(
                        file_path, MODEL_NAME, n, m, source, sink, attempts, edges
                    )

                    degrees, min_degree, max_degree = degree_statistics(n, edges)
                    st_distance = shortest_path_distance(n, edges, source, sink)
                    file_hash = sha256_file(file_path)

                    writer.writerow([
                        instance_id, MODEL_NAME, n, m,
                        round(2 * m / n, 6), replication, attempts,
                        source, sink, st_distance, degrees[source],
                        degrees[sink], min_degree, max_degree, file_hash
                    ])

                    total_instances += 1
                    print(
                        f"{instance_id} n={n} m={m} "
                        f"avg_degree={2 * m / n:.2f} attempts={attempts}"
                    )

    print()
    print(f"Generated {total_instances} connected {MODEL_NAME} instances.")
    print(f"Output directory: {output_directory}")


if __name__ == "__main__":
    main()
