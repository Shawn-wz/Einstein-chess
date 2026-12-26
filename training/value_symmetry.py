"""Symmetries of a pre-roll position in the moving player's orientation."""
import torch
from torch import Tensor


def coordinate_permutations() -> Tensor:
    """Return all eight index permutations of the 36 piece coordinates."""
    base = torch.arange(36).reshape(2, 6, 3)
    permutations = []
    for mask in range(8):
        slots = base.clone()
        for side in range(2):
            if mask & (1 << side):
                slots[side] = base[side].flip(0)
        if mask & 4:
            slots = slots[:, :, [0, 2, 1]]
        permutations.append(slots.flatten())
    return torch.stack(permutations)


PERMUTATIONS = coordinate_permutations()


def augment(features: Tensor, generator: torch.Generator) -> Tensor:
    """Draw one independent equivalent view of each CPU training position."""
    masks = torch.randint(8, (len(features),), generator=generator)
    return features.gather(1, PERMUTATIONS[masks])


def disjoint_training_mask(features: Tensor, validation: Tensor) -> Tensor:
    """Exclude any training position equivalent to a held-out position."""
    # Values are exactly representable quarters. Use one byte per coordinate.
    views = (validation * 4).byte()[:, PERMUTATIONS].reshape(-1, 36)
    blocked = {bytes(row) for row in views.tolist()}
    return torch.tensor([bytes(row) not in blocked for row in (features * 4).byte().tolist()])
