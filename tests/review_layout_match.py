"""Validate paired layout-match logs and summarize paired win-rate differences."""
import argparse
import csv
import json
import math
import random
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median


def percentile(samples: list[int | float], q: float) -> int | float:
    """Return the nearest-rank percentile of a sorted nonempty list."""
    return samples[max(0, min(len(samples) - 1, int(q * len(samples)) - 1))]


def sign_test_p(turn_wins: int, turn_losses: int) -> float:
    """Two-sided exact binomial sign test on discordant trials."""
    n = turn_wins + turn_losses
    if n == 0:
        return 1.0
    k = min(turn_wins, turn_losses)
    tail = sum(math.comb(n, i) for i in range(k + 1)) / (2 ** n)
    return min(1.0, 2 * tail)


def bootstrap_diff_ci(diffs: list[int], resamples: int, seed: int) -> tuple[float, float]:
    """Bootstrap the paired mean difference in percentage points over trials."""
    n = len(diffs)
    rng = random.Random(seed)
    indices = range(n)
    draws = sorted(sum(diffs[i] for i in rng.choices(indices, k=n)) * 100 / n
                   for _ in range(resamples))
    return percentile(draws, 0.025), percentile(draws, 0.975)


def summarize(rows: list[dict], limit_us: int) -> dict:
    """Summarize decisions for one layout role."""
    times = sorted(r["us"] for r in rows)
    depths = [r["depth"] for r in rows]
    return {
        "moves": len(rows),
        "median_depth": median(depths) if depths else None,
        "fallbacks": sum(1 for d in depths if d == 0),
        "median_us": median(times) if times else None,
        "p95_us": percentile(times, 0.95) if times else None,
        "max_us": times[-1] if times else None,
        "over_limit": sum(t > limit_us for t in times),
    }


def print_stats(label: str, stats: dict, limit_ms: int) -> None:
    print(label, "moves", stats["moves"], "median depth", stats["median_depth"],
          "fallbacks", stats["fallbacks"], "median us", stats["median_us"],
          "p95 us", stats["p95_us"], "max us", stats["max_us"],
          f"over {limit_ms}ms", stats["over_limit"])


def summarize_group(entries: list[dict], resamples: int, seed: int) -> dict:
    """Return win rates, paired difference, CI and sign test for one trial subset."""
    n = len(entries)
    base_wins = sum(e["base_won"] for e in entries)
    cand_wins = sum(e["cand_won"] for e in entries)
    diffs = [e["cand_won"] - e["base_won"] for e in entries]
    lo, hi = bootstrap_diff_ci(diffs, resamples, seed)
    turn_wins = sum(d > 0 for d in diffs)
    turn_losses = sum(d < 0 for d in diffs)
    return {
        "trials": n,
        "base_wins": base_wins,
        "cand_wins": cand_wins,
        "base_rate_pct": 100 * base_wins / n if n else None,
        "cand_rate_pct": 100 * cand_wins / n if n else None,
        "diff_pp": 100 * sum(diffs) / n if n else None,
        "ci95": [lo, hi],
        "turn_wins": turn_wins,
        "unchanged": sum(d == 0 for d in diffs),
        "turn_losses": turn_losses,
        "sign_test_p": sign_test_p(turn_wins, turn_losses),
    }


def print_group(label: str, result: dict) -> None:
    print(f"{label} trials {result['trials']} turn wins/unchanged/losses "
          f"{result['turn_wins']}/{result['unchanged']}/{result['turn_losses']} "
          f"base {result['base_wins']}/{result['trials']} = {result['base_rate_pct']:.3f}% "
          f"cand {result['cand_wins']}/{result['trials']} = {result['cand_rate_pct']:.3f}% "
          f"diff {result['diff_pp']:+.3f} pp 95% CI [{result['ci95'][0]:+.3f}, {result['ci95'][1]:+.3f}] "
          f"sign p {result['sign_test_p']:.4f}")


