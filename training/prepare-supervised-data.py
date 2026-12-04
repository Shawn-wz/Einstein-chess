import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from typing import Any

from read_sample import read_sample

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"
PILOT_NAME = "einstein-6.3.2-pilot-v2"
DATASET_NAME = "einstein-6.3.6"

# The match tool exports both assignments, with the swapped IDs offset by pairs.
Batch = tuple[str, str, int, int, int]
BATCHES: tuple[Batch, ...] = (
    ("search3", "search3", 700, 63601, 1000),
    ("search3", "greedy", 160, 63602, 3000),
    ("greedy", "random", 80, 63603, 4000),
)
PositionKey = tuple[int, ...]
Game = list[tuple[str, PositionKey]]


def position_key(sample: dict[str, Any]) -> PositionKey:
    """Return the board and die in the policy's moving-side orientation."""
    board = tuple(piece for row in sample["board"] for piece in row)
    if sample["side"] == -1:
        board = tuple(-piece for piece in reversed(board))
    return (*board, sample["die"])


def read_games(path: Path) -> dict[int, Game]:
    """Read scored samples in ply order, indexed by their exported game ID.

    Validate each record through the trainer's soft-label reader.
    """
    games: dict[int, Game] = {}
    with path.open(encoding="utf-8") as samples:
        for line in samples:
            sample = read_sample(line, mode="soft", temperature=1.0)
            games.setdefault(sample["game_id"], []).append((line, position_key(sample)))
    return games


def export_batch(match: Path, directory: Path, batch: Batch) -> dict[int, Game]:
    """Run one batch and return the games with depth-3 scores for each move.

    Use directory for the temporary JSONL output. Raise on export failure or
    when the exported game IDs differ from the batch's assigned range.
    """
    red, blue, pairs, seed, first_id = batch
    path = directory / f"{seed}.jsonl"
    subprocess.run(
        [str(match), red, blue, str(pairs), str(seed), "--export", str(path), str(first_id)],
        check=True,
        stdout=subprocess.DEVNULL,
    )
    games = read_games(path)
    if games.keys() != set(range(first_id, first_id + 2 * pairs)):
        raise ValueError(f"Unexpected game IDs in batch {seed}.")
    return games


def select_games(
    batches: list[dict[int, Game]],
) -> tuple[dict[int, Game], dict[int, Game]]:
    """Return training and validation games, keeping color pairs together.

    Use every fifth opening/dice pair for validation. In depth-3 self-play
    both assignments follow the same trajectory, so keep the first game.
    """
    train: dict[int, Game] = {}
    validation: dict[int, Game] = {}
    for (red, blue, pairs, seed, first_id), games in zip(BATCHES, batches, strict=True):
        for pair in range(pairs):
            first = first_id + pair
            swapped = first + pairs
            split = validation if pair % 5 == 4 else train
            split[first] = games[first]
            if red != blue:
                split[swapped] = games[swapped]
            elif [key for _, key in games[first]] != [key for _, key in games[swapped]]:
                raise ValueError(f"Self-play pair {first}/{swapped} differs in batch {seed}.")
    return train, validation


def collect_samples(
    games: dict[int, Game],
    seen: set[PositionKey],
) -> tuple[list[str], Counter[str], int]:
    """Return unique sample lines, phase counts, and number of contributing games.

    Add retained positions to seen. Determine each phase by the original ply
    index, before any duplicate sample is removed.
    """
    lines: list[str] = []
    phases: Counter[str] = Counter()
    contributing_games = 0
    for game in games.values():
        before = len(lines)
        for ply, (line, key) in enumerate(game):
            if key in seen:
                continue
            seen.add(key)
            lines.append(line)
            phase = ("opening", "middlegame", "endgame")[3 * ply // len(game)]
            phases[phase] += 1
        contributing_games += int(len(lines) > before)
    return lines, phases, contributing_games


def main() -> None:
    """Expand pilot v2 and write disjoint training and validation JSONL files."""
    parser = argparse.ArgumentParser(description=main.__doc__)
    parser.add_argument("--match", type=Path, default=BUILD / "Einstein-match.exe")
    parser.add_argument("--pilot", type=Path, default=BUILD / "6.3.2-pilot-v2")
    parser.add_argument("--output", type=Path, default=BUILD / "6.3.6")
    args = parser.parse_args()

    pilot_train = read_games(args.pilot / f"{PILOT_NAME}-train.jsonl")
    pilot_validation = read_games(args.pilot / f"{PILOT_NAME}-validation.jsonl")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)

    with TemporaryDirectory(dir=output) as staging:
        directory = Path(staging)
        with ThreadPoolExecutor(max_workers=len(BATCHES)) as workers:
            futures = [
                workers.submit(export_batch, args.match.resolve(), directory, batch)
                for batch in BATCHES
            ]
            batches = [future.result() for future in futures]
        train, validation = select_games(batches)

        # Preserve pilot membership, then prefer new validation over new train.
        seen: set[PositionKey] = set()
        parts: dict[str, list[str]] = {}
        for name, games in (
            ("pilot-validation", pilot_validation),
            ("pilot-train", pilot_train),
            ("new-validation", validation),
            ("new-train", train),
        ):
            lines, phases, contributing = collect_samples(games, seen)
            parts[name] = lines
            raw_count = sum(map(len, games.values()))
            print(f"{name}: {len(lines)}/{raw_count} samples, "
                  f"{contributing}/{len(games)} games, {dict(phases)}")

        filenames = []
        for split in ("train", "validation"):
            filename = f"{DATASET_NAME}-{split}.jsonl"
            with (directory / filename).open("w", encoding="utf-8", newline="\n") as samples:
                samples.writelines(parts[f"pilot-{split}"])
                samples.writelines(parts[f"new-{split}"])
            filenames.append(filename)
        for filename in filenames:
            (directory / filename).replace(output / filename)


if __name__ == "__main__":
    main()
