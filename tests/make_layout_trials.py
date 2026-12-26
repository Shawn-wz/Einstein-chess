"""Generate paired opening-layout trials against Botzone top-30 layout distributions."""
import argparse
import csv
import json
import random
from collections import Counter
from pathlib import Path


def top30_layouts(path: Path) -> tuple[Counter, Counter]:
    """Count layouts played by top-30 bots in strong games, by color."""
    red, blue = Counter(), Counter()
    with path.open(encoding="utf-8") as source:
        for line in source:
            game = json.loads(line)
            if game.get("bucket") not in ("top_top", "top_mid"):
                continue
            for slot, player in enumerate(game["players"]):
                rank = player.get("snap_rank")
                if rank is None or rank > 30:
                    continue
                color = "red" if slot == 0 else "blue"
                layout = "".join(str(piece) for piece in game["layouts"][color])
                (red if color == "red" else blue)[layout] += 1
    return red, blue


def main() -> None:
    """Write trial,our_side,opp_layout,dice rows (our_side 1=red, -1=blue)."""
    parser = argparse.ArgumentParser()
    parser.add_argument("clean", type=Path, help="cleaned Botzone games JSONL")
    parser.add_argument("first_trial", type=int)
    parser.add_argument("count", type=int)
    parser.add_argument("out", type=Path)
    parser.add_argument("--rng-seed", type=int, default=20261227)
    parser.add_argument("--dice-length", type=int, default=128)
    args = parser.parse_args()
    if args.count <= 0 or args.count % 2 != 0:
        raise SystemExit("Count must be positive and even for balanced colors")
    red, blue = top30_layouts(args.clean)
    if not red or not blue:
        raise SystemExit("No top-30 layouts found")
    keys = {"red": sorted(red), "blue": sorted(blue)}
    weights = {"red": [red[k] for k in keys["red"]], "blue": [blue[k] for k in keys["blue"]]}
    rng = random.Random(args.rng_seed)
    rows = []
    opponent_counts = {"red": Counter(), "blue": Counter()}
    for i in range(args.count):
        trial = args.first_trial + i
        own_color = "red" if i % 2 == 0 else "blue"
        opponent_color = "blue" if own_color == "red" else "red"
        opponent = rng.choices(keys[opponent_color], weights=weights[opponent_color], k=1)[0]
        dice = "".join(str(rng.randint(1, 6)) for _ in range(args.dice_length))
        rows.append((trial, 1 if own_color == "red" else -1, opponent, dice))
        opponent_counts[own_color][opponent] += 1
    with args.out.open("w", newline="", encoding="ascii") as stream:
        writer = csv.writer(stream)
        writer.writerow(["trial", "our_side", "opp_layout", "dice"])
        writer.writerows(rows)
    meta = {
        "mode": "layout_confirmation",
        "first_trial": args.first_trial,
        "count": args.count,
        "rng_seed": args.rng_seed,
        "dice_length": args.dice_length,
        "top30_appearances": {"red": sum(red.values()), "blue": sum(blue.values())},
        "red_counts": dict(sorted(red.items())),
        "blue_counts": dict(sorted(blue.items())),
        "own_side_counts": {"red": sum(1 for r in rows if r[1] == 1),
                            "blue": sum(1 for r in rows if r[1] == -1)},
        "opponent_layouts_by_our_color": {
            "red": dict(sorted(opponent_counts["red"].items())),
            "blue": dict(sorted(opponent_counts["blue"].items())),
        },
    }
    args.out.with_suffix(".json").write_text(json.dumps(meta, indent=2))
    print(f"wrote {len(rows)} trials to {args.out}")
    print("top30 appearances", meta["top30_appearances"])
    print("own sides", meta["own_side_counts"])


if __name__ == "__main__":
    main()
