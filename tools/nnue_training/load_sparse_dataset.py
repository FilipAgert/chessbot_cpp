import re
from pathlib import Path
import torch
from typing import Literal

LINE_PATTERN = re.compile(r'^\s*(.+?)\s+"(0-1|1-0|1/2-1/2)"\s*$')
EVAL_PATTERN = re.compile(r"^\s*eval\s+([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)\s*$",re.IGNORECASE)
OUTCOME_TO_WDL = {
    "1-0": 1.0,
    "1/2-1/2": 0.5,
    "0-1": 0.0,
}


def load_preprocessed_sparse(
    path: Path,
    num_features: int = 768,
    target: Literal["result", "eval"] = "result",
    acctype: Literal["APSAcc"]="APSAcc",
    dtype: torch.dtype = torch.float32,
    device: torch.device | str = "cpu",
) -> tuple[torch.Tensor, torch.Tensor]:
    """
    Read a preprocessed block file and return:
    - X: coalesced PyTorch sparse COO tensor of shape (N, num_features)
    - y: dense target tensor of shape (N, 1) with either WDL targets ('result')
         or parsed evaluation values ('eval')
    """
    if target not in ("result", "eval"):
        raise ValueError(f"Invalid target {target!r}; expected 'result' or 'eval'.")

    row_indices: list[int] = []
    col_indices: list[int] = []
    result_targets: list[float] = []
    eval_targets: list[float | None] = []

    current_row = -1
    seen_features_in_row: set[int] = set()
    printed = False

    with path.open("r", encoding="utf-8") as f:
        for line_num, raw_line in enumerate(f, start=0):
            line = raw_line.strip()
            if line_num == 0:
                if acctype.upper() not in line.upper():
                    raise RuntimeError("Accumulator not supported by file.")
                continue
            if not line:
                continue

            header_match = LINE_PATTERN.match(line)
            if header_match:
                # Start a new position block
                current_row += 1
                seen_features_in_row.clear()
                outcome = header_match.group(2)
                result_targets.append(OUTCOME_TO_WDL[outcome])
                eval_targets.append(None)
                continue

            if current_row < 0:
                raise ValueError(f"Line before any header at line {line_num}: {raw_line!r}")

            eval_match = EVAL_PATTERN.match(line)
            if eval_match:
                if eval_targets[current_row] is not None:
                    raise ValueError(f"Duplicate eval line for position {current_row} at line {line_num}")
                eval_targets[current_row] = float(eval_match.group(1))
                continue

            try:
                feat_idx = int(line)
            except ValueError as exc:
                raise ValueError(f"Expected feature index, eval, or header at line {line_num}: {raw_line!r}") from exc

            if feat_idx < 0 or feat_idx >= num_features:
                raise ValueError(
                    f"Feature index {feat_idx} at line {line_num} out of range [0, {num_features})"
                )

            if feat_idx not in seen_features_in_row:
                seen_features_in_row.add(feat_idx)
                row_indices.append(current_row)
                col_indices.append(feat_idx)
            else:
                raise RuntimeError("Duplicate features should not exist.")

            if current_row % 10000 == 0 and not printed:
                print(current_row, "Games loaded")
                printed = True
            elif current_row % 10000 != 0:
                printed = False

    num_positions = len(result_targets)
    if num_positions == 0:
        raise ValueError(f"No position blocks found in {path}")

    if target == "result":
        raw_y = result_targets
    else:
        missing_rows = [i for i, v in enumerate(eval_targets) if v is None]
        if missing_rows:
            raise ValueError(
                f"target='eval' requested, but {len(missing_rows)} position(s) have no eval "
                f"(first missing block index: {missing_rows[0]})."
            )
        raw_y = [v for v in eval_targets if v is not None]

    indices = torch.tensor([row_indices, col_indices], dtype=torch.int64)
    values = torch.ones(len(row_indices), dtype=dtype)

    X = torch.sparse_coo_tensor(
        indices,
        values,
        size=(num_positions, num_features),
        dtype=dtype,
    ).coalesce().to(device)

    y = torch.tensor(raw_y, dtype=dtype, device=device).unsqueeze(1)
    return X, y


if __name__ == "__main__":
    dataset_path = Path("preprocessed_games.txt")
    num_features = 768
    hidden_dim = 64

    X, y = load_preprocessed_sparse(dataset_path, num_features=num_features)

    # Example small dense weight matrix + bias tracking gradients
    W = torch.randn(num_features, hidden_dim, dtype=torch.float32, requires_grad=True)
    b = torch.zeros(hidden_dim, dtype=torch.float32, requires_grad=True)
    w_out = torch.randn(hidden_dim, 1, dtype=torch.float32, requires_grad=True)

    # Sparse @ Dense matmul preserves gradients w.r.t. W
    hidden = torch.clamp(torch.matmul(X, W) + b, min=0.0, max=1.0)
    pred = torch.matmul(hidden, w_out)
    loss = torch.nn.functional.mse_loss(pred, y)
    loss.backward()

    print(f"X shape: {X.shape}, nnz: {X._nnz()}")
    print(f"y shape: {y.shape}")
    print(f"loss: {loss.item():.6f}")
    print(f"W.grad norm: {W.grad.norm().item():.6f}")