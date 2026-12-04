import argparse
from pathlib import Path

import torch

INPUTS = 42
ACTIONS = 18
DEFAULT_OUTPUT_DIR = Path(__file__).resolve().parents[1] / "build" / "6.3.4"


def append_layer(
    rows: list[str], weights: torch.Tensor, biases: torch.Tensor, shape: tuple[int, ...],
    name: str,
) -> None:
    """Append one row per output unit and one bias row to the text policy.

    Require float32 tensors of the given weight shape and finite values.
    Flatten convolution weights in input-channel, kernel-row, kernel-column order.
    """
    for tensor, expected_shape in ((weights, shape), (biases, (shape[0],))):
        if (
            tensor.shape != expected_shape
            or tensor.dtype != torch.float32
            or not torch.isfinite(tensor).all()
        ):
            raise ValueError(f"Invalid parameters in {name}.")

    # Nine significant decimal digits preserve a float32 round trip.
    for row in weights.flatten(start_dim=1).tolist():
        rows.append(" ".join(format(value, ".9g") for value in row))
    rows.append(" ".join(format(value, ".9g") for value in biases.tolist()))


def policy_text(checkpoint_path: Path) -> str:
    """Return a C++ text policy from a PyTorch checkpoint on disk.

    Load the state dictionary on CPU and validate it against the MLP or CNN format.
    """
    checkpoint = torch.load(checkpoint_path, map_location="cpu", weights_only=True)
    state = checkpoint["model_state_dict"]
    config = checkpoint.get("model_config")
    if config is not None and config["encoding"] == "moving-side-piece-planes":
        # This file version uses the fixed small CNN and zero-padded 3x3 kernels.
        if (
            list(config["conv_channels"]) != [12, 8, 4]
            or list(config["layers"]) != [106, 16, ACTIONS]
            or config["activation"] != "relu"
        ):
            raise ValueError("The model configuration does not match the CNN policy format.")
        rows = ["einstein-policy-cnn-v1"]
        for name, shape in (
            ("conv1", (8, 12, 3, 3)), ("conv2", (4, 8, 3, 3)),
            ("hidden", (16, 106)), ("output", (ACTIONS, 16)),
        ):
            append_layer(rows, state[f"{name}.weight"], state[f"{name}.bias"], shape, name)
        return "\n".join(rows) + "\n"

    layer_sizes = [INPUTS]
    rows = []
    for layer in range(3):
        weights = state[f"{2 * layer}.weight"]
        biases = state[f"{2 * layer}.bias"]
        inputs = layer_sizes[-1]
        if weights.ndim != 2 or weights.shape[1] != inputs or weights.shape[0] < 1:
            raise ValueError(f"Invalid weight shape in linear layer {layer + 1}.")
        outputs = weights.shape[0]
        layer_sizes.append(outputs)
        append_layer(rows, weights, biases, (outputs, inputs), f"linear layer {layer + 1}")
    if layer_sizes[-1] != ACTIONS:
        raise ValueError(f"A v1 policy must have {ACTIONS} action outputs.")
    if config is not None and (
        list(config["layers"]) != layer_sizes
        or config["activation"] != "relu"
        or config["encoding"] != "moving-side-piece-coordinates"
    ):
        raise ValueError("The model configuration does not match the v1 ReLU policy format.")
    rows.insert(0, "einstein-policy-v1 " + " ".join(map(str, layer_sizes)))
    return "\n".join(rows) + "\n"


def main() -> None:
    """Export a .pt checkpoint to a standalone text policy for the match tool."""
    parser = argparse.ArgumentParser(description="Export policy weights for C++ matches.")
    parser.add_argument("checkpoint", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    output = args.output or DEFAULT_OUTPUT_DIR / f"{args.checkpoint.stem}.txt"
    if output.resolve() == args.checkpoint.resolve():
        parser.error("The output must differ from the checkpoint path.")
    try:
        contents = policy_text(args.checkpoint)
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(contents, encoding="ascii")
    except (OSError, KeyError, ValueError) as error:
        parser.error(str(error))
    print(f"Exported policy weights to {output}")


if __name__ == "__main__":
    main()
