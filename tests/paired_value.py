"""Screen one value network against V5 on paired random openings and dice."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
from pathlib import Path
import random
from statistics import mean, median, quantiles
import subprocess


def run(job: tuple[Path, Path, str, int, int]) -> tuple[list[int], list[list[dict]]]:
    """Run one seed and check both color assignments and their shared dice prefixes."""
    exe, folder, candidate, seed, count = job
    games, moves = folder / f"{seed}.games.csv", folder / f"{seed}.moves.csv"
    with (folder / f"{seed}.log").open("w") as log:
        subprocess.run([str(exe), candidate, "value-time50=models/value-distilled-v5.txt",
                        str(count), str(seed), "--log-games", str(games), "--log-moves", str(moves)],
                       check=True, stdout=log)
    with games.open() as stream:
        outcomes = list(csv.DictReader(stream))
    if len(outcomes) != count * 2:
        raise ValueError("Incomplete game log")
    dice = [[] for _ in outcomes]
    by_model = [[], []]
    with moves.open() as stream:
        for row in csv.DictReader(stream):
            i = int(row["game_id"])
            dice[i].append(row["die"])
            by_model[int(outcomes[i][row["side"]] != candidate)].append(row)
    pairs = []
    for i, game in enumerate(outcomes):
        if int(game["game_id"]) != i or len(dice[i]) != int(game["plies"]):
            raise ValueError("Game and move logs disagree")
        if game["red" if i < count else "blue"] != candidate:
            raise ValueError("Wrong candidate color")
        if i >= count:
            if any(a != b for a, b in zip(dice[i - count], dice[i])):
                raise ValueError("Dice differ within a pair")
            pairs.append(int(outcomes[i - count]["winner_color"] == "red") +
                         int(game["winner_color"] == "blue"))
    return pairs, by_model


def main() -> None:
    """Report pair bootstrap intervals, stage depths, tail latency and fallbacks."""
    parser = argparse.ArgumentParser()
    parser.add_argument("weights", type=Path)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--exe", type=Path, default=Path("build/Einstein-match.exe"))
    parser.add_argument("--seed", type=int, default=68101)
    parser.add_argument("--batches", type=int, default=8)
    parser.add_argument("--workers", type=int, default=8)
    args = parser.parse_args()
    args.folder.mkdir(parents=True, exist_ok=False)
    jobs = [(args.exe, args.folder, f"value-time50={args.weights}", args.seed + i, 25)
            for i in range(args.batches)]
    with ThreadPoolExecutor(args.workers) as pool:
        results = list(pool.map(run, jobs))
    pairs = [score for batch, _ in results for score in batch]
    rng = random.Random(args.seed)
    samples = sorted(sum(rng.choices(pairs, k=len(pairs))) * 50 / len(pairs) for _ in range(10000))
    print(args.weights.stem, len(pairs), "pairs, losses/splits/sweeps", [pairs.count(i) for i in range(3)])
    print("wins", sum(pairs), "rate %", round(mean(pairs) * 50, 4), "95% CI", samples[249], samples[9749])
    for model, name in enumerate(("candidate", "V5")):
        rows = [row for _, moves in results for row in moves[model]]
        times = [float(r["micros"]) / 1000 for r in rows]
        depths = [median(int(r["depth"]) for r in rows if start <= int(r["move"]) <= end)
                  for start, end in ((1, 6), (7, 12), (13, 96))]
        print(name, len(rows), "depths", depths, "P95 ms", round(quantiles(times, n=100)[94], 3),
              "max ms", round(max(times), 4), "over 50 ms", sum(t > 50 for t in times),
              "fallbacks", sum(int(r["fallback"]) for r in rows))


if __name__ == "__main__":
    main()
