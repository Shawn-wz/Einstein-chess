"""Test pre-roll transformations against independently re-encoded boards."""
from pathlib import Path
import sys
import unittest

import torch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "training"))
from policy_model import encode_piece_coordinates
from value_model import build_value_network, probabilities
from value_pool import orbit, Root
from value_symmetry import PERMUTATIONS, augment, disjoint_training_mask


class ValueSymmetryTest(unittest.TestCase):
    def test_board_equivalence(self) -> None:
        """Compare all eight views with physical transformations for either side."""
        board = [[1, 4, 0, 0, 0], [0, 0, -3, 0, 0], [6, 0, 0, 0, -5],
                 [0, 0, 0, 0, 0], [0, -1, 0, 0, -6]]
        for side in (1, -1):
            x = torch.tensor(encode_piece_coordinates(board, side))
            flat = tuple(p for row in board for p in row)
            canonical = orbit(flat, side)
            self.assertEqual(orbit(tuple(-p for p in reversed(flat)), -side), canonical)
            self.assertNotEqual(orbit(flat, -side), canonical)
            for mask, permutation in enumerate(PERMUTATIONS):
                transformed = [[0] * 5 for _ in range(5)]
                for r, row in enumerate(board):
                    for c, z in enumerate(row):
                        if not z:
                            continue
                        if mask & (1 if side * z > 0 else 2):
                            z = (7 if z > 0 else -7) - z
                        a, b = (c, r) if mask & 4 else (r, c)
                        transformed[a][b] = z
                expected = torch.tensor(encode_piece_coordinates(transformed, side))
                self.assertTrue(torch.equal(expected, x[permutation]))
                self.assertEqual(orbit(tuple(p for row in transformed for p in row), side), canonical)
            views = x[PERMUTATIONS]
            self.assertEqual(len(views.unique(dim=0)), 8)
            train = torch.cat([views, torch.zeros((1, 36))])
            self.assertEqual(disjoint_training_mask(train, x[None]).tolist(), [False] * 8 + [True])
            first = augment(views, torch.Generator().manual_seed(67901))
            second = augment(views, torch.Generator().manual_seed(67901))
            self.assertTrue(torch.equal(first, second))
            self.assertTrue(all(any(torch.equal(y, v) for v in views) for y in first))

    def test_ensemble(self) -> None:
        """Check that averaging probabilities gives one invariant value for every view."""
        torch.manual_seed(68011)
        model = build_value_network()
        views = torch.rand(36)[PERMUTATIONS]
        result = probabilities(model, views)
        expected = model(views).sigmoid().mean()
        torch.testing.assert_close(result.mean(1), expected.expand(8))
        torch.testing.assert_close(result[:, 0], model(views).sigmoid().flatten())

    def test_siblings(self) -> None:
        """Skip terminal moves, handle self-capture and flip the pre-roll perspective."""
        board = (0,) * 18 + (2, 4, -3, 0, 0, 0, 0)
        root = Root(9, 3, 1, 2, "3344", board, ["3334", "3344*"])
        [(move, child)] = list(root.children())
        self.assertEqual(child[18:21], (0, 2, -3))
        row = root.row(move, child, "alternative")
        self.assertEqual((row["game_id"], row["ply"], row["side"]), (9, 4, -1))


if __name__ == "__main__":
    unittest.main()
