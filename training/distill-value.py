import argparse
import hashlib
import json
import os
import random
import subprocess
import tempfile
import time
from collections import Counter
from pathlib import Path
from typing import Any, BinaryIO

Row = dict[str, Any]
SPLITS = ("train", "validation")


def read_rows(path: Path) -> list[Row]:
    """Read JSONL records from a position plan or a value dataset."""
    with path.open(encoding="utf-8") as source:
        return [json.loads(line) for line in source]


def write_rows(path: Path, rows: list[Row]) -> None:
    """Publish a complete JSONL file, leaving the old version on failure."""
    temp = path.with_suffix(".tmp")
    with temp.open("w", encoding="utf-8") as output:
        for row in rows:
            print(json.dumps(row, separators=(",", ":")), file=output)
    temp.replace(path)


def read_pool(paths: list[Path], game_ids: dict[tuple[Path, int], int]) -> list[Row]:
    """Use distinct IDs across source directories and recover ply from game order."""
    pool = []
    for path in paths:
        ply: Counter[int] = Counter()
        for sample in read_rows(path):
            key = (path.resolve().parent, sample["game_id"])
            game_id = game_ids.setdefault(key, len(game_ids))
            ply[game_id] += 1
            pool.append({
                "game_id": game_id, "ply": ply[game_id],
                "side": sample["side"], "board": sample["board"],
            })
    return pool


def sample_deeper(pool: list[Row], count: int) -> list[Row]:
    """Select roughly 10/75/15 percent opening, middlegame, and endgame."""
    early = max(1, round(count * 0.10)) if count >= 3 else 0
    late = max(1, round(count * 0.15)) if count >= 3 else 0
    middle = count - early - late
    used_games = set()
    chosen = []
    for start, end, quota in ((1, 6, early), (13, float("inf"), late), (7, 12, middle)):
        picks = []
        for row in pool:
            if len(picks) == quota:
                break
            if start <= row["ply"] <= end and row["game_id"] not in used_games:
                used_games.add(row["game_id"])
                picks.append(row)
        if len(picks) != quota:
            raise ValueError(f"Need {quota} distinct games for plies {start} to {end}; found {len(picks)}.")
        chosen.extend(picks)
    return chosen


def prepare(args: argparse.Namespace) -> None:
    """Save reproducible, disjoint depth-five and depth-seven position plans."""
    if not 2 <= args.v7_count <= args.v5_count:
        raise ValueError("Expected 2 <= v7-count <= v5-count.")
    files = [args.out / f"plan{depth}.{split}.jsonl" for depth in (5, 7) for split in SPLITS]
    if any(path.exists() for path in files):
        raise ValueError("Position plans already exist. Use label to resume or choose a new directory.")
    game_ids: dict[tuple[Path, int], int] = {}
    train = read_pool(args.train_sources, game_ids)
    validation = read_pool(args.validation_sources, game_ids)
    if {row["game_id"] for row in train} & {row["game_id"] for row in validation}:
        raise ValueError("Training and validation sources contain overlapping games.")
    rng = random.Random(args.seed)
    used_boards = set()
    next_id = 0
    plans = {}
    n5_val = max(1, round(args.v5_count * 0.10))
    n7_val = max(1, round(args.v7_count * 0.20))
    for split, pool, n5, n7 in (
        ("train", train, args.v5_count - n5_val, args.v7_count - n7_val),
        ("validation", validation, n5_val, n7_val),
    ):
        if n7 > n5:
            raise ValueError(f"The depth-seven {split} split must fit inside depth five.")
        rng.shuffle(pool)
        selected = []
        for row in pool:
            board = tuple(piece for line in row["board"] for piece in line)
            # Normalize to the mover's view so an equivalent rotated board counts once.
            key = board if row["side"] == 1 else tuple(-piece for piece in reversed(board))
            if key in used_boards:
                continue
            used_boards.add(key)
            selected.append(dict(row, id=next_id))
            next_id += 1
            if len(selected) == n5:
                break
        if len(selected) != n5:
            raise ValueError(f"Need {n5} unique {split} boards; found {len(selected)}.")
        plans[5, split] = selected
        plans[7, split] = sample_deeper(selected, n7)
    args.out.mkdir(parents=True, exist_ok=True)
    for (depth, split), rows in plans.items():
        write_rows(args.out / f"plan{depth}.{split}.jsonl", rows)
        print(f"Depth {depth} {split}: {len(rows)} positions from {len({r['game_id'] for r in rows})} games")


def read_results(out: Path, depth: int, repair: bool = False) -> dict[int, float]:
    """Read finished labels, discarding only an interrupted final line."""
    results = {}
    for path in out.glob(f"depth{depth}.worker-*.tsv"):
        with path.open("r+b" if repair else "rb") as source:
            while line := source.readline():
                if not line.endswith(b"\n"):
                    if repair:
                        source.truncate(source.tell() - len(line))
                    break
                position, probability, _ = line.split()
                position_id, target = int(position), float(probability)
                if position_id in results or not 0 <= target <= 1:
                    raise ValueError(f"Duplicate or invalid label in {path}: {position_id}")
                results[position_id] = target
    return results


