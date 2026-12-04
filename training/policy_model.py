from torch import nn

from read_sample import ACTION_COUNT

BOARD_SIZE = 5
PIECE_COUNT = 6
LAYERS = (42, 32, 32, ACTION_COUNT)


def encode_position(board: list[list[int]], side: int, die: int) -> list[float]:
    """Return 42 features for a board and a known die roll.

    Read the signed 5-by-5 board from the moving side's perspective.
    Encode living pieces in own-then-opponent order and append the die one-hot.
    """
    features = [0.0] * LAYERS[0]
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
            start = 3 * slot
            features[start : start + 3] = [1.0, oriented_row / last, oriented_col / last]
    features[6 * PIECE_COUNT + die - 1] = 1.0
    return features


def build_policy() -> nn.Sequential:
    """Return the ReLU MLP shared by supervised learning and GRPO."""
    inputs, first, second, outputs = LAYERS
    return nn.Sequential(
        nn.Linear(inputs, first), nn.ReLU(), nn.Linear(first, second), nn.ReLU(),
        nn.Linear(second, outputs),
    )
