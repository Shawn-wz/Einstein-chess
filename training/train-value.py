import argparse
import json
from copy import deepcopy
from pathlib import Path

import torch
from torch import Tensor, nn
from torch.utils.data import DataLoader, TensorDataset

from policy_model import PIECE_COORDINATES, encode_piece_coordinates
from value_model import LAYERS, build_value_network
from value_symmetry import augment, disjoint_training_mask


def read_dataset(path: Path, soft: bool) -> tuple[Tensor, Tensor, Tensor, set[int]]:
    """Read pre-roll features, targets, weights, and game IDs.

    Use search targets for soft data and the final winner for self-play data.
    """
    features: list[list[float]] = []
    labels: list[float] = []
    weights: list[float] = []
    game_ids: set[int] = set()
    winners: dict[int, int] = {}
    with path.open(encoding="utf-8") as source:
        for line in source:
            sample = json.loads(line)
            side, game_id = sample["side"], sample["game_id"]
            if side not in (1, -1):
                raise ValueError(f"{path}: invalid side in game {game_id}.")
            if soft:
                label, weight = float(sample["target"]), float(sample.get("weight", 1.0))
                if not (0 <= label <= 1 and 0 < weight < float("inf")):
                    raise ValueError(f"{path}: invalid search target or weight in game {game_id}.")
            else:
                winner = sample["winner"]
                if winner not in (1, -1) or winners.setdefault(game_id, winner) != winner:
                    raise ValueError(f"{path}: invalid or inconsistent winner in game {game_id}.")
                label, weight = float(side == winner), 1.0
            features.append(encode_piece_coordinates(sample["board"], side))
            labels.append(label)
            weights.append(weight)
            game_ids.add(game_id)
    if not features:
        raise ValueError(f"{path}: expected at least one position.")
    return (torch.tensor(features, dtype=torch.float32), torch.tensor(labels, dtype=torch.float32),
            torch.tensor(weights, dtype=torch.float32), game_ids)


def save_model(model: nn.Sequential, prefix: Path, layers: tuple[int, ...] = LAYERS) -> None:
    """Write a PyTorch checkpoint and matching C++ text weights."""
    prefix.parent.mkdir(parents=True, exist_ok=True)
    torch.save(
        {"layers": layers, "encoding": "pre-roll-moving-side-coordinates",
         "model_state_dict": model.state_dict()},
        prefix.with_suffix(".pt"),
    )
    with prefix.with_suffix(".txt").open("w", encoding="utf-8") as output:
        output.write("einstein-value-v1\n")
        output.write(" ".join(map(str, layers)) + "\n")
        for layer in model:
            if isinstance(layer, nn.Linear):
                for values in (layer.weight, layer.bias):
                    flat = values.detach().flatten().tolist()
                    output.write(" ".join(f"{value:.9g}" for value in flat) + "\n")


