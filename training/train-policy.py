import argparse
import math
from pathlib import Path

import torch
from torch import Tensor, nn
from torch.utils.data import DataLoader, TensorDataset

from read_sample import ACTION_COUNT, parse_temperature, read_sample

BOARD_SIZE = 5
PIECE_COUNT = 6
LAYERS = (42, 32, 32, ACTION_COUNT)
BOARD_CHANNELS = 2 * PIECE_COUNT
BOARD_FEATURES = BOARD_CHANNELS * BOARD_SIZE * BOARD_SIZE
CNN_CHANNELS = (8, 4)
CNN_LAYERS = (CNN_CHANNELS[-1] * BOARD_SIZE * BOARD_SIZE + PIECE_COUNT, 16, ACTION_COUNT)
BUILD_DIR = Path(__file__).resolve().parents[1] / "build"
DATA_DIR = BUILD_DIR / "6.3.2-pilot-v2"
DATA_NAME = "einstein-6.3.2-pilot-v2"


class PolicyCnn(nn.Module):
    """Score actions from piece planes and a known die roll."""

    def __init__(self) -> None:
        """Create the padded convolutions and the dice-conditioned policy head."""
        super().__init__()
        self.conv1 = nn.Conv2d(BOARD_CHANNELS, CNN_CHANNELS[0], 3, padding=1)
        self.conv2 = nn.Conv2d(*CNN_CHANNELS, 3, padding=1)
        self.hidden = nn.Linear(CNN_LAYERS[0], CNN_LAYERS[1])
        self.output = nn.Linear(CNN_LAYERS[1], CNN_LAYERS[2])

    def forward(self, features: Tensor) -> Tensor:
        """Return one row of action logits per board and roll in the batch."""
        planes = features[:, :BOARD_FEATURES].reshape(-1, BOARD_CHANNELS, BOARD_SIZE, BOARD_SIZE)
        dice = features[:, BOARD_FEATURES:]
        planes = torch.relu(self.conv1(planes))
        planes = torch.relu(self.conv2(planes))
        combined = torch.cat((planes.flatten(start_dim=1), dice), dim=1)
        return self.output(torch.relu(self.hidden(combined)))


def encode_position(
    board: list[list[int]], side: int, die: int, *, spatial: bool = False,
) -> list[float]:
    """Return piece coordinates or flattened piece planes followed by dice one-hot.

    Read the signed 5-by-5 board from the moving side's perspective.
    Encode living pieces in own-then-opponent order and append the die one-hot.
    """
    board_features = BOARD_FEATURES if spatial else 3 * BOARD_CHANNELS
    features = [0.0] * (board_features + PIECE_COUNT)
    last = BOARD_SIZE - 1
    for row, cells in enumerate(board):
        for col, piece in enumerate(cells):
            if piece == 0:
                continue
            relative_piece = piece * side
            slot = abs(relative_piece) - 1
            if relative_piece < 0:
                slot += PIECE_COUNT
            # Both sides' pieces must use the same board orientation.
            oriented_row, oriented_col = (last - row, last - col) if side < 0 else (row, col)
            if spatial:
                index = (slot * BOARD_SIZE + oriented_row) * BOARD_SIZE + oriented_col
                features[index] = 1.0
            else:
                start = 3 * slot
                features[start : start + 3] = [1.0, oriented_row / last, oriented_col / last]
    features[board_features + die - 1] = 1.0
    return features


def load_data(
    path: Path, shuffle: bool, mode: str, temperature: float, batch_size: int,
    *, generator: torch.Generator | None = None, spatial: bool = False,
) -> DataLoader:
    """Return batches of encoded positions, labels, and evaluation data.

    Read scored JSON Lines from path. Store action masks in the fixed action
    order so positions with different numbers of best moves can share a batch.
    Use generator for shuffling when supplied and piece planes when spatial is true.
    """
    features = []
    labels = []
    masks = []
    best_masks = []
    scores = []
    immediate_wins = []
    with path.open(encoding="utf-8") as file:
        for line in file:
            sample = read_sample(line, mode=mode, temperature=temperature)
            feature = encode_position(
                sample["board"], sample["side"], sample["die"], spatial=spatial,
            )
            features.append(feature)
            labels.append(sample["target_policy"])
            masks.append(sample["legal_mask"])

            best = set(sample["best_actions"])
            best_masks.append([action in best for action in range(ACTION_COUNT)])
            score_by_action = dict(zip(sample["legal_actions"], sample["action_scores"]))
            scores.append([score_by_action.get(action, 0.0) for action in range(ACTION_COUNT)])
            immediate_wins.append(bool(sample["immediate_win_actions"]))

    if not features:
        raise ValueError(f"No training samples in {path}")
    dataset = TensorDataset(
        torch.tensor(features, dtype=torch.float32),
        torch.tensor(labels, dtype=torch.float32),
        torch.tensor(masks, dtype=torch.bool),
        torch.tensor(best_masks, dtype=torch.bool),
        torch.tensor(scores, dtype=torch.float64),
        torch.tensor(immediate_wins, dtype=torch.bool),
    )
    return DataLoader(dataset, batch_size=batch_size, shuffle=shuffle, generator=generator)


