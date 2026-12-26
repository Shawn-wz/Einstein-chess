"""Compare candidate layout win rates on the same trial schedule.

Each summary.json comes from review_layout_match.py and stores per-trial
candidate wins for one layout against the shared 123456 baseline.
"""
import argparse
import json
import random
from pathlib import Path


def percentile(samples: list[float], q: float) -> float:
    """Return the nearest-rank percentile of a sorted nonempty list."""
    return samples[max(0, min(len(samples) - 1, int(q * len(samples)) - 1))]


def main() -> None:
    """Print win rates and paired differences of candidates against a reference."""
    parser = argparse.ArgumentParser()
    parser.add_argument("reference", type=Path, help="reference summary.json")
    parser.add_argument("candidates", nargs="+", type=Path, help="candidate summary.json files")
    parser.add_argument("--labels", nargs="+", default=None)
    parser.add_argument("--resamples", type=int, default=40000)
    parser.add_argument("--bootstrap-seed", type=int, default=20261226)
    parser.add_argument("--json", type=Path, default=None)
    args = parser.parse_args()
    labels = args.labels or [path.parent.name for path in [args.reference] + args.candidates]
    if len(labels) != len(args.candidates) + 1:
        raise SystemExit("Need one label per summary including reference")
    summaries = [json.loads(path.read_text()) for path in [args.reference] + args.candidates]
    trial_maps = [{e["trial"]: e for e in item["trials"]} for item in summaries]
    seeds = sorted(trial_maps[0])
    for mapping in trial_maps:
        assert sorted(mapping) == seeds, "Trial sets differ"
        assert all(mapping[s]["opp_layout"] == trial_maps[0][s]["opp_layout"] and
                   mapping[s]["our_side"] == trial_maps[0][s]["our_side"] for s in seeds)
    reference = [trial_maps[0][s]["cand_won"] for s in seeds]
    results = []
    n = len(seeds)
    print("reference", labels[0], "trials", n,
          "win rate %", round(100 * sum(reference) / n, 3))
    for label, mapping in zip(labels[1:], trial_maps[1:]):
        candidate = [mapping[s]["cand_won"] for s in seeds]
        diffs = [y - x for x, y in zip(reference, candidate)]
        rng = random.Random(args.bootstrap_seed)
        indices = range(n)
        draws = sorted(sum(diffs[i] for i in rng.choices(indices, k=n)) * 100 / n
                       for _ in range(args.resamples))
        lo, hi = percentile(draws, 0.025), percentile(draws, 0.975)
        diff = sum(diffs) * 100 / n
        rate = 100 * sum(candidate) / n
        print(f"{label} - {labels[0]}: win rate {rate:.3f}%, diff {diff:+.3f} pp, "
              f"95% CI [{lo:+.3f}, {hi:+.3f}], trials higher/lower "
              f"{sum(d > 0 for d in diffs)}/{sum(d < 0 for d in diffs)}")
        results.append({"reference": labels[0], "candidate": label,
                        "win_rate_pct": rate, "diff_pp": diff, "ci95": [lo, hi],
                        "trials_higher": sum(d > 0 for d in diffs),
                        "trials_lower": sum(d < 0 for d in diffs)})
    if args.json:
        args.json.write_text(json.dumps(results, indent=2))
        print("wrote", args.json)


if __name__ == "__main__":
    main()
