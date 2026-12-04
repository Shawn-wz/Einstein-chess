import argparse
from collections import defaultdict
import json
from pathlib import Path
import random
from typing import TypedDict


class Position(TypedDict):
    game_id: int
    side: int
    die: int
    board: list[list[int]]


def select_positions(path: Path, count: int, seed: int) -> list[Position]:
    """Return up to count pre-move positions from the training JSONL at path.

    Use the source order within each game to divide it into thirds. Sample
    without replacement, balancing the six side/stage combinations as far
    as the available records allow.
    """
    games: dict[int, list[Position]] = defaultdict(list)
    with path.open(encoding="utf-8-sig") as source:
        for line_number, line in enumerate(source, 1):
            position: Position = json.loads(line)
            game_id, side, die = position["game_id"], position["side"], position["die"]
            board = position["board"]
            if (
                type(game_id) is not int or not 0 <= game_id < 2**32
                or type(side) is not int or side not in (1, -1)
                or type(die) is not int or not 1 <= die <= 6
                or not isinstance(board, list) or len(board) != 5
                or any(
                    not isinstance(row, list) or len(row) != 5
                    or any(type(piece) is not int or not -6 <= piece <= 6 for piece in row)
                    for row in board
                )
            ):
                raise ValueError(f"Invalid starting position on line {line_number}.")
            games[game_id].append(position)

    strata: dict[tuple[int, int], list[Position]] = defaultdict(list)
    for positions in games.values():
        for ply, position in enumerate(positions):
            stage = 3 * ply // len(positions)
            strata[position["side"], stage].append(position)

    rng = random.Random(seed)
    buckets = list(strata.values())
    rng.shuffle(buckets)
    for bucket in buckets:
        rng.shuffle(bucket)

    selected = []
    while buckets and len(selected) < count:
        for bucket in buckets[: count - len(selected)]:
            selected.append(bucket.pop())
        buckets = [bucket for bucket in buckets if bucket]
    rng.shuffle(selected)
    return selected


def main() -> None:
    """Sample starting positions and write their boards to the C++ input file."""
    parser = argparse.ArgumentParser(description="Select GRPO starts from training JSONL.")
    parser.add_argument("train", type=Path, help="Scored training samples in game order.")
    parser.add_argument("output", type=Path)
    parser.add_argument("--groups", type=int, default=48)
    parser.add_argument("--seed", type=int, default=6401)
    args = parser.parse_args()
    if args.groups < 1:
        parser.error("--groups must be positive.")
    try:
        if args.train.resolve() == args.output.resolve() or (
            args.output.exists() and args.train.samefile(args.output)
        ):
            parser.error("The output must differ from the training file.")
        positions = select_positions(args.train, args.groups, args.seed)
        if len(positions) < args.groups:
            parser.error(f"Requested {args.groups} positions, found {len(positions)}.")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with args.output.open("w", encoding="ascii") as output:
            for position in positions:
                header = [position["game_id"], position["side"], position["die"]]
                cells = [piece for row in position["board"] for piece in row]
                output.write(" ".join(map(str, header + cells)) + "\n")
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.error(str(error))
    print(f"Selected {len(positions)} starting positions in {args.output}")


if __name__ == "__main__":
    main()