def policy_loss(logits: Tensor, labels: Tensor, masks: Tensor, masked: bool) -> Tensor:
    """Return the mean cross-entropy against the target action distributions.

    Normalize over legal actions when masked is true, or over all actions
    otherwise. Each position must have at least one legal action.
    """
    if not masked:
        return nn.functional.cross_entropy(logits, labels)

    legal_logits = logits.masked_fill(~masks, -torch.inf)
    log_probs = nn.functional.log_softmax(legal_logits, dim=1)
    # Avoid multiplying zero target probabilities by negative infinity.
    log_probs = log_probs.masked_fill(~masks, 0.0)
    return -(labels * log_probs).sum(dim=1).mean()


def train(
    train_dataloader: DataLoader,
    model: nn.Module,
    optimizer: torch.optim.Optimizer,
    masked: bool,
) -> float:
    """Update the model for one epoch and return the mean loss per position."""
    model.train()
    total_loss = 0.0
    num_samples = 0
    for features, labels, masks, *_ in train_dataloader:
        optimizer.zero_grad()
        logits = model(features)
        loss = policy_loss(logits, labels, masks, masked)
        loss.backward()
        optimizer.step()
        total_loss += loss.item() * len(features)
        num_samples += len(features)
    return total_loss / num_samples


def val(
    val_dataloader: DataLoader, model: nn.Module, masked: bool
) -> dict[str, int | float]:
    """Return validation losses and move-selection counts without updating weights.

    Pick the highest-scoring legal move for the policy metrics. Also count how
    often the highest raw logit belongs to an illegal move.
    """
    model.eval()
    num_samples = best_hits = competitive_hits = competitive_count = 0
    immediate_hits = immediate_count = raw_illegal = 0
    total_loss = total_gap = 0.0
    with torch.no_grad():
        for features, labels, masks, best_masks, scores, immediate in val_dataloader:
            logits = model(features)
            legal_logits = logits.masked_fill(~masks, -torch.inf)
            chosen = legal_logits.argmax(dim=1, keepdim=True)
            hits = best_masks.gather(1, chosen).squeeze(1)
            competitive = masks.sum(dim=1) > 1
            best_scores = scores.masked_fill(~masks, -torch.inf).max(dim=1).values
            chosen_scores = scores.gather(1, chosen).squeeze(1)

            num_samples += len(features)
            total_loss += policy_loss(logits, labels, masks, masked).item() * len(features)
            total_gap += (best_scores - chosen_scores).sum().item()
            best_hits += hits.sum().item()
            competitive_hits += (hits & competitive).sum().item()
            competitive_count += competitive.sum().item()
            immediate_hits += (hits & immediate).sum().item()
            immediate_count += immediate.sum().item()
            raw_illegal += (~masks.gather(1, logits.argmax(dim=1, keepdim=True))).sum().item()

    return {
        "loss": total_loss / num_samples,
        "score_gap": total_gap / num_samples,
        "samples": num_samples,
        "best_hits": best_hits,
        "competitive_hits": competitive_hits,
        "competitive_count": competitive_count,
        "immediate_hits": immediate_hits,
        "immediate_count": immediate_count,
        "raw_illegal": raw_illegal,
    }


def format_rate(hits: int | float, count: int | float) -> str:
    """Return a percentage with its counts, or n/a for an empty group."""
    return f"{hits / count:.2%} ({hits}/{count})" if count else "n/a (0 samples)"


