"""Run one paired hybrid-match configuration as concurrent seed shards."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import time


def run_shard(job: tuple) -> tuple[int, int, float, int]:
    """Run one consecutive seed shard and return its size and elapsed time."""
    command, start, count, csv_path, log_path = job
    t0 = time.time()
    with log_path.open("w") as log:
        subprocess.run([str(part) for part in command], check=True, stdout=log,
                       stderr=subprocess.STDOUT)
    return start, count, time.time() - t0, csv_path.stat().st_size


def main() -> None:
    """Split a seed range into shards and run up to --workers processes at once."""
    parser = argparse.ArgumentParser()
    parser.add_argument("weights", type=Path)
    parser.add_argument("first_seed", type=int)
    parser.add_argument("pairs", type=int)
    parser.add_argument("out", type=Path)
    parser.add_argument("--exe", type=Path, default=Path("build/round4/hybrid-match.exe"))
    parser.add_argument("--proof-ms", type=int, default=10)
    parser.add_argument("--max-pieces", type=int, default=6)
    parser.add_argument("--max-distance", type=int, default=1000000000)
    parser.add_argument("--no-prune", action="store_true")
    parser.add_argument("--shard-size", type=int, default=25)
    parser.add_argument("--workers", type=int, default=8)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=False)
    jobs = []
    remaining = args.pairs
    start = args.first_seed
    while remaining > 0:
        count = min(args.shard_size, remaining)
        csv_path = args.out / f"match-{start}.csv"
        command = [args.exe, args.weights, start, count, csv_path,
                   "--proof-ms", args.proof_ms, "--max-pieces", args.max_pieces,
                   "--max-distance", args.max_distance]
        if args.no_prune:
            command.append("--no-prune")
        jobs.append((command, start, count, csv_path, args.out / f"shard-{start}.log"))
        start += count
        remaining -= count
    t0 = time.time()
    with ThreadPoolExecutor(args.workers) as pool:
        for start, count, seconds, size in pool.map(run_shard, jobs):
            print(f"shard {start} ({count} pairs) {seconds:.1f} s {size} bytes", flush=True)
    print(f"done {args.pairs} pairs in {time.time() - t0:.1f} s", flush=True)


if __name__ == "__main__":
    main()
