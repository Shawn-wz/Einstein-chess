"""Measure packaged Botzone entry points on real move requests from cleaned games."""
import argparse
import json
import random
import statistics
import subprocess
import time
from pathlib import Path


def sample_turns(clean: Path, count_per_phase: int, seed: int) -> list[tuple]:
    """Stratify top-tier turns by opening, middle and late phases."""
    games = [json.loads(line) for line in clean.open(encoding="utf-8")]
    top = [game for game in games if game.get("bucket") == "top_top"]
    rng = random.Random(seed)
    picks = []
    for low, high in ((1, 6), (7, 12), (13, 10**9)):
        pool = [(game["mid"], turn["turn"] + 1, turn["color"], turn["dice"], turn["board"])
                for game in top for turn in game["turns"] if low <= turn["turn"] + 1 <= high]
        picks += rng.sample(pool, min(count_per_phase, len(pool)))
    return picks


def run_request(exe: Path, color: int, dice: int, board: list) -> tuple[float, tuple | None]:
    """Invoke one packaged entry point and return wall milliseconds and validated move."""
    payload = json.dumps({"requests": [{"phase": "move", "color": color,
                                       "dice": dice, "board": board}], "responses": []})
    start = time.perf_counter()
    result = subprocess.run([str(exe)], input=payload, text=True, capture_output=True)
    elapsed = (time.perf_counter() - start) * 1000
    if result.returncode != 0:
        return elapsed, None
    try:
        response = json.loads(result.stdout.strip())["response"]
        move = tuple(response[key] for key in ("x0", "y0", "x1", "y1"))
        if not all(isinstance(value, int) and 0 <= value < 5 for value in move):
            return elapsed, None
        return elapsed, move
    except Exception:
        return elapsed, None


def measure(exe: Path, picks: list[tuple]) -> tuple[dict, list]:
    """Time all requests and count invalid responses."""
    times, moves, bad = [], [], 0
    for _, _, color, dice, board in picks:
        elapsed, move = run_request(exe, color, dice, board)
        if move is None:
            bad += 1
        else:
            moves.append(move)
            times.append(elapsed)
    ordered = sorted(times)
    return {
        "requests": len(picks),
        "ok": len(times),
        "bad": bad,
        "median_ms": statistics.median(ordered),
        "mean_ms": statistics.mean(ordered),
        "p95_ms": ordered[int(0.95 * len(ordered)) - 1],
        "max_ms": ordered[-1],
        "min_ms": ordered[0],
    }, moves


def main() -> None:
    """Compare V5 and student packaged Botzone binaries on the same requests."""
    parser = argparse.ArgumentParser()
    parser.add_argument("clean", type=Path)
    parser.add_argument("--v5", type=Path, required=True)
    parser.add_argument("--student", type=Path, required=True)
    parser.add_argument("--per-phase", type=int, default=30)
    parser.add_argument("--seed", type=int, default=20261226)
    parser.add_argument("--out", type=Path, default=None)
    args = parser.parse_args()
    picks = sample_turns(args.clean, args.per_phase, args.seed)
    first = picks[0]
    for exe in (args.v5, args.student):
        payload = json.dumps({"requests": [{"phase": "move", "color": first[2],
                                            "dice": first[3], "board": first[4]}], "responses": []})
        subprocess.run([str(exe)], input=payload, text=True, capture_output=True, check=True)
    v5_stats, v5_moves = measure(args.v5, picks)
    student_stats, student_moves = measure(args.student, picks)
    agreement = sum(a == b for a, b in zip(v5_moves, student_moves))
    print("v5", {k: round(v, 3) if isinstance(v, float) else v for k, v in v5_stats.items()})
    print("student", {k: round(v, 3) if isinstance(v, float) else v for k, v in student_stats.items()})
    print("move agreement", agreement, "/", len(picks))
    if args.out:
        args.out.write_text(json.dumps({
            "requests": len(picks),
            "per_phase": args.per_phase,
            "seed": args.seed,
            "v5": v5_stats,
            "student": student_stats,
            "agreement": agreement,
        }, indent=2))


if __name__ == "__main__":
    main()
