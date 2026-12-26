"""Compare fixed depth and timed decisions against exact move probabilities."""
import argparse
from collections import defaultdict
import csv
from fractions import Fraction
from pathlib import Path
from statistics import mean, median
import subprocess


def main() -> None:
    """Read solved references and print one summary line per model and budget."""
    parser = argparse.ArgumentParser()
    parser.add_argument("proof", type=Path)
    parser.add_argument("weights", type=Path, nargs="+")
    parser.add_argument("--exe", type=Path, default=Path("build/value-benchmark.exe"))
    parser.add_argument("--depths", nargs="*", type=int, default=[1, 3, 5])
    parser.add_argument("--ms", type=int, default=0)
    args = parser.parse_args()
    values = defaultdict(dict)
    unknown = set()
    with (args.proof / "sample.csv").open() as source:
        for r in csv.DictReader(source):
            key = r["id"], r["ply"]
            if r["lower"] != r["upper"]:
                unknown.add(key)
            values[key][r["move"]] = Fraction(int(r["lower"]), int(r["denom"]))
    selected = values.keys() - unknown
    lines = (args.proof / "sample.txt").read_text().splitlines()
    positions = "".join(line + "\n" for line in lines if tuple(line.split()[:2]) in selected)
    print("weights,depth,ms,positions,mean_loss_pp,errors,over5pp,median_depth,mean_us", flush=True)
    budgets = [(d, 0) for d in args.depths]
    if args.ms:
        budgets.append((96, args.ms))
    for depth, ms in budgets:
        for path in args.weights:
            output = subprocess.check_output([args.exe, path, str(depth), str(ms)],
                                             text=True, input=positions)
            losses, depths, times = {}, [], []
            for line in output.splitlines():
                mid, ply, move, done, us = line.split()
                moves = values[mid, ply]
                losses[mid, ply] = max(moves.values()) - moves[move]
                depths.append(int(done))
                times.append(int(us))
            assert losses.keys() == selected and len(depths) == len(selected)
            print(path.stem, depth, ms, len(selected), round(float(mean(losses.values())) * 100, 5),
                  sum(v > 0 for v in losses.values()), sum(v > Fraction(1, 20) for v in losses.values()),
                  median(depths), round(mean(times)), sep=",", flush=True)


if __name__ == "__main__":
    main()
