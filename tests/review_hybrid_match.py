"""Check paired match logs and bootstrap whole openings, including both colors."""
import argparse
import csv
import random
from collections import Counter, defaultdict
from pathlib import Path
from statistics import mean, median


def summarize(label: str, rows: list[dict]) -> None:
    """Report elapsed time and separate proof decisions from incomplete V5 searches."""
    times = sorted(r["us"] for r in rows)
    depths = [r["depth"] for r in rows if not r["proven"]]
    print(label, "moves", len(rows), "proofs", len(rows) - len(depths),
          "V5 median depth", median(depths) if depths else None, "fallbacks", depths.count(0),
          "median us", median(times), "p95 us", times[(95 * len(times) - 1) // 100],
          "max us", times[-1], "over 50ms", sum(t > 50000 for t in times))


def main() -> None:
    """Read one or more CSV shards with one complete game per seed and assignment."""
    parser = argparse.ArgumentParser()
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    games = defaultdict(list)
    groups = defaultdict(list)
    for path in args.logs:
        with path.open() as data:
            for raw in csv.DictReader(data):
                row = {k: int(v) for k, v in raw.items()}
                color = row["hybrid"]
                game = games[row["seed"], color]
                assert color in (1, -1) and row["ply"] == len(game) + 1
                assert row["side"] == (-1) ** len(game)
                assert not game or not game[-1]["winner"]
                assert row["winner"] in (0, row["side"])
                game.append(row)
                hybrid = row["side"] == color
                assert not row["proven"] or (hybrid and row["pieces"] <= 6)
                groups["hybrid" if hybrid else "V5"].append(row)
    scores = []
    for seed in sorted({key[0] for key in games}):
        red, blue = games[seed, 1], games[seed, -1]
        assert red and blue and red[-1]["winner"] and blue[-1]["winner"]
        assert all(a["die"] == b["die"] for a, b in zip(red, blue))
        scores.append(((red[-1]["winner"] == 1) + (blue[-1]["winner"] == -1)) / 2)
    rng = random.Random(68300)
    samples = sorted(mean(rng.choices(scores, k=len(scores))) for _ in range(10000))
    print("pairs", len(scores), "scores", Counter(scores), "hybrid wins", int(2 * sum(scores)),
          "rate", mean(scores), "95% interval", samples[249], samples[9749])
    for name, rows in sorted(groups.items()):
        summarize(name, rows)
        for lo, hi in [(7, 12), (5, 6), (2, 4)]:
            subset = [r for r in rows if lo <= r["pieces"] <= hi]
            if subset:
                summarize(f"  {lo}-{hi}", subset)


if __name__ == "__main__":
    main()