def main() -> None:
    """Train a policy MLP or CNN, print validation metrics, and save a checkpoint.

    Read separate training and validation JSONL files. Save the final epoch's
    weights, configuration, and metrics to the requested output path.
    """
    parser = argparse.ArgumentParser(description="Train an Einstein chess policy network.")
    parser.add_argument("--train", type=Path, default=DATA_DIR / f"{DATA_NAME}-train.jsonl")
    parser.add_argument(
        "--validation", type=Path, default=DATA_DIR / f"{DATA_NAME}-validation.jsonl"
    )
    parser.add_argument("--mode", choices=("soft", "hard"), default="soft")
    parser.add_argument("--temperature", type=parse_temperature, default=1.0)
    parser.add_argument(
        "--mask-training", action="store_true", help="Normalize loss over legal actions only."
    )
    parser.add_argument("--epochs", type=int, default=50)
    parser.add_argument("--batch-size", type=int, default=32)
    parser.add_argument("--learning-rate", type=float, default=1e-3)
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--data-seed", type=int, help="Seed batch shuffling separately.")
    parser.add_argument("--architecture", choices=("mlp", "cnn"), default="mlp")
    parser.add_argument(
        "--hidden-sizes", type=int, nargs=2,
        metavar=("FIRST", "SECOND"),
    )
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.epochs < 1 or args.batch_size < 1:
        parser.error("--epochs and --batch-size must be positive")
    if not math.isfinite(args.learning_rate) or args.learning_rate <= 0:
        parser.error("--learning-rate must be finite and positive")
    spatial = args.architecture == "cnn"
    if spatial and args.hidden_sizes is not None:
        parser.error("--hidden-sizes applies to the MLP only")
    hidden_sizes = args.hidden_sizes or LAYERS[1:-1]
    if min(hidden_sizes) < 1:
        parser.error("--hidden-sizes must be positive")

    torch.set_num_threads(1)
    torch.manual_seed(args.seed)
    shuffle_generator = None
    if args.data_seed is not None:
        shuffle_generator = torch.Generator().manual_seed(args.data_seed)
    train_dataloader = load_data(
        args.train, True, args.mode, args.temperature, args.batch_size,
        generator=shuffle_generator, spatial=spatial,
    )
    val_dataloader = load_data(
        args.validation, False, args.mode, args.temperature, args.batch_size, spatial=spatial,
    )
    if spatial:
        model = PolicyCnn()
        model_config = {
            "layers": list(CNN_LAYERS),
            "conv_channels": [BOARD_CHANNELS, *CNN_CHANNELS],
            "activation": "relu",
            "encoding": "moving-side-piece-planes",
        }
    else:
        layers = (LAYERS[0], *hidden_sizes, LAYERS[-1])
        inputs, first, second, outputs = layers
        model = nn.Sequential(
            nn.Linear(inputs, first), nn.ReLU(), nn.Linear(first, second), nn.ReLU(),
            nn.Linear(second, outputs),
        )
        model_config = {
            "layers": list(layers),
            "activation": "relu",
            "encoding": "moving-side-piece-coordinates",
        }
    optimizer = torch.optim.Adam(model.parameters(), lr=args.learning_rate)

    mask_name = "masked" if args.mask_training else "unmasked"
    print(f"mode={args.mode} loss={mask_name} seed={args.seed}")
    if spatial:
        print(f"architecture=cnn parameters={sum(p.numel() for p in model.parameters())}")
    for epoch in range(1, args.epochs + 1):
        train_loss = train(train_dataloader, model, optimizer, args.mask_training)
        if epoch in (1, args.epochs) or epoch % 10 == 0:
            metrics = val(val_dataloader, model, args.mask_training)
            print(f"epoch {epoch:3d}  train_loss={train_loss:.6f}  val_loss={metrics['loss']:.6f}")

    print(f"Best-action hit rate: {format_rate(metrics['best_hits'], metrics['samples'])}")
    print(
        "Best-action hit rate (multiple legal moves): "
        + format_rate(metrics["competitive_hits"], metrics["competitive_count"])
    )
    print(f"Mean search score gap: {metrics['score_gap']:.6f}")
    print(f"Immediate-win hit rate: {format_rate(metrics['immediate_hits'], metrics['immediate_count'])}")
    print(f"Raw illegal top-1 rate: {format_rate(metrics['raw_illegal'], metrics['samples'])}")

    if spatial:
        default_output = BUILD_DIR / "6.3.6" / "cnn" / f"policy-cnn-{args.mode}-{mask_name}.pt"
    else:
        default_output = BUILD_DIR / "6.3.3" / f"policy-{args.mode}-{mask_name}.pt"
    output = args.output or default_output
    output.parent.mkdir(parents=True, exist_ok=True)
    torch.save(
        {
            "model_state_dict": model.state_dict(),
            "model_config": model_config,
            "training_config": {
                "train": str(args.train),
                "validation": str(args.validation),
                "mode": args.mode,
                "temperature": args.temperature,
                "mask_training": args.mask_training,
                "epochs": args.epochs,
                "batch_size": args.batch_size,
                "learning_rate": args.learning_rate,
                "seed": args.seed,
                "data_seed": args.data_seed,
            },
            "training_loss": train_loss,
            "validation_metrics": metrics,
        },
        output,
    )
    print(f"Saved checkpoint to {output}")


if __name__ == "__main__":
    main()
