import argparse
from dataclasses import dataclass
import json
import math
from pathlib import Path
from tempfile import TemporaryDirectory

import torch
from torch import Tensor, nn

from policy_model import BOARD_SIZE, PIECE_COUNT, build_policy, encode_position
from read_sample import ACTION_COUNT

ADVANTAGE_EPSILON = 1e-8
INITIAL_RATIO_TOLERANCE = 1e-3


@dataclass
class RolloutBatch:
    features: Tensor
    legal_masks: Tensor
    group_indices: Tensor
    actions: Tensor
    old_log_probs: Tensor
    advantages: Tensor
    policy_version: str
    single_action_groups: int
    uniform_reward_groups: int


def group_advantages(rewards: Tensor) -> Tensor:
    """Standardize one group's rewards using the population standard deviation.

    Add epsilon to the denominator and return one advantage per reward.
    """
    return (rewards - rewards.mean()) / (rewards.std(correction=0) + ADVANTAGE_EPSILON)


def load_rollouts(path: Path) -> RolloutBatch:
    """Read one frozen-policy batch from a rollout JSONL file.

    Encode each position once and keep all sampled runs, including repeats.
    Set advantages to zero for groups excluded from the policy update.
    Raise ValueError with a line number for invalid records.
    """
    features = []
    masks = []
    group_indices = []
    actions = []
    old_log_probs = []
    advantages = []
    version = ""
    single_action = uniform_reward = 0

    with path.open(encoding="utf-8-sig") as source:
        for line_number, line in enumerate(source, 1):
            try:
                group = json.loads(line)
                group_version = group["policy_version"]
                if not isinstance(group_version, str) or not group_version:
                    raise ValueError("Expected a nonempty policy_version.")
                if version and group_version != version:
                    raise ValueError("All groups must use the same frozen policy version.")
                version = group_version

                side, die, board = group["side"], group["die"], group["board"]
                if (
                    type(side) is not int or side not in (1, -1)
                    or type(die) is not int or not 1 <= die <= PIECE_COUNT
                    or len(board) != BOARD_SIZE
                    or any(
                        len(row) != BOARD_SIZE
                        or any(
                            type(piece) is not int or abs(piece) > PIECE_COUNT
                            for piece in row
                        )
                        for row in board
                    )
                ):
                    raise ValueError("Invalid board, side, or die.")
                legal = group["legal_actions"]
                if (
                    not legal
                    or any(
                        type(action) is not int or not 0 <= action < ACTION_COUNT
                        for action in legal
                    )
                    or len(set(legal)) != len(legal)
                ):
                    raise ValueError("Expected distinct legal action IDs.")

                runs = group["rollouts"]
                if not runs:
                    raise ValueError("Expected at least one rollout per group.")
                rewards = []
                for run in runs:
                    action, reward = run["action"], run["reward"]
                    old_log_prob = run["old_log_prob"]
                    if type(action) is not int or action not in legal:
                        raise ValueError("A sampled action is outside the legal set.")
                    if type(reward) is not int or reward not in (0, 1):
                        raise ValueError("A rollout reward must be 0 or 1.")
                    if (
                        type(old_log_prob) not in (int, float)
                        or not math.isfinite(old_log_prob) or old_log_prob > 0
                    ):
                        raise ValueError("An old log probability must be finite and nonpositive.")
                    actions.append(action)
                    rewards.append(reward)
                    old_log_probs.append(old_log_prob)

                group_indices.extend([len(features)] * len(runs))
                features.append(encode_position(board, side, die))
                masks.append([action in legal for action in range(ACTION_COUNT)])
                if len(legal) == 1:
                    single_action += 1
                    advantages.extend([0.0] * len(runs))
                elif min(rewards) == max(rewards):
                    uniform_reward += 1
                    advantages.extend([0.0] * len(runs))
                else:
                    reward_tensor = torch.tensor(rewards, dtype=torch.float32)
                    advantages.extend(group_advantages(reward_tensor).tolist())
            except (ValueError, KeyError, TypeError, OverflowError) as error:
                raise ValueError(f"{path}:{line_number}: {error}") from error

    if not features:
        raise ValueError(f"No rollout groups in {path}")
    return RolloutBatch(
        torch.tensor(features, dtype=torch.float32),
        torch.tensor(masks, dtype=torch.bool),
        torch.tensor(group_indices, dtype=torch.long),
        torch.tensor(actions, dtype=torch.long),
        torch.tensor(old_log_probs, dtype=torch.float32),
        torch.tensor(advantages, dtype=torch.float32),
        version, single_action, uniform_reward,
    )


def legal_log_probs(model: nn.Module, batch: RolloutBatch) -> Tensor:
    """Return current log probabilities per group, normalized over legal moves."""
    logits = model(batch.features).masked_fill(~batch.legal_masks, -torch.inf)
    return nn.functional.log_softmax(logits, dim=1)


def clipped_policy_loss(
    log_probs: Tensor, old_log_probs: Tensor, advantages: Tensor, clip: float
) -> Tensor:
    """Return the negative mean of the clipped GRPO objective over the supplied runs."""
    ratio = (log_probs - old_log_probs).exp()
    clipped_ratio = ratio.clamp(1.0 - clip, 1.0 + clip)
    return -torch.minimum(ratio * advantages, clipped_ratio * advantages).mean()


