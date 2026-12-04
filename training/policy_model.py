import torch
from torch import Tensor, nn

from read_sample import ACTION_COUNT

BOARD_SIZE = 5
PIECE_COUNT = 6
LAYERS = (42, 32, 32, ACTION_COUNT)
BOARD_CHANNELS = 2 * PIECE_COUNT
BOARD_FEATURES = BOARD_CHANNELS * BOARD_SIZE * BOARD_SIZE
CNN_CHANNELS = (8, 4)
CNN_LAYERS = (CNN_CHANNELS[-1] * BOARD_SIZE * BOARD_SIZE + PIECE_COUNT, 16, ACTION_COUNT)
PIECE_COORDINATES = 3 * BOARD_CHANNELS


def encode_piece_coordinates(board: list[list[int]], side: int) -> list[float]:
    """Return presence and normalized coordinates for each numbered piece.

    Use the moving side's orientation and put its pieces first. Captured
    pieces contribute three zeros.
    """
    features = [0.0] * PIECE_COORDINATES
    last = BOARD_SIZE - 1
    for row, cells in enumerate(board):
        for col, piece in enumerate(cells):
            if piece == 0:
                continue
            relative_piece = piece * side
            slot = abs(relative_piece) - 1 + (PIECE_COUNT if relative_piece < 0 else 0)
            oriented_row, oriented_col = (last - row, last - col) if side < 0 else (row, col)
            start = 3 * slot
            features[start : start + 3] = [1.0, oriented_row / last, oriented_col / last]
    return features


def encode_position(
    board: list[list[int]], side: int, die: int, *, spatial: bool = False,
) -> list[float]:
    """Return piece coordinates or flattened piece planes followed by dice one-hot.

    Read the signed 5-by-5 board from the moving side's perspective.
    Encode living pieces in own-then-opponent order and append the die one-hot.
    Use the piece planes PolicyCnn expects when spatial is true.
    """
    if not spatial:
        features = encode_piece_coordinates(board, side) + [0.0] * PIECE_COUNT
        features[PIECE_COORDINATES + die - 1] = 1.0
        return features

    features = [0.0] * (BOARD_FEATURES + PIECE_COUNT)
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
            index = (slot * BOARD_SIZE + oriented_row) * BOARD_SIZE + oriented_col
            features[index] = 1.0
    features[BOARD_FEATURES + die - 1] = 1.0
    return features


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


def build_policy(layers: tuple[int, ...] = LAYERS) -> nn.Sequential:
    """Return the ReLU MLP shared by supervised learning and GRPO."""
    if len(layers) != 4:
        raise ValueError("Expected one input, two hidden, and one output size.")
    inputs, first, second, outputs = layers
    return nn.Sequential(
        nn.Linear(inputs, first), nn.ReLU(), nn.Linear(first, second), nn.ReLU(),
        nn.Linear(second, outputs),
    )
