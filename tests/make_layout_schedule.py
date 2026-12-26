"""Build a per-seed opening schedule from Botzone strong-group layout frequencies."""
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
    """Write seed,red_layout,blue_layout rows. Botzone mode samples red and blue independently."""
    parser = argparse.ArgumentParser()
    parser.add_argument("clean", type=Path, help="cleaned Botzone games JSONL")
    parser.add_argument("first_seed", type=int)
    parser.add_argument("pairs", type=int)
    parser.add_argument("out", type=Path)
    parser.add_argument("--mode", choices=("botzone", "fixed"), default="botzone")
    parser.add_argument("--layout", default="123456", help="fixed layout for --mode fixed")
    parser.add_argument("--rng-seed", type=int, default=20261226)
    args = parser.parse_args()
    rows = []
    meta = {"mode": args.mode, "first_seed": args.first_seed, "pairs": args.pairs}
    if args.mode == "fixed":
        layout = args.layout
        if len(layout) != 6 or sorted(layout) != list("123456"):
            raise SystemExit("Fixed layout must be a permutation of 1..6")
        rows = [(args.first_seed + i, layout, layout) for i in range(args.pairs)]
        meta["layout"] = layout
    else:
        red, blue = top30_layouts(args.clean)
        if not red or not blue:
            raise SystemExit("No top-30 layouts found")
        red_keys, blue_keys = sorted(red), sorted(blue)
        red_weights = [red[k] for k in red_keys]
        blue_weights = [blue[k] for k in blue_keys]
        rng = random.Random(args.rng_seed)
        for i in range(args.pairs):
            seed = args.first_seed + i
            rows.append((seed, rng.choices(red_keys, weights=red_weights, k=1)[0],
                         rng.choices(blue_keys, weights=blue_weights, k=1)[0]))
        meta["rng_seed"] = args.rng_seed
        meta["top30_appearances"] = {"red": sum(red.values()), "blue": sum(blue.values())}
        meta["red_counts"] = dict(sorted(red.items()))
        meta["blue_counts"] = dict(sorted(blue.items()))
    with args.out.open("w", newline="", encoding="ascii") as stream:
        writer = csv.writer(stream)
        writer.writerow(["seed", "red_layout", "blue_layout"])
        writer.writerows(rows)
    args.out.with_suffix(".json").write_text(json.dumps(meta, indent=2))
    print(f"wrote {len(rows)} rows to {args.out}")
    if args.mode == "botzone":
        print("top30 appearances", meta["top30_appearances"])
        print("red top", red.most_common(5))
        print("blue top", blue.most_common(5))


if __name__ == "__main__":
    main()
