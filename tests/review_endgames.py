"""Replay five/six-piece positions and cross-check the old exact candidate set."""
import argparse
import csv
import subprocess
from collections import defaultdict
from fractions import Fraction
from pathlib import Path
from statistics import mean, median


def read_bounds(path: Path) -> dict:
    """Read move intervals using exact fractions, keyed by game and ply."""
    rows = defaultdict(dict)
    with path.open() as source:
        for row in csv.DictReader(source):
            key = row["id"], row["ply"]
            low, high = (Fraction(int(row[k]), int(row["denom"])) for k in ("lower", "upper"))
            assert 0 <= low <= high <= 1 and row["move"] not in rows[key]
            rows[key][row["move"]] = low, high
    return rows


def exact(moves: dict) -> bool:
    """Return True if all legal move values have collapsed to points."""
    return all(lo == hi for lo, hi in moves.values())


def replay(args: argparse.Namespace, name: str, keys: set, options: list[str]) -> None:
    """Run a selected sample and verify every new interval and root proof."""
    source = args.proof
    old = read_bounds(source / "sample.csv")
    lines = (source / "sample.txt").read_text().splitlines()
    plan = args.out / (name + ".txt")
    plan.write_text("".join(line + "\n" for line in lines if tuple(line.split()[:2]) in keys))
    result = args.out / (name + ".csv")
    subprocess.run([args.exe, plan, result, *options, *args.flags], check=True)
    new = read_bounds(result)
    assert new.keys() == keys
    times, nodes, cuts, proofs = {}, {}, {}, set()
    with result.open() as data:
        for row in csv.DictReader(data):
            key = row["id"], row["ply"]
            times[key] = int(row["us"])
            nodes[key] = int(row["nodes"])
            cuts[key] = int(row.get("cuts", 0))
            move = row["move"]
            a, b = new[key][move]
            c, d = old[key][move]
            assert max(a, c) <= min(b, d), (key, move, a, b, c, d)
            if row["proven"] == "1":
                assert all(a >= hi for m, (_, hi) in new[key].items() if m != move)
                proofs.add(key)
    known = errors = complete = large = 0
    widths = []
    with (source / "review.csv").open() as data:
        for row in csv.DictReader(data):
            key = row["id"], row["ply"]
            if key not in keys:
                continue
            moves = new[key]
            assert moves.keys() == old[key].keys()
            complete += exact(moves)
            move = row["m50"]
            lo, hi = moves[move]
            lower = max(0, max(l for l, _ in moves.values()) - hi)
            upper = max([0] + [h - lo for m, (_, h) in moves.items() if m != move])
            errors += lower > 0
            large += lower > Fraction(1, 20)
            known += lower > 0 or upper == 0
            if lower == 0 and upper > 0:
                widths.append(upper)
    assert known + len(widths) == len(keys)
    print(name, "positions", len(keys), "moves", sum(map(len, new.values())),
          "complete", complete, "certified", len(proofs), "known50", known, "errors50", errors,
          "large", large, "unknown mean loss width pp", round(100 * float(mean(widths)), 3) if widths else 0,
          "nodes", sum(nodes.values()), "cuts", sum(cuts.values()), "median us", median(times.values()),
          "p95 us", sorted(times.values())[(95 * len(times) - 1) // 100],
          "max us", max(times.values()), flush=True)
    if name == "reference":
        assert new == {key: old[key] for key in keys}


def main() -> None:
    """Select saved cases and benchmark complete scores and early decisions."""
    parser = argparse.ArgumentParser()
    parser.add_argument("proof", type=Path)
    parser.add_argument("--exe", type=Path, default=Path("build/endgame.exe"))
    parser.add_argument("--out", type=Path, default=Path("build/review"))
    parser.add_argument("--four", action="store_true")
    parser.add_argument("--prune", action="store_true")
    parser.add_argument("--runs", nargs="+", choices=["reference", "coverage", "choice10", "choice50", "choice500"],
                        default=["reference", "coverage", "choice50", "choice500"])
    args = parser.parse_args()
    args.flags = [flag for flag in ["--four", "--prune"] if getattr(args, flag[2:])]
    args.out.mkdir(parents=True, exist_ok=True)
    old = read_bounds(args.proof / "sample.csv")
    with (args.proof / "review.csv").open() as data:
        keys = {(r["id"], r["ply"]) for r in csv.DictReader(data) if int(r["pieces"]) in (5, 6)}
    if "reference" in args.runs:
        replay(args, "reference", {k for k in old if exact(old[k])}, ["16", "5000000", "0", "all"])
    if "coverage" in args.runs:
        replay(args, "coverage", keys, ["12", "150000", "0", "all"])
    for ms in [10, 50, 500]:
        if f"choice{ms}" in args.runs:
            replay(args, f"choice{ms}", keys, ["20", "5000000", str(ms), "choice"])


if __name__ == "__main__":
    main()
