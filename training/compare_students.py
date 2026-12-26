"""Run matched-budget distillation controls on the A-line training pool."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess
import sys


def train(job: tuple[Path, str, int, int]) -> None:
    """Write one training log and the best validation checkpoint."""
    path, dataset, width, seed = job
    prefix = path / "students" / f"{dataset}-{width}-{seed}"
    source = path / ("pilot/depth5.train.jsonl" if dataset == "v1" else f"{dataset}.train.jsonl")
    with prefix.with_suffix(".log").open("w") as log:
        subprocess.run([sys.executable, "-B", "-u", str(Path(__file__).with_name("train-value.py")),
                        str(source), str(path / "holdout/depth5.validation.jsonl"), str(prefix),
                        "--soft-labels", "--symmetry", "--hidden", str(width), str(width // 2),
                        "--seed", str(seed), "--data-seed", "68003", "--learning-rate", "0.0005",
                        "--epochs", "40", "--steps-per-epoch", "500"], stdout=log, check=True)
    print(prefix.name, prefix.with_suffix(".log").read_text().splitlines()[-1], flush=True)


def main() -> None:
    """Compare two widths and three data scales using identical validation schedules."""
    parser = argparse.ArgumentParser()
    parser.add_argument("path", type=Path)
    parser.add_argument("--workers", type=int, default=3)
    parser.add_argument("--seeds", type=int, nargs="+", default=[68011, 68012, 68013])
    args = parser.parse_args()
    path = args.path
    (path / "students").mkdir(exist_ok=True)
    # Every stratum is already shuffled. Take nested prefixes, including the v1 pilot.
    with (path / "ensemble.train.jsonl").open() as data:
        rows = data.readlines()
    for start, end, name in ((0, 100000, "trajectory"), (100000, 160000, "alternative"),
                             (160000, 200000, "disagreement")):
        if len(rows) != 200000 or any(json.loads(line)["source"] != name for line in rows[start:end]):
            raise ValueError("Expected the ordered 100k/60k/40k training pool")
    for name, n in (("small", 2000), ("medium", 20000)):
        subset = rows[:n // 2] + rows[100000:100000 + n * 3 // 10] + rows[160000:160000 + n // 5]
        (path / f"{name}.train.jsonl").write_text("".join(subset))
    with (path / "pilot/depth5.train.jsonl").open() as pilot, (path / "small.train.jsonl").open() as small:
        for a, b in zip(pilot, small, strict=True):
            left, right = json.loads(a), json.loads(b)
            del left["target"], right["target"]
            if left != right:
                raise ValueError("The v1 and ensemble pilot positions differ")
    groups = [("ensemble", 32), ("ensemble", 64), ("medium", 32), ("small", 32), ("v1", 32)]
    jobs = [(path, name, width, seed) for seed in args.seeds for name, width in groups]
    with ThreadPoolExecutor(args.workers) as pool:
        list(pool.map(train, jobs))


if __name__ == "__main__":
    main()
