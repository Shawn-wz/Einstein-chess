"""Shared pre-roll value network and ensemble inference."""
from pathlib import Path

import torch
from torch import Tensor, nn

from policy_model import PIECE_COORDINATES
from value_symmetry import PERMUTATIONS

LAYERS = (PIECE_COORDINATES, 32, 16, 1)


def build_value_network(layers: tuple[int, ...] = LAYERS) -> nn.Sequential:
    """Return the ReLU MLP that produces one win logit per position."""
    inputs, first, second, outputs = layers
    return nn.Sequential(
        nn.Linear(inputs, first), nn.ReLU(),
        nn.Linear(first, second), nn.ReLU(), nn.Linear(second, outputs),
    )


def load_model(path: Path) -> nn.Sequential:
    """Load a CPU pre-roll checkpoint for inference."""
    state = torch.load(path, map_location="cpu", weights_only=True)
    if state["encoding"] != "pre-roll-moving-side-coordinates":
        raise ValueError(f"Unsupported encoding in {path}")
    model = build_value_network(state["layers"])
    model.load_state_dict(state["model_state_dict"])
    return model.eval()


@torch.inference_mode()
def probabilities(model: nn.Module, x: Tensor) -> Tensor:
    """Return eight win probabilities per board, original orientation first."""
    return torch.cat([model(batch[:, PERMUTATIONS]).squeeze(-1).sigmoid()
                      for batch in x.split(1024)])
