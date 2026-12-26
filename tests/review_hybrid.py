"""Measure decisions against frozen reference or coverage intervals after review_endgames.py."""
import argparse
import csv
from fractions import Fraction
from pathlib import Path
from statistics import mean, median
import subprocess

from review_endgames import read_bounds


def main() -> None:
    """Compare V5 and the combined search using a prebuilt table and 50 ms in total."""
    parser = argparse.ArgumentParser()
    parser.add_argument("--sample", choices=("reference", "coverage"), default="reference")
    parser.add_argument("budgets", nargs="*", type=int, default=[0, 10])
    args = parser.parse_args()
    folder = Path("build/review")
    reference = read_bounds(folder / f"{args.sample}.csv")
    for ms in args.budgets:
        prefix = "hybrid" if args.sample == "reference" else "coverage-hybrid"
        path = folder / f"{prefix}-{ms}.csv"
        subprocess.run(["build/endgame.exe", folder / f"{args.sample}.txt", path, "0", "0",
                        "50", "hybrid", "models/value-distilled-v5.txt", str(ms)], check=True)
        losses, upper = {}, {}
        times = []
        solved = 0
        with path.open() as data:
            for row in csv.DictReader(data):
                key = row["id"], row["ply"]
                moves = reference[key]
                lo, hi = moves[row["move"]]
                losses[key] = max(0, max(a for a, _ in moves.values()) - hi)
                upper[key] = max([0] + [b - lo for m, (_, b) in moves.items() if m != row["move"]])
                if args.sample == "reference":
                    assert losses[key] == upper[key]
                times.append(int(row["us"]))
                if int(row["proven"]):
                    assert losses[key] == 0
                    solved += 1
        assert losses.keys() == reference.keys() and len(times) == len(reference)
        print(ms, "ms proof", "positions", len(losses), "certified", solved,
              "loss interval pp", round(100 * float(mean(losses.values())), 5),
              round(100 * float(mean(upper.values())), 5),
              "known optimal", sum(v == 0 for v in upper.values()),
              "known errors", sum(v > 0 for v in losses.values()),
              "large", sum(v > Fraction(1, 20) for v in losses.values()),
              "median us", median(times), "max us", max(times), flush=True)


if __name__ == "__main__":
    main()
