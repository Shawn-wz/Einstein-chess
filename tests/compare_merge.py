"""Compute paired win-rate differences between summary.json files on shared seeds."""
import argparse
import json
import random
from pathlib import Path


def percentile(samples: list[int], q: float) -> int:
    """Return the nearest-rank percentile of a sorted nonempty list."""
    return samples[max(0, min(len(samples) - 1, int(q * len(samples)) - 1))]


def main() -> None:
    """Resample whole pairs to compare two candidate win rates against the baseline."""
    parser = argparse.ArgumentParser()
    parser.add_argument("summaries", nargs="+", type=Path)
    parser.add_argument("--labels", nargs="+", default=None)
    parser.add_argument("--resamples", type=int, default=40000)
    parser.add_argument("--bootstrap-seed", type=int, default=20261226)
    parser.add_argument("--json", type=Path, default=None)
    args = parser.parse_args()
    labels = args.labels or [p.parent.name for p in args.summaries]
    if len(labels) != len(args.summaries):
        raise SystemExit("Need one label per summary")
    data = []
    for path in args.summaries:
        item = json.loads(path.read_text())
        data.append(dict(zip(item["seeds"], item["scores"])))
    seeds = sorted(data[0])
    assert all(sorted(d) == seeds for d in data), "Seed sets differ"
    print("common pairs", len(seeds))
    results = []
    for i in range(len(data)):
        for j in range(i + 1, len(data)):
            a = [data[i][s] for s in seeds]
            b = [data[j][s] for s in seeds]
            differences = [y - x for x, y in zip(a, b)]
            diff = sum(differences) * 50 / len(seeds)
            rng = random.Random(args.bootstrap_seed)
            indices = range(len(seeds))
            draws = sorted(sum(differences[i] for i in rng.choices(indices, k=len(seeds)))
                           * 50 / len(seeds) for _ in range(args.resamples))
            lo, hi = percentile(draws, 0.025), percentile(draws, 0.975)
            wins = sum(x > y for x, y in zip(b, a))
            losses = sum(x < y for x, y in zip(b, a))
            print(f"{labels[j]} - {labels[i]}: {diff:+.3f} pp, 95% CI [{lo:+.3f}, {hi:+.3f}], "
                  f"pairs higher/lower {wins}/{losses}")
            results.append({"first": labels[i], "second": labels[j], "diff_pp": diff,
                            "ci95": [lo, hi], "pairs_higher": wins, "pairs_lower": losses})
    if args.json:
        args.json.write_text(json.dumps(results, indent=2))
        print("wrote", args.json)


if __name__ == "__main__":
    main()