def train(args: argparse.Namespace) -> None:
    """Train on whole-game splits and save the lowest-validation-loss model."""
    torch.set_num_threads(1)
    torch.manual_seed(args.seed)
    train_features, train_labels, train_weights, train_games = read_dataset(args.train, args.soft_labels)
    val_features, val_labels, _, val_games = read_dataset(args.validation, args.soft_labels)
    if train_games & val_games:
        raise ValueError("Training and validation must have disjoint game IDs.")
    if args.symmetry or args.filter_orbits:
        keep = disjoint_training_mask(train_features, val_features)
        print(f"Excluded {int((~keep).sum())} training positions equivalent to validation")
        if not keep.any():
            raise ValueError("No training positions remain after symmetry filtering.")
        train_features, train_labels, train_weights = train_features[keep], train_labels[keep], train_weights[keep]
    print(f"Training: {len(train_labels)} positions from {len(train_games)} games")
    print(f"Validation: {len(val_labels)} positions from {len(val_games)} games")
    constant_brier = (val_labels - train_labels.mean()).square().mean().item()
    if args.soft_labels:
        print(f"Validation MSE for the mean training target: {constant_brier:.7f}")
    else:
        print(f"Validation Brier score for the training win rate: {constant_brier:.5f}")

    # Keep batch order independent of network width and augmentation draws.
    order = None if args.data_seed is None else torch.Generator().manual_seed(args.data_seed)
    views = torch.Generator().manual_seed(args.seed + 1)
    dataset = TensorDataset(train_features, train_labels, train_weights)
    batches = DataLoader(dataset, batch_size=args.batch_size, shuffle=True, generator=order)
    layers = (PIECE_COORDINATES, args.hidden[0], args.hidden[1], 1)
    model = build_value_network(layers)
    if args.init:
        checkpoint = torch.load(args.init, map_location="cpu", weights_only=True)
        model.load_state_dict(checkpoint["model_state_dict"])
    if args.freeze_first:
        model[0].requires_grad_(False)
    parameters = [parameter for parameter in model.parameters() if parameter.requires_grad]
    print(f"Trainable parameters: {sum(parameter.numel() for parameter in parameters)}")
    optimizer = torch.optim.Adam(parameters, lr=args.learning_rate)
    criterion = nn.BCEWithLogitsLoss()
    best_loss = float("inf")
    best_model = deepcopy(model)
    best_epoch = 0
    if args.soft_labels and args.init:
        with torch.no_grad():
            best_loss = (model(val_features).squeeze(-1).sigmoid() - val_labels).square().mean().item()
        print(f"Epoch   0: validation MSE {best_loss:.7f} (initial checkpoint)")
    for epoch in range(1, args.epochs + 1):
        model.train()
        # Fixed update budgets use full batches with replacement across dataset sizes.
        if args.steps_per_epoch:
            indices = torch.randint(len(dataset), (args.steps_per_epoch, args.batch_size), generator=order)
            batches = (dataset[batch] for batch in indices)
        for features, labels, weights in batches:
            if args.symmetry:
                features = augment(features, views)
            logits = model(features).squeeze(-1)
            if args.soft_labels:
                loss = (weights * (logits.sigmoid() - labels).square()).sum() / weights.sum()
            else:
                loss = criterion(logits, labels)
            optimizer.zero_grad()
            loss.backward()
            optimizer.step()

        model.eval()
        with torch.no_grad():
            logits = model(val_features).squeeze(-1)
            brier = (logits.sigmoid() - val_labels).square().mean().item()
            val_loss = brier if args.soft_labels else criterion(logits, val_labels).item()
        if val_loss < best_loss:
            best_loss = val_loss
            best_epoch = epoch
            best_model.load_state_dict(model.state_dict())
        if args.soft_labels:
            print(f"Epoch {epoch:3}: validation MSE {val_loss:.7f}")
        elif epoch == 1 or epoch % 5 == 0 or epoch == args.epochs:
            print(f"Epoch {epoch:3}: validation loss {val_loss:.5f}, Brier {brier:.5f}")
        if args.patience and epoch - best_epoch >= args.patience:
            print(f"Early stopping at epoch {epoch}")
            break

    save_model(best_model, args.output, layers)
    print(f"Saved epoch {best_epoch}, validation loss {best_loss:.7f}")


def main() -> None:
    """Parse the dataset paths and training settings from the command line."""
    parser = argparse.ArgumentParser(description="Train a pre-roll Einstein chess value MLP.")
    parser.add_argument("train", type=Path)
    parser.add_argument("validation", type=Path)
    parser.add_argument("output", type=Path, help="Filename prefix for .pt and .txt")
    parser.add_argument("--epochs", type=int, default=45)
    parser.add_argument("--steps-per-epoch", type=int, help="Fixed batches with replacement per validation")
    parser.add_argument("--batch-size", type=int, default=256)
    parser.add_argument("--learning-rate", type=float, default=1e-3)
    parser.add_argument("--seed", type=int, default=66103)
    parser.add_argument("--data-seed", type=int, help="Fix batch order independently of initialization")
    parser.add_argument("--symmetry", action="store_true", help="Random pre-roll views and orbit filtering")
    parser.add_argument("--filter-orbits", action="store_true", help="Remove validation equivalents even without augmentation")
    parser.add_argument("--soft-labels", action="store_true", help="Fit search probabilities with MSE")
    parser.add_argument("--init", type=Path, help="Start from a saved value checkpoint")
    parser.add_argument("--hidden", type=int, nargs=2, default=list(LAYERS[1:-1]),
                        metavar=("FIRST", "SECOND"), help="Widths of the two hidden layers")
    parser.add_argument("--freeze-first", action="store_true", help="Keep the first linear layer fixed")
    parser.add_argument("--patience", type=int, default=0, help="Stop after this many epochs without improvement")
    args = parser.parse_args()
    if args.steps_per_epoch is not None and args.steps_per_epoch < 1:
        parser.error("Steps per epoch must be positive.")
    if args.epochs <= 0 or args.batch_size <= 0 or not 0 < args.learning_rate <= 1 or args.patience < 0:
        parser.error("Expected positive epochs, batch size and learning rate, and nonnegative patience.")
    if min(args.hidden) < 1:
        parser.error("Hidden layer widths must be positive.")
    if args.freeze_first and not args.init:
        parser.error("--freeze-first requires --init.")
    train(args)


if __name__ == "__main__":
    main()
