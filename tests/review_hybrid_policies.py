"""Run hybrid proof policies on a fixed judge sample and summarize decisions."""
import argparse
import csv
import json
from collections import defaultdict
from fractions import Fraction
from pathlib import Path
from statistics import mean, median
import subprocess


def percentile(samples: list[int], q: float) -> int:
    """Return the nearest-rank percentile of a sorted nonempty list."""
    return samples[max(0, min(len(samples) - 1, int(q * len(samples)) - 1))]


def read_judge(path: Path) -> dict:
    """Read move intervals keyed by game id and ply."""
    rows = defaultdict(dict)
    with path.open() as source:
        for row in csv.DictReader(source):
            key = row["id"], int(row["ply"])
            low, high = (Fraction(int(row[k]), int(row["denom"])) for k in ("lower", "upper"))
            assert 0 <= low <= high <= 1 and row["move"] not in rows[key]
            rows[key][row["move"]] = low, high
    return rows


def parse_config(spec: str) -> dict:
    """Parse name|weights|proofMs|maxPieces|maxDistance|prune."""
    parts = spec.split("|")
    if len(parts) != 6:
        raise SystemExit("Config must be name|weights|proofMs|maxPieces|maxDistance|prune")
    name, weights, proof, pieces, distance, prune = parts
    return {
        "name": name,
        "weights": Path(weights),
        "proof_ms": int(proof),
        "max_pieces": int(pieces),
        "max_distance": int(distance),
        "prune": int(prune) != 0,
    }


