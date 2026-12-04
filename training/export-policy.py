import argparse
from pathlib import Path

import torch

from policy_model import LAYERS

DEFAULT_OUTPUT_DIR = Path(__file__).resolve().parents[1] / "build" / "6.3.4"


def policy_text(checkpoint_path: Path) -> str:
    """Return the v1 C++ policy file as text from a PyTorch checkpoint.

    Read the current ReLU MLP's state dictionary on CPU. Format each layer
    as output-major weight rows followed by a row of biases. Raise ValueError
    if a tensor's shape, type, or values are invalid for the v1 format.
    """
    checkpoint = torch.load(checkpoint_path, map_location="cpu", weights_only=True)
    state = checkpoint["model_state_dict"]
    rows = ["einstein-policy-v1 " + " ".join(map(str, LAYERS))]
    for layer, (inputs, outputs) in enumerate(zip(LAYERS, LAYERS[1:])):
        weights = state[f"{2 * layer}.weight"]
        biases = state[f"{2 * layer}.bias"]
        for tensor, shape in ((weights, (outputs, inputs)), (biases, (outputs,))):
            if (
                tensor.shape != shape
                or tensor.dtype != torch.float32
                or not torch.isfinite(tensor).all()
            ):
                raise ValueError(f"Invalid parameters in linear layer {layer + 1}.")

        # Nine significant decimal digits preserve a float32 round trip.
        for row in weights.tolist():
            rows.append(" ".join(format(value, ".9g") for value in row))
        rows.append(" ".join(format(value, ".9g") for value in biases.tolist()))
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
