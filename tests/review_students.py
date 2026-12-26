"""Compare pre-roll probabilities and regrets on isolated self-play games."""
import argparse
from collections import defaultdict
import csv
from fractions import Fraction
import json
from pathlib import Path
from statistics import mean
import sys

import torch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "training"))
from policy_model import encode_piece_coordinates
from value_model import load_model, probabilities
from value_pool import grid, roots


def exact_children(path: Path, split: str) -> tuple[torch.Tensor, list[list[Fraction]]]:
    """Read complete nonterminal sibling groups and complement the exact root scores."""
    groups = defaultdict(dict)
    unresolved = set()
    with (path / split / "sample.csv").open() as stream:
        for r in csv.DictReader(stream):
            key = int(r["id"]), int(r["ply"])
            if r["lower"] != r["upper"]:
                unresolved.add(key)
            groups[key][r["move"]] = 1 - Fraction(int(r["lower"]), int(r["denom"]))
    features, targets = [], []
    for root in roots(path / "roots.txt"):
        key = root.game, root.ply
        if key not in groups:
            continue
        values = groups.pop(key)
        if root.moves != list(values):
            raise ValueError(f"Missing or terminal sibling at {key}")
        if key not in unresolved:
            for _, board in root.children():
                features.append(encode_piece_coordinates(grid(board), -root.side))
            targets.append(list(values.values()))
        if not groups:
            break
    if groups or not features:
        raise ValueError("Missing proof positions")
    return torch.tensor(features), targets


def regret(predictions: torch.Tensor, groups: list[list[Fraction]]) -> float:
    """Return mean one-ply regret in percentage points, keeping the first minimum."""
    losses = []
    offset = 0
    for values in groups:
        chosen = predictions[offset:offset + len(values)].argmin().item()
        losses.append(values[chosen] - min(values))
        offset += len(values)
    return float(mean(losses)) * 100


def main() -> None:
    """Print one row per checkpoint and a separate probability-averaged teacher row."""
    parser = argparse.ArgumentParser()
    parser.add_argument("path", type=Path)
    parser.add_argument("split", choices=("validation", "test"))
    parser.add_argument("teacher", type=Path)
    parser.add_argument("weights", nargs="+", type=Path)
    args = parser.parse_args()
    torch.set_num_threads(1)
    with (args.path / f"holdout/depth5.{args.split}.jsonl").open() as stream:
        rows = [json.loads(line) for line in stream]
    x = torch.tensor([encode_piece_coordinates(r["board"], r["side"]) for r in rows])
    y = torch.tensor([r["target"] for r in rows])
    stages = torch.tensor([0 if r["ply"] <= 6 else 1 if r["ply"] <= 12 else 2 for r in rows])
    children, groups = exact_children(args.path, args.split)
    targets = torch.tensor([float(value) for group in groups for value in group])
    print("model,natural_mse,early,middle,late,view_range,roots,children,exact_mse,loss_pp")
    for path in [args.teacher, *args.weights]:
        model = load_model(path)
        natural = probabilities(model, x)
        exact = probabilities(model, children)
        spread = (natural.amax(1) - natural.amin(1)).mean().item()
        for ensemble in ([False, True] if path == args.teacher else [False]):
            p = natural.mean(1) if ensemble else natural[:, 0]
            q = exact.mean(1) if ensemble else exact[:, 0]
            squared = (p - y).square()
            results = [squared.mean().item()] + [squared[stages == i].mean().item() for i in range(3)]
            print(path.stem + ("-avg" if ensemble else ""), *(round(v, 7) for v in results),
                  round(0 if ensemble else spread, 6), len(groups), len(children),
                  round((q - targets).square().mean().item(), 7), round(regret(q, groups), 5), sep=",")


if __name__ == "__main__":
    main()