def main() -> None:
    """Check complete games and shared dice prefixes, then report paired statistics."""
    parser = argparse.ArgumentParser()
    parser.add_argument("folders", nargs="+", type=Path,
                        help="output folder(s) from run_layout_match.py")
    parser.add_argument("--resamples", type=int, default=40000)
    parser.add_argument("--bootstrap-seed", type=int, default=20261226)
    parser.add_argument("--limit-ms", type=int, default=50)
    parser.add_argument("--json", type=Path, default=None)
    args = parser.parse_args()
    paths = []
    for folder in args.folders:
        found = sorted(folder.glob("match-*.csv"))
        if not found:
            raise SystemExit(f"No match-*.csv shards found in {folder}")
        paths.extend(found)
    games = defaultdict(list)
    for path in paths:
        with path.open() as data:
            for raw in csv.DictReader(data):
                row = {}
                for key, value in raw.items():
                    if key in ("layout", "opp_layout"):
                        row[key] = value
                    else:
                        row[key] = int(value)
                assert row["layout"] in ("base", "cand")
                assert sorted(row["opp_layout"]) == list("123456")
                assert row["our_side"] in (1, -1)
                game = games[row["trial"], row["layout"]]
                assert row["ply"] == len(game) + 1
                assert row["side"] == (1 if len(game) % 2 == 0 else -1)
                assert row["die"] in range(1, 7) and row["pieces"] in range(1, 13)
                assert all(0 <= row[key] < 5 for key in ("from_row", "from_col", "to_row", "to_col"))
                assert row["depth"] >= 0 and row["us"] >= 0
                assert row["winner"] in (0, row["side"])
                assert not game or not game[-1]["winner"]
                game.append(row)
    trial_ids = sorted({key[0] for key in games})
    entries = []
    actor_rows = {"base": [], "cand": []}
    for trial in trial_ids:
        assert (trial, "base") in games and (trial, "cand") in games
        base, cand = games[trial, "base"], games[trial, "cand"]
        assert base[-1]["winner"] and cand[-1]["winner"]
        assert base[0]["our_side"] == cand[0]["our_side"]
        assert base[0]["opp_layout"] == cand[0]["opp_layout"]
        assert all(a["die"] == b["die"] for a, b in zip(base, cand))
        assert all(a["our_side"] == base[0]["our_side"] for a in base + cand)
        our_side = base[0]["our_side"]
        base_won = int(base[-1]["winner"] == our_side)
        cand_won = int(cand[-1]["winner"] == our_side)
        entries.append({"trial": trial, "our_side": our_side,
                        "opp_layout": base[0]["opp_layout"],
                        "base_won": base_won, "cand_won": cand_won})
        actor_rows["base"].extend(base)
        actor_rows["cand"].extend(cand)
    overall = summarize_group(entries, args.resamples, args.bootstrap_seed)
    print_group("overall", overall)
    red = [e for e in entries if e["our_side"] == 1]
    blue = [e for e in entries if e["our_side"] == -1]
    red_result = summarize_group(red, args.resamples, args.bootstrap_seed) if red else None
    blue_result = summarize_group(blue, args.resamples, args.bootstrap_seed) if blue else None
    if red_result:
        print_group("our red", red_result)
    if blue_result:
        print_group("our blue", blue_result)
    op_layouts = Counter(e["opp_layout"] for e in entries)
    print("opponent layouts distinct", len(op_layouts), "top", op_layouts.most_common(5))
    layout_stats = {}
    limit_us = args.limit_ms * 1000
    for actor in ("base", "cand"):
        stats = summarize(actor_rows[actor], limit_us)
        layout_stats[actor] = stats
        print_stats(actor, stats, args.limit_ms)
    summary = {
        "overall": overall,
        "red": red_result,
        "blue": blue_result,
        "opponent_layouts": {"distinct": len(op_layouts),
                             "top": [{"layout": layout, "trials": count}
                                     for layout, count in op_layouts.most_common(10)]},
        "layouts": layout_stats,
        "limit_ms": args.limit_ms,
        "trials": entries,
    }
    out = args.json or (args.folders[0] / ("summary.json" if len(args.folders) == 1
                                           else "pooled-summary.json"))
    out.write_text(json.dumps(summary, indent=2))
    print("wrote", out)


if __name__ == "__main__":
    main()