def main() -> None:
    """Run every policy through endgame.exe and score against the judge intervals."""
    parser = argparse.ArgumentParser()
    parser.add_argument("positions", type=Path, help="sample.txt in endgame format")
    parser.add_argument("judge", type=Path, help="judge CSV with id,ply,move,lower,upper,denom")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--exe", type=Path, default=Path("build/round4/endgame.exe"))
    parser.add_argument("--config", action="append", required=True,
                        help="name|weights|proofMs|maxPieces|maxDistance|prune")
    parser.add_argument("--baseline", action="append", default=None,
                        help="config name for paired gains; may be repeated")
    parser.add_argument("--exact-only", action="store_true",
                        help="keep only positions whose every candidate value is exact")
    parser.add_argument("--limit-ms", type=int, default=50)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=False)
    configs = [parse_config(spec) for spec in args.config]
    judged = read_judge(args.judge)
    if args.exact_only:
        selected = {key for key, moves in judged.items()
                    if all(low == high for low, high in moves.values())}
    else:
        selected = set(judged)
    lines = args.positions.read_text().splitlines()
    plan = args.out / "sample.txt"
    chosen = [line for line in lines if (line.split()[0], int(line.split()[1])) in selected]
    chosen_keys = {(line.split()[0], int(line.split()[1])) for line in chosen}
    assert chosen_keys == selected
    plan.write_text("".join(line + "\n" for line in chosen))
    config_names = {config["name"] for config in configs}
    baselines = args.baseline or [configs[0]["name"]]
    for baseline_name in baselines:
        if baseline_name not in config_names:
            raise SystemExit(f"Unknown baseline: {baseline_name}")
    summary = {"positions": len(selected), "configs": {}, "paired_vs_baseline": {}}
    moves_by_config = {}
    print(f"positions {len(selected)} (exact only: {args.exact_only})")
    print("config,proven,known_optimal,known_errors,large,unknown,loss_low_pp,loss_high_pp,"
          "median_us,p95_us,max_us,over_limit")
    for config in configs:
        name = config["name"]
        output = args.out / f"{name}.csv"
        command = [str(args.exe), str(plan), str(output), "0", "0", str(args.limit_ms), "hybrid",
                   str(config["weights"]), str(config["proof_ms"]), "--four",
                   "--max-pieces", str(config["max_pieces"]),
                   "--max-distance", str(config["max_distance"])]
        if config["prune"]:
            command.append("--prune")
        with (args.out / f"{name}.log").open("w") as log:
            subprocess.run(command, check=True, stdout=log, stderr=subprocess.STDOUT)
        losses, upper, times = {}, {}, []
        moves_selected = {}
        proven = 0
        with output.open() as data:
            for row in csv.DictReader(data):
                key = row["id"], int(row["ply"])
                assert key in selected and key not in moves_selected
                moves = judged[key]
                move = row["move"]
                assert move in moves
                low_chosen, high_chosen = moves[move]
                lower = max(Fraction(0), max(low for low, _ in moves.values()) - high_chosen)
                loss_upper = max([Fraction(0)] + [high - low_chosen for other, (low, high) in moves.items()
                                                  if other != move])
                losses[key] = lower
                upper[key] = loss_upper
                times.append(int(row["us"]))
                moves_selected[key] = move
                if int(row["proven"]):
                    assert lower == 0
                    proven += 1
        assert moves_selected.keys() == selected and len(times) == len(selected)
        moves_by_config[name] = moves_selected
        known_optimal = sum(value == 0 for value in upper.values())
        known_errors = sum(value > 0 for value in losses.values())
        large = sum(value > Fraction(1, 20) for value in losses.values())
        unknown = len(selected) - known_optimal - known_errors
        sorted_times = sorted(times)
        stats = {
            "proven": proven,
            "known_optimal": known_optimal,
            "known_errors": known_errors,
            "large": large,
            "unknown": unknown,
            "loss_low_pp": 100 * float(mean(losses.values())),
            "loss_high_pp": 100 * float(mean(upper.values())),
            "median_us": median(sorted_times),
            "p95_us": percentile(sorted_times, 0.95),
            "max_us": sorted_times[-1],
            "over_limit": sum(t > args.limit_ms * 1000 for t in sorted_times),
        }
        summary["configs"][name] = stats
        print(name, proven, known_optimal, known_errors, large, unknown,
              round(stats["loss_low_pp"], 5), round(stats["loss_high_pp"], 5),
              stats["median_us"], stats["p95_us"], stats["max_us"], stats["over_limit"],
              sep=",")
    for baseline_name in baselines:
        print(f"paired_move_gain_vs_{baseline_name},changed,better,worse,ties,undecided,"
              "gain_low_pp,gain_high_pp")
        base_moves = moves_by_config[baseline_name]
        summary["paired_vs_baseline"][baseline_name] = {}
        for name, moves_selected in moves_by_config.items():
            if name == baseline_name:
                continue
            changed = better = worse = ties = undecided = 0
            gain_low, gain_high = [], []
            for key in selected:
                scores = judged[key]
                old, new = base_moves[key], moves_selected[key]
                if old == new:
                    continue
                changed += 1
                low_old, high_old = scores[old]
                low_new, high_new = scores[new]
                lo, hi = low_new - high_old, high_new - low_old
                gain_low.append(lo)
                gain_high.append(hi)
                if lo > 0:
                    better += 1
                elif hi < 0:
                    worse += 1
                elif lo == 0 and hi == 0:
                    ties += 1
                else:
                    undecided += 1
            low_pp = 100 * float(sum(gain_low) / len(selected)) if gain_low else 0.0
            high_pp = 100 * float(sum(gain_high) / len(selected)) if gain_high else 0.0
            summary["paired_vs_baseline"][baseline_name][name] = {
                "changed": changed, "better": better, "worse": worse, "ties": ties,
                "undecided": undecided, "gain_low_pp": low_pp, "gain_high_pp": high_pp}
            print(name, changed, better, worse, ties, undecided, round(low_pp, 5),
                  round(high_pp, 5), sep=",")
    (args.out / "summary.json").write_text(json.dumps(summary, indent=2))
    print("wrote", args.out / "summary.json")


if __name__ == "__main__":
    main()