def update_policy(
    model: nn.Module, optimizer: torch.optim.Optimizer, batch: RolloutBatch,
    steps: int, clip: float,
) -> tuple[float, list[float]]:
    """Check the checkpoint against the recorded probabilities, then update model and optimizer.

    Return the initial maximum ratio error and one loss per full-batch step.
    Return an empty loss list for a batch without informative groups.
    """
    with torch.no_grad():
        initial = legal_log_probs(model, batch)[batch.group_indices, batch.actions]
        max_ratio_error = (initial - batch.old_log_probs).expm1().abs().max().item()
    if not math.isfinite(max_ratio_error) or max_ratio_error > INITIAL_RATIO_TOLERANCE:
        raise ValueError(
            f"Initial max |ratio - 1| = {max_ratio_error:.6g}. "
            f"Use the checkpoint that generated policy version {batch.policy_version!r}."
        )

    active = batch.advantages != 0
    if not active.any():
        return max_ratio_error, []

    groups, actions = batch.group_indices[active], batch.actions[active]
    old_log_probs, advantages = batch.old_log_probs[active], batch.advantages[active]
    losses = []
    model.train()
    for _ in range(steps):
        optimizer.zero_grad()
        log_probs = legal_log_probs(model, batch)[groups, actions]
        loss = clipped_policy_loss(log_probs, old_log_probs, advantages, clip)
        if not torch.isfinite(loss):
            raise ValueError("GRPO produced a nonfinite loss.")
        loss.backward()
        optimizer.step()
        losses.append(loss.item())
    return max_ratio_error, losses


def main() -> None:
    """Update the sampling checkpoint on one rollout batch and write the new checkpoint."""
    parser = argparse.ArgumentParser(description="Apply GRPO updates to one frozen-policy batch.")
    parser.add_argument("rollouts", type=Path)
    parser.add_argument("checkpoint", type=Path, help="Checkpoint used to generate the rollouts.")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--steps", type=int, default=2)
    parser.add_argument("--learning-rate", type=float, default=1e-4)
    parser.add_argument("--clip", type=float, default=0.2)
    args = parser.parse_args()
    if args.steps < 1:
        parser.error("--steps must be positive.")
    if not math.isfinite(args.learning_rate) or args.learning_rate <= 0:
        parser.error("--learning-rate must be finite and positive.")
    if not 0 < args.clip < 1:
        parser.error("--clip must be between 0 and 1.")

    torch.set_num_threads(1)
    try:
        for source in (args.rollouts, args.checkpoint):
            if args.output.resolve() == source.resolve() or (
                args.output.exists() and source.exists() and args.output.samefile(source)
            ):
                raise ValueError("The output must differ from the rollout and checkpoint inputs.")
        batch = load_rollouts(args.rollouts)
        checkpoint = torch.load(args.checkpoint, map_location="cpu", weights_only=True)
        model = build_policy()
        model.load_state_dict(checkpoint["model_state_dict"])
        optimizer = torch.optim.Adam(model.parameters(), lr=args.learning_rate)
        if "optimizer_state_dict" in checkpoint:
            optimizer.load_state_dict(checkpoint["optimizer_state_dict"])
            for group in optimizer.param_groups:
                group["lr"] = args.learning_rate

        max_ratio_error, losses = update_policy(model, optimizer, batch, args.steps, args.clip)
        if not all(torch.isfinite(parameter).all() for parameter in model.parameters()):
            raise ValueError("GRPO produced nonfinite model parameters.")
        total_groups = len(batch.features)
        active_groups = total_groups - batch.single_action_groups - batch.uniform_reward_groups
        metrics = {
            "total_groups": total_groups,
            "active_groups": active_groups,
            "single_action_groups": batch.single_action_groups,
            "uniform_reward_groups": batch.uniform_reward_groups,
            "active_rollouts": int(batch.advantages.count_nonzero().item()),
            "initial_max_ratio_error": max_ratio_error,
            "step_losses": losses,
        }
        updated_checkpoint = {
            "model_state_dict": model.state_dict(),
            "model_config": checkpoint["model_config"],
            "optimizer_state_dict": optimizer.state_dict(),
            "training_config": {
                "rollouts": str(args.rollouts),
                "checkpoint": str(args.checkpoint),
                "policy_version": batch.policy_version,
                "steps": args.steps,
                "learning_rate": args.learning_rate,
                "clip": args.clip,
            },
            "training_metrics": metrics,
        }
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with TemporaryDirectory(dir=args.output.parent) as directory:
            temporary = Path(directory) / args.output.name
            torch.save(updated_checkpoint, temporary)
            temporary.replace(args.output)
    except (OSError, KeyError, RuntimeError, ValueError) as error:
        parser.error(str(error))

    print(f"Policy version: {batch.policy_version}, initial max |ratio - 1|: {max_ratio_error:.6g}")
    print(f"Updated on {active_groups}/{total_groups} groups ({metrics['active_rollouts']} rollouts)")
    print(
        f"Skipped {batch.single_action_groups} single-action and "
        f"{batch.uniform_reward_groups} uniform-reward groups"
    )
    for step, loss in enumerate(losses, 1):
        print(f"Step {step}: loss={loss:.6f}")
    print(f"Saved checkpoint to {args.output}")


if __name__ == "__main__":
    main()
