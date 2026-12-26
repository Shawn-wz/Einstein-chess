"""Validate paired merge-match logs and summarize pair outcomes, depth and timing."""
import argparse
import csv
import json
import math
import random
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median


def percentile(samples: list[int], q: float) -> int:
    """Return the nearest-rank percentile of a sorted nonempty list."""
    return samples[max(0, min(len(samples) - 1, int(q * len(samples)) - 1))]


def sign_test_p(double_wins: int, double_losses: int) -> float:
    """Two-sided exact binomial sign test on decisive pairs."""
    n = double_wins + double_losses
    if n == 0:
        return 1.0
    k = min(double_wins, double_losses)
    tail = sum(math.comb(n, i) for i in range(k + 1)) / (2 ** n)
    return min(1.0, 2 * tail)


def summarize(rows: list[dict], limit_us: int) -> dict:
    """Summarize one side's decisions, separating proofs from incomplete searches."""
    times = sorted(r["us"] for r in rows)
    unproven = [r for r in rows if not r["proven"]]
    depths = [r["depth"] for r in unproven]
    return {
        "moves": len(rows),
        "proven": len(rows) - len(unproven),
        "median_depth": median(depths) if depths else None,
        "fallbacks": sum(1 for r in unproven if r["depth"] == 0),
        "median_us": median(times) if times else None,
        "p95_us": percentile(times, 0.95) if times else None,
        "max_us": times[-1] if times else None,
        "over_limit": sum(t > limit_us for t in times),
    }


def print_summary(label: str, stats: dict, limit_ms: int) -> None:
    """Print one compact line."""
    print(label, "moves", stats["moves"], "proven", stats["proven"],
          "median depth", stats["median_depth"], "fallbacks", stats["fallbacks"],
          "median us", stats["median_us"], "p95 us", stats["p95_us"],
          "max us", stats["max_us"], f"over {limit_ms}ms", stats["over_limit"])


def main() -> None:
    """Check complete games and shared dice prefixes, then report pair statistics."""
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path, help="output folder from run_merge_match.py")
    parser.add_argument("--resamples", type=int, default=40000)
    parser.add_argument("--bootstrap-seed", type=int, default=20261226)
    parser.add_argument("--limit-ms", type=int, default=50)
    parser.add_argument("--json", type=Path, default=None)
    args = parser.parse_args()
    limit_us = args.limit_ms * 1000
    paths = sorted(args.folder.glob("match-*.csv"))
    if not paths:
        raise SystemExit("No match-*.csv shards found")
    games = defaultdict(list)
    for path in paths:
        with path.open() as data:
            for raw in csv.DictReader(data):
                row = {}
                for key, value in raw.items():
                    if key in ("red_layout", "blue_layout"):
                        row[key] = value
                    else:
                        row[key] = int(value)
                color = row["a_color"]
                game = games[row["seed"], color]
                if "red_layout" in row:
                    for text in (row["red_layout"], row["blue_layout"]):
                        assert sorted(text) == list("123456")
                    if game:
                        assert (game[0]["red_layout"], game[0]["blue_layout"]) == (
                            row["red_layout"], row["blue_layout"])
                assert color in (1, -1) and row["ply"] == len(game) + 1
                assert row["side"] == (1 if len(game) % 2 == 0 else -1)
                assert row["die"] in range(1, 7) and row["pieces"] in range(1, 13)
                assert row["proven"] in (0, 1) and row["eliminated"] >= 0
                assert not row["proven"] or (row["pieces"] <= 6 and row["depth"] == 0)
                assert not game or not game[-1]["winner"]
                assert row["winner"] in (0, row["side"])
                game.append(row)
    seeds = sorted({key[0] for key in games})
    scores = []
    actor_rows = {"A": [], "B": []}
    layout_counts = Counter() if "red_layout" in next(iter(games.values()))[0] else None
    for seed in seeds:
        red, blue = games[seed, 1], games[seed, -1]
        assert red and blue and red[-1]["winner"] and blue[-1]["winner"]
        if layout_counts is not None:
            assert (red[0]["red_layout"], red[0]["blue_layout"]) == (blue[0]["red_layout"], blue[0]["blue_layout"])
            layout_counts[red[0]["red_layout"], red[0]["blue_layout"]] += 1
        assert all(a["die"] == b["die"] for a, b in zip(red, blue))
        scores.append(int(red[-1]["winner"] == 1) + int(blue[-1]["winner"] == -1))
        for game in (red, blue):
            for row in game:
                actor_rows["A" if row["side"] == row["a_color"] else "B"].append(row)
    rng = random.Random(args.bootstrap_seed)
    draws = sorted(sum(rng.choices(scores, k=len(scores))) * 50 / len(scores)
                   for _ in range(args.resamples))
    lo, hi = percentile(draws, 0.025), percentile(draws, 0.975)
    counts = [scores.count(0), scores.count(1), scores.count(2)]
    p_value = sign_test_p(counts[2], counts[0])
    print("pairs", len(scores), "scores 0/1/2", counts,
          "A wins", sum(scores), "rate %", round(100 * sum(scores) / (2 * len(scores)), 4),
          "95% CI", lo, hi, "sign p", round(p_value, 4))
    if layout_counts is not None:
        print("layout pairs distinct", len(layout_counts), "top",
              layout_counts.most_common(5))
    summary = {
        "pairs": len(scores),
        "wins": sum(scores),
        "rate_pct": 100 * sum(scores) / (2 * len(scores)),
        "ci95": [lo, hi],
        "score_counts": counts,
        "sign_test_p": p_value,
        "limit_ms": args.limit_ms,
        "seeds": seeds,
        "scores": scores,
        "actors": {},
    }
    if layout_counts is not None:
        summary["layout_pairs"] = {
            "distinct": len(layout_counts),
            "top": [{"red": red, "blue": blue, "pairs": count}
                    for (red, blue), count in layout_counts.most_common(10)],
        }
    for actor in ("A", "B"):
        rows = actor_rows[actor]
        actor_summary = {"overall": summarize(rows, limit_us), "ply": {}, "pieces": {}}
        print(f"{actor} overall", end=" ")
        print_summary("", actor_summary["overall"], args.limit_ms)
        for name, lo_ply, hi_ply in (("1-6", 1, 6), ("7-12", 7, 12), ("13+", 13, 10**9)):
            subset = [r for r in rows if lo_ply <= r["ply"] <= hi_ply]
            if subset:
                stats = summarize(subset, limit_us)
                actor_summary["ply"][name] = stats
                print(f"{actor} ply {name}", end=" ")
                print_summary("", stats, args.limit_ms)
        for name, lo_p, hi_p in ((">=7", 7, 12), ("5-6", 5, 6), ("2-4", 2, 4)):
            subset = [r for r in rows if lo_p <= r["pieces"] <= hi_p]
            if subset:
                stats = summarize(subset, limit_us)
                actor_summary["pieces"][name] = stats
                print(f"{actor} pieces {name}", end=" ")
                print_summary("", stats, args.limit_ms)
        summary["actors"][actor] = actor_summary
    out = args.json or (args.folder / "summary.json")
    out.write_text(json.dumps(summary, indent=2))
    print("wrote", out)


if __name__ == "__main__":
    main()
