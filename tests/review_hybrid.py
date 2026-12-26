"""Measure decisions against frozen reference or coverage intervals after review_endgames.py."""
import argparse
import csv
from fractions import Fraction
from pathlib import Path
from statistics import mean, median
import subprocess

from review_endgames import read_bounds


def read_moves(path: Path, reference: dict) -> dict:
    """Read one legal decision per reference position."""
    moves = {}
    with path.open() as data:
        for row in csv.DictReader(data):
            key = row["id"], row["ply"]
            assert key not in moves and row["move"] in reference[key]
            moves[key] = row["move"]
    assert moves.keys() == reference.keys()
    return moves


def compare(reference: dict, base: dict, candidate: dict) -> None:
    """Bound the paired gain in move value. Identical moves cancel exactly."""
    lower, upper = [], []
    for key, scores in reference.items():
        old, new = base[key], candidate[key]
        if old != new:
            lo, hi = scores[old]
            a, b = scores[new]
            lower.append(a - hi)
            upper.append(b - lo)
    print("changed", len(lower), "better", sum(v > 0 for v in lower),
          "worse", sum(v < 0 for v in upper),
          "ties", sum(a == b == 0 for a, b in zip(lower, upper)),
          "mean paired gain pp", round(100 * float(sum(lower)) / len(reference), 5),
          round(100 * float(sum(upper)) / len(reference), 5))


def refine(args: argparse.Namespace, reference: dict) -> None:
    """Recheck all changed, non-exact choices together with a deeper fixed judge."""
    base, *others = [read_moves(path, reference) for path in args.refine]
    keys = set()
    for moves in others:
        for k, scores in reference.items():
            if moves[k] != base[k] and any(scores[m][0] != scores[m][1] for m in (base[k], moves[k])):
                keys.add(k)
    if keys:
        plan = args.out / "diff.txt"
        result = args.out / "refined.csv"
        lines = (args.judge / f"{args.sample}.txt").read_text().splitlines()
        plan.write_text("".join(s + "\n" for s in lines if tuple(s.split()[:2]) in keys))
        subprocess.run([args.exe, plan, result, "20", "5000000", "2000", "all", "--four"], check=True)
        updated = read_bounds(result)
        assert updated.keys() == keys
        for k, moves in updated.items():
            assert moves.keys() == reference[k].keys()
            for m, (a, b) in moves.items():
                lo, hi = reference[k][m]
                assert max(a, lo) <= min(b, hi)
                reference[k][m] = max(a, lo), min(b, hi)
    print("refined", len(keys))
    for path, moves in zip(args.refine[1:], others):
        print(path)
        compare(reference, base, moves)


def main() -> None:
    """Compare V5 and the combined search using a prebuilt table and 50 ms in total."""
    parser = argparse.ArgumentParser()
    parser.add_argument("--sample", choices=("reference", "coverage"), default="reference")
    parser.add_argument("--judge", type=Path, default=Path("build/review"))
    parser.add_argument("--exe", type=Path, default=Path("build/endgame.exe"))
    parser.add_argument("--out", type=Path, default=Path("build/review"))
    parser.add_argument("--refine", type=Path, nargs="+", help="saved baseline then candidate move CSVs")
    parser.add_argument("--four", action="store_true")
    parser.add_argument("--prune", action="store_true")
    parser.add_argument("budgets", nargs="*", type=int, default=[0, 10])
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    flags = [flag for flag in ["--four", "--prune"] if getattr(args, flag[2:])]
    reference = read_bounds(args.judge / f"{args.sample}.csv")
    if args.refine:
        if len(args.refine) < 2:
            parser.error("--refine needs a baseline and at least one candidate")
        refine(args, reference)
        return
    for ms in args.budgets:
        prefix = "hybrid" if args.sample == "reference" else "coverage-hybrid"
        path = args.out / f"{prefix}-{ms}.csv"
        subprocess.run([args.exe, args.judge / f"{args.sample}.txt", path, "0", "0",
                        "50", "hybrid", "models/value-distilled-v5.txt", str(ms), *flags], check=True)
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
              "median us", median(times), "p95 us", sorted(times)[(95 * len(times) - 1) // 100],
              "max us", max(times), flush=True)


if __name__ == "__main__":
    main()