def run_workers(
    out: Path, depth: int, exe: Path, teacher: Path, todo: list[Row],
    workers: int, total: int,
) -> None:
    """Start independent C++ workers and print the number of flushed labels."""
    todo.sort(key=lambda row: row["ply"])
    children = []
    start = time.monotonic()
    try:
        for index in range(min(workers, len(todo))):
            with tempfile.TemporaryFile() as input_file:
                for row in todo[index::workers]:
                    squares = [piece for line in row["board"] for piece in line]
                    fields = [row["id"], row["side"], *squares]
                    input_file.write((" ".join(map(str, fields)) + "\n").encode("ascii"))
                input_file.seek(0)
                with (out / f"depth{depth}.worker-{index:02d}.tsv").open("ab") as output:
                    child = subprocess.Popen([str(exe.resolve()), str(teacher.resolve()), str(depth)],
                                             stdin=input_file, stdout=output)
                    children.append(child)
        while True:
            statuses = [child.poll() for child in children]
            done = len(read_results(out, depth))
            print(f"Depth {depth}: {done}/{total} ({done / total:.1%}) "
                  f" | this run {time.monotonic() - start:.0f}s", flush=True)
            if any(code not in (None, 0) for code in statuses):
                raise RuntimeError(f"Label worker failed: {statuses}. Completed labels were saved.")
            if all(code == 0 for code in statuses):
                break
            time.sleep(5)
    finally:
        for child in children:
            if child.poll() is None:
                child.terminate()
        for child in children:
            child.wait()


def lock_labels(out: Path) -> BinaryIO:
    """Hold the label directory lock until the returned file is closed."""
    lock = (out / "label.lock").open("a+b")
    lock.seek(0)
    try:
        if os.name == "nt":
            import msvcrt
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError as error:
        lock.close()
        raise RuntimeError(f"Another label command already holds the lock in {out}.") from error
    return lock


def label(args: argparse.Namespace) -> None:
    """Fill the depth's position plan and save train and validation targets."""
    if args.workers < 1:
        raise ValueError("workers must be positive.")
    depth = args.depth
    plans = {split: read_rows(args.out / f"plan{depth}.{split}.jsonl") for split in args.splits}
    rows = [row for group in plans.values() for row in group]
    if not rows or len({row["id"] for row in rows}) != len(rows):
        raise ValueError("Expected nonempty plans with globally unique position IDs.")
    teacher_hash = hashlib.sha256(args.teacher.read_bytes()).hexdigest()
    identity = args.out / "teacher.sha256"
    if identity.exists() and identity.read_text().strip() != teacher_hash:
        raise ValueError("Teacher weights differ from the original run.")
    identity.write_text(teacher_hash + "\n", encoding="ascii")
    results = read_results(args.out, depth, repair=True)
    planned_ids = {row["id"] for row in rows}
    if not results.keys() <= planned_ids:
        raise ValueError("Saved labels do not match the position plan.")
    todo = [row for row in rows if row["id"] not in results]
    if todo:
        run_workers(args.out, depth, args.exe, args.teacher, todo, args.workers, len(rows))
    results = read_results(args.out, depth)
    if results.keys() != planned_ids:
        raise RuntimeError("The saved labels are incomplete. Run the label command again.")
    for split, positions in plans.items():
        write_rows(args.out / f"depth{depth}.{split}.jsonl",
                   [dict(row, target=results[row["id"]]) for row in positions])
    print(f"Depth {depth}: saved {len(results)} complete labels", flush=True)


def merge(args: argparse.Namespace) -> None:
    """Load paired targets and replace selected training labels with depth seven."""
    if not 0 < args.weight < float("inf"):
        raise ValueError("weight must be positive and finite.")
    v5 = read_rows(args.out / "depth5.train.jsonl")
    v7 = {row["id"]: row["target"] for row in read_rows(args.out / "depth7.train.jsonl")}
    if not v7.keys() <= {row["id"] for row in v5}:
        raise ValueError("Depth-seven training boards must be a subset of depth five.")
    mixed = [
        dict(row, target=v7[row["id"]], weight=args.weight) if row["id"] in v7 else row
        for row in v5
    ]
    write_rows(args.out / "mixed.train.jsonl", mixed)
    print(f"Mixed training: {len(v5) - len(v7)} depth-five and {len(v7)} "
          f"depth-seven targets (weight {args.weight:g})")


def main() -> None:
    """Run one stage of the resumable fixed-depth distillation pipeline."""
    parser = argparse.ArgumentParser(description="Prepare, label, and mix value-distillation data.")
    commands = parser.add_subparsers(required=True)
    prepare_parser = commands.add_parser("prepare")
    prepare_parser.add_argument("out", type=Path)
    prepare_parser.add_argument("--train-sources", type=Path, nargs="+", required=True)
    prepare_parser.add_argument("--validation-sources", type=Path, nargs="+", required=True)
    prepare_parser.add_argument("--v5-count", type=int, default=20_000)
    prepare_parser.add_argument("--v7-count", type=int, default=1_000)
    prepare_parser.add_argument("--seed", type=int, default=67701)
    prepare_parser.set_defaults(run=prepare)

    label_parser = commands.add_parser("label")
    label_parser.add_argument("out", type=Path)
    label_parser.add_argument("depth", type=int, choices=(5, 6, 7))
    label_parser.add_argument("--exe", type=Path, default=Path("build/Einstein-value-label.exe"))
    label_parser.add_argument("--teacher", type=Path, default=Path("models/value-selfplay-v1.txt"))
    label_parser.add_argument("--workers", type=int, default=6)
    label_parser.add_argument("--splits", nargs="+", choices=(*SPLITS, "test"), default=SPLITS)
    label_parser.set_defaults(run=label)

    merge_parser = commands.add_parser("merge")
    merge_parser.add_argument("out", type=Path)
    merge_parser.add_argument("--weight", type=float, default=6)
    merge_parser.set_defaults(run=merge)
    args = parser.parse_args()
    if args.run is label:
        with lock_labels(args.out):
            label(args)
    else:
        args.run(args)


if __name__ == "__main__":
    main()
