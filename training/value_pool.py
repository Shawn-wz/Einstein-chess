"""Build game-disjoint pre-roll datasets from value-roots output."""
import argparse
from dataclasses import dataclass
from itertools import islice
import json
from pathlib import Path
import random
from typing import Iterator

Board = tuple[int, ...]


def orbit(board: Board, side: int) -> bytes:
    """Return a canonical key for all eight views, with the mover first."""
    slots = bytearray([25] * 12)
    for square, piece in enumerate(board):
        if piece:
            slot = abs(piece) - 1 + (6 if piece * side < 0 else 0)
            slots[slot] = square if side > 0 else 24 - square
    transposed = slots.translate(TRANSPOSE)
    return min(min(v[:6], v[:6][::-1]) + min(v[6:], v[6:][::-1])
               for v in (bytes(slots), bytes(transposed)))


TRANSPOSE = bytes((i % 5 * 5 + i // 5) if i < 25 else i for i in range(256))


def grid(board: Board) -> list[list[int]]:
    """Convert a flat position to the trainer's row-major board."""
    return [list(board[i:i + 5]) for i in range(0, 25, 5)]


@dataclass
class Root:
    game: int
    ply: int
    side: int
    die: int
    played: str
    board: Board
    moves: list[str]

    def children(self) -> Iterator[tuple[str, Board]]:
        """Yield only nonterminal pre-roll successors in engine move order."""
        for move in self.moves:
            if move.endswith("*"):
                continue
            a, b, c, d = map(int, move)
            cells = list(self.board)
            cells[5 * c + d], cells[5 * a + b] = cells[5 * a + b], 0
            yield move, tuple(cells)

    def row(self, move: str, board: Board, source: str) -> dict:
        """Keep each successor linked to its original game, ply and die."""
        return dict(game_id=self.game, ply=self.ply + bool(move), die=self.die, move=move,
                    side=-self.side if move else self.side, board=grid(board), source=source)


def roots(path: Path) -> Iterator[Root]:
    """Read ordered games and check the played move against the next board."""
    expected = None
    previous = -1
    with path.open() as stream:
        for line in stream:
            fields = line.split()
            root = Root(*map(int, fields[:4]), fields[4], tuple(map(int, fields[5:30])), fields[30:])
            if expected is not None and (root.game, root.ply, root.side, root.board) != expected:
                raise ValueError(f"Broken trajectory at {root.game}/{root.ply}")
            if expected is None:
                if root.game != previous + 1 or root.ply != 1 or root.side != 1:
                    raise ValueError("Expected consecutive game IDs from zero and red openings")
                previous = root.game
            expected = None
            if root.played + "*" not in root.moves:
                child = dict(root.children())[root.played]
                expected = root.game, root.ply + 1, -root.side, child
            yield root
    if expected is not None:
        raise ValueError("Incomplete last game")


def write_rows(path: Path, rows: list[dict]) -> None:
    """Write compact JSON lines in the order supplied."""
    if path.exists():
        with path.open(encoding="utf-8") as previous:
            if any(row != json.loads(line) for row, line in zip(rows, previous, strict=True)):
                raise ValueError(f"Use a fresh directory for a changed plan: {path}")
        return
    with path.open("w", encoding="utf-8") as output:
        for row in rows:
            print(json.dumps(row, separators=(",", ":")), file=output)


def held_out(path: Path, old: Path, games: int, count: int, seed: int) -> set[bytes]:
    """Reserve test, then validation games and their candidate orbits before training."""
    blocked = set()
    for split in ("train", "validation"):
        with (old / f"depth5.{split}.jsonl").open() as stream:
            for line in stream:
                row = json.loads(line)
                blocked.add(orbit(tuple(p for r in row["board"] for p in r), row["side"]))
    rng = random.Random(seed)
    source = roots(path / "roots.txt")
    for index, split in enumerate(("test", "validation")):
        seen, natural, proof = set(), [], []
        for root in source:
            key = orbit(root.board, root.side)
            successors = [orbit(b, -root.side) for _, b in root.children()]
            if key not in blocked:
                natural.append(root.row("", root.board, "trajectory"))
            seen.update([key, *successors])
            distance = sum(8 - i // 5 - i % 5 if p > 0 else i // 5 + i % 5
                           for i, p in enumerate(root.board) if p)
            if (distance <= 26 and len(successors) == len(root.moves) >= 2
                    and blocked.isdisjoint([key, *successors])):
                proof.append(" ".join(map(str, [root.game, root.ply, split, int(root.side < 0),
                                                 root.die, *root.played, *root.board])))
            if root.game == games * (index + 1) - 1 and root.played + "*" in root.moves:
                break
        else:
            raise ValueError(f"Incomplete {split} games")
        blocked.update(seen)
        sample = rng.sample(natural, count)
        for i, row in enumerate(sample):
            row["id"] = index * count + i
        out = path / "holdout"
        out.mkdir(exist_ok=True)
        write_rows(out / f"plan5.{split}.jsonl", sample)
        folder = path / split
        folder.mkdir(exist_ok=True)
        sample_file = folder / "sample.txt"
        contents = "".join(line + "\n" for line in proof)
        if sample_file.exists() and sample_file.read_text() != contents:
            raise ValueError(f"Use a fresh directory for a changed proof sample: {sample_file}")
        sample_file.write_text(contents)
        print(split, len(natural), "eligible trajectory positions,", len(proof), "proof roots")
    return blocked


def training(path: Path, teacher: Path, blocked: set[bytes], first: int, size: int, seed: int) -> None:
    """Mine disagreements and label distinct nonterminal positions with eight-view means."""
    import torch
    from policy_model import encode_piece_coordinates
    from value_model import load_model, probabilities

    torch.set_num_threads(2)
    model = load_model(teacher)
    rng = random.Random(seed)
    pools = {"trajectory": [], "alternative": [], "disagreement": []}
    source = (r for r in roots(path / "roots.txt") if r.game >= first)
    while batch := list(islice(source, 1024)):
        inputs = []
        groups = []
        for root in batch:
            children = list(root.children())
            groups.append(children)
            inputs.append(encode_piece_coordinates(grid(root.board), root.side))
            inputs.extend(encode_piece_coordinates(grid(b), -root.side) for _, b in children)
        views = probabilities(model, torch.tensor(inputs))
        means = views.mean(1).tolist()
        scores = views.tolist()
        offset = 0
        for root, children in zip(batch, groups):
            pools["trajectory"].append((root, "", root.board, means[offset]))
            offset += 1
            # The successor is the opponent's turn. Each view minimizes its value.
            winners = set()
            if len(children) == len(root.moves) >= 2:
                for column in zip(*scores[offset:offset + len(children)]):
                    winners.add(column.index(min(column)))
            for j, (move, board) in enumerate(children):
                if move != root.played:
                    hard = len(winners) > 1 and j in winners
                    pools["disagreement" if hard else "alternative"].append(
                        (root, move, board, means[offset + j]))
            offset += len(children)

    rows, pilot = [], []
    for name, fraction in (("trajectory", 0.5), ("alternative", 0.3), ("disagreement", 0.2)):
        pool = pools[name]
        rng.shuffle(pool)
        start = len(rows)
        for root, move, board, target in pool:
            key = orbit(board, -root.side if move else root.side)
            if key in blocked:
                continue
            blocked.add(key)
            row = root.row(move, board, name)
            row.update(id=len(rows), target=target)
            rows.append(row)
            if len(rows) - start <= round(2000 * fraction):
                pilot.append({k: v for k, v in row.items() if k != "target"})
            if len(rows) - start == round(size * fraction):
                break
        print(name, len(pool), "available,", len(rows) - start, "selected")
    if len(rows) != size or len(pilot) != 2000:
        raise ValueError("Insufficient distinct samples for the requested quotas")
    (path / "pilot").mkdir(exist_ok=True)
    write_rows(path / "pilot" / "plan5.train.jsonl", pilot)
    write_rows(path / "ensemble.train.jsonl", rows)


def main() -> None:
    """Prepare natural holdouts and optional stratified training data."""
    parser = argparse.ArgumentParser()
    parser.add_argument("path", type=Path)
    parser.add_argument("old", type=Path)
    parser.add_argument("--games", type=int, default=500, help="Games per held-out split")
    parser.add_argument("--count", type=int, default=1000, help="Natural positions per split")
    parser.add_argument("--seed", type=int, default=68002)
    parser.add_argument("--teacher", type=Path, help="Also mine and label training positions")
    parser.add_argument("--size", type=int, default=200000)
    args = parser.parse_args()
    if args.games <= 0 or args.count <= 0 or args.size < 2000 or args.size % 10:
        parser.error("Use positive split sizes and a training size divisible by 10 and at least 2000.")
    blocked = held_out(args.path, args.old, args.games, args.count, args.seed)
    if args.teacher:
        training(args.path, args.teacher, blocked, 2 * args.games, args.size, args.seed)


if __name__ == "__main__":
    main()
