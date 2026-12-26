"""Run paired layout trials as concurrent trial-id shards."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import time


def run_shard(job: tuple) -> tuple[int, int, float, int]:
    """Run one consecutive trial shard and return its size and elapsed time."""
    command, start, count, csv_path, log_path = job
    t0 = time.time()
    with log_path.open("w") as log:
        subprocess.run([str(part) for part in command], check=True, stdout=log, stderr=subprocess.STDOUT)
    return start, count, time.time() - t0, csv_path.stat().st_size


def main() -> None:
    """Split a trial range into shards and run up to --workers processes at once."""
    parser = argparse.ArgumentParser()
    parser.add_argument("strategy", help="e.g. value-time50=models/value-student-a2-64.txt")
    parser.add_argument("base_layout")
    parser.add_argument("candidate_layout")
    parser.add_argument("trials", type=Path)
    parser.add_argument("first_trial", type=int)
    parser.add_argument("count", type=int)
    parser.add_argument("out", type=Path)
    parser.add_argument("--exe", type=Path, default=Path("build/layout/layout-match.exe"))
    parser.add_argument("--shard-size", type=int, default=25)
    parser.add_argument("--workers", type=int, default=8)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=False)
    jobs = []
    remaining = args.count
    start = args.first_trial
    while remaining > 0:
        count = min(args.shard_size, remaining)
        csv_path = args.out / f"match-{start}.csv"
        command = [args.exe, args.strategy, args.base_layout, args.candidate_layout,
                   args.trials, start, count, csv_path]
        jobs.append((command, start, count, csv_path, args.out / f"shard-{start}.log"))
        start += count
        remaining -= count
    t0 = time.time()
    with ThreadPoolExecutor(args.workers) as pool:
        for start, count, seconds, size in pool.map(run_shard, jobs):
            print(f"shard {start} ({count} trials) {seconds:.1f} s {size} bytes", flush=True)
    print(f"done {args.count} trials in {time.time() - t0:.1f} s", flush=True)


if __name__ == "__main__":
    main()
