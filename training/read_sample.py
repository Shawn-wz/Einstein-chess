import argparse
import json
import math
import sys
from typing import Any

ACTION_COUNT = 6 * 3
SCORE_TOLERANCE = 1e-9


def parse_temperature(value: str | float) -> float:
    """Convert text or a number to a positive finite temperature.

    Return the temperature as a float. Raise ValueError if the input cannot
    be parsed or is outside the allowed range.
    """
    temperature = float(value)
    if not math.isfinite(temperature) or temperature <= 0:
        raise ValueError("Temperature must be finite and positive.")
    return temperature


def read_sample(
    line: str, mode: str = "soft", temperature: str | float = 1.0
) -> dict[str, Any]:
    """Build training targets from one scored JSON line.

    Read the line produced by the C++ sample exporter. Use softmax at the
    given temperature in soft mode or uniform best-action weights in hard
    mode. Both modes give immediate wins priority.

    Return the sample dictionary with best_actions, legal_mask, and
    target_policy added. Raise ValueError when the mode, temperature, JSON,
    or action data fails validation.
    """
    if mode not in ("soft", "hard"):
        raise ValueError("Mode must be 'soft' or 'hard'.")
    temperature = parse_temperature(temperature)
    sample = json.loads(line)
    legal_actions = sample["legal_actions"]
    scores = sample["action_scores"]
    immediate_wins = sample["immediate_win_actions"]
    legal_ids = set(legal_actions)
    if not legal_ids or len(legal_ids) != len(legal_actions) or any(
        type(action) is not int or not 0 <= action < ACTION_COUNT
        for action in legal_actions
    ):
        raise ValueError("Legal actions must be distinct IDs between 0 and 17.")
    if len(scores) != len(legal_actions) or not all(map(math.isfinite, scores)):
        raise ValueError("Each legal action must have one finite score.")
    if not set(immediate_wins) <= legal_ids:
        raise ValueError("Immediate-win actions must be legal.")

    best_score = max(scores)
    score_gaps = [best_score - score for score in scores]
    best_actions = immediate_wins or [
        action for action, gap in zip(legal_actions, score_gaps)
        if gap <= SCORE_TOLERANCE
    ]
    if immediate_wins or mode == "hard":
        weights = [float(action in best_actions) for action in legal_actions]
    else:
        # Subtract the maximum before exponentiating to keep weights at most 1.
        weights = [math.exp(-gap / temperature) for gap in score_gaps]

    total_weight = sum(weights)
    target_policy = [0.0] * ACTION_COUNT
    for action, weight in zip(legal_actions, weights):
        target_policy[action] = weight / total_weight

    sample["best_actions"] = best_actions
    sample["legal_mask"] = [action in legal_ids for action in range(ACTION_COUNT)]
    sample["target_policy"] = target_policy
    return sample


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Read scored JSON Lines from stdin.")
    parser.add_argument("--mode", choices=("soft", "hard"), default="soft")
    parser.add_argument("--temperature", type=parse_temperature, default=1.0)
    args = parser.parse_args()
    for line in sys.stdin:
        print(json.dumps(read_sample(line, mode=args.mode, temperature=args.temperature)))
