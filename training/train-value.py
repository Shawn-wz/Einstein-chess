import argparse
import json
from copy import deepcopy
from pathlib import Path

import torch
from torch import Tensor, nn
from torch.utils.data import DataLoader, TensorDataset

from policy_model import PIECE_COORDINATES, encode_piece_coordinates

LAYERS = (PIECE_COORDINATES, 32, 16, 1)


def read_dataset(path: Path) -> tuple[Tensor, Tensor, set[int]]:
    """Read pre-roll samples and return features, win labels, and game IDs.

    The label is 1 if the next player eventually wins, and 0 otherwise.
    Raise ValueError for an empty file or inconsistent results within a game.
    """
    features: list[list[float]] = []
    labels: list[float] = []
    winners: dict[int, int] = {}
    with path.open(encoding="utf-8") as source:
        for line in source:
            sample = json.loads(line)
            side, winner = sample["side"], sample["winner"]
            game_id = sample["game_id"]
            if side not in (1, -1) or winner not in (1, -1):
                raise ValueError(f"{path}: invalid side or winner in game {game_id}.")
            if winners.setdefault(game_id, winner) != winner:
                raise ValueError(f"{path}: inconsistent winners in game {game_id}.")
            features.append(encode_piece_coordinates(sample["board"], side))
            labels.append(float(side == winner))
    if not features:
        raise ValueError(f"{path}: expected at least one position.")
    return torch.tensor(features, dtype=torch.float32), torch.tensor(labels), set(winners)


def build_value_network() -> nn.Sequential:
    """Return the ReLU MLP that produces one win logit per position."""
    inputs, first, second, outputs = LAYERS
    return nn.Sequential(
        nn.Linear(inputs, first), nn.ReLU(),
        nn.Linear(first, second), nn.ReLU(), nn.Linear(second, outputs),
    )


def save_model(model: nn.Sequential, prefix: Path) -> None:
    """Write a PyTorch checkpoint and matching C++ text weights."""
    prefix.parent.mkdir(parents=True, exist_ok=True)
    torch.save(
        {"layers": LAYERS, "encoding": "pre-roll-moving-side-coordinates",
         "model_state_dict": model.state_dict()},
        prefix.with_suffix(".pt"),
    )
    with prefix.with_suffix(".txt").open("w", encoding="utf-8") as output:
        output.write("einstein-value-v1\n")
        output.write(" ".join(map(str, LAYERS)) + "\n")
        for layer in model:
            if isinstance(layer, nn.Linear):
                for values in (layer.weight, layer.bias):
                    flat = values.detach().flatten().tolist()
                    output.write(" ".join(f"{value:.9g}" for value in flat) + "\n")


def train(args: argparse.Namespace) -> None:
    """Train on whole-game splits and save the lowest-validation-loss model."""
    torch.set_num_threads(1)
    torch.manual_seed(args.seed)
    train_features, train_labels, train_games = read_dataset(args.train)
    val_features, val_labels, val_games = read_dataset(args.validation)
    if train_games & val_games:
        raise ValueError("Training and validation must have disjoint game IDs.")
    print(f"Training: {len(train_labels)} positions from {len(train_games)} games")
    print(f"Validation: {len(val_labels)} positions from {len(val_games)} games")
    constant_brier = (val_labels - train_labels.mean()).square().mean().item()
    print(f"Validation Brier score for the training win rate: {constant_brier:.5f}")

    batches = DataLoader(
        TensorDataset(train_features, train_labels), batch_size=args.batch_size, shuffle=True
    )
    model = build_value_network()
    optimizer = torch.optim.Adam(model.parameters(), lr=args.learning_rate)
    criterion = nn.BCEWithLogitsLoss()
    best_loss = float("inf")
    best_model = deepcopy(model)
    best_epoch = 0
    for epoch in range(1, args.epochs + 1):
        model.train()
        for features, labels in batches:
            loss = criterion(model(features).squeeze(-1), labels)
            optimizer.zero_grad()
            loss.backward()
            optimizer.step()

        model.eval()
        with torch.no_grad():
            logits = model(val_features).squeeze(-1)
            val_loss = criterion(logits, val_labels).item()
            brier = (logits.sigmoid() - val_labels).square().mean().item()
        if val_loss < best_loss:
            best_loss = val_loss
            best_epoch = epoch
            best_model.load_state_dict(model.state_dict())
        if epoch == 1 or epoch % 5 == 0 or epoch == args.epochs:
            print(f"Epoch {epoch:3}: validation loss {val_loss:.5f}, Brier {brier:.5f}")

    save_model(best_model, args.output)
    print(f"Saved epoch {best_epoch}, validation loss {best_loss:.5f}")


def main() -> None:
    """Parse the dataset paths and training settings from the command line."""
    parser = argparse.ArgumentParser(description="Train a pre-roll Einstein chess value MLP.")
    parser.add_argument("train", type=Path)
    parser.add_argument("validation", type=Path)
    parser.add_argument("output", type=Path, help="Filename prefix for .pt and .txt")
    parser.add_argument("--epochs", type=int, default=45)
    parser.add_argument("--batch-size", type=int, default=256)
    parser.add_argument("--learning-rate", type=float, default=1e-3)
    parser.add_argument("--seed", type=int, default=66103)
    args = parser.parse_args()
    if args.epochs <= 0 or args.batch_size <= 0 or not 0 < args.learning_rate <= 1:
        parser.error("Expected positive epochs, batch size, and learning rate (at most 1).")
    train(args)


if __name__ == "__main__":
    main()
