import re
from pathlib import Path
from typing import Literal

import numpy as np
import torch
from binpack_sparse_loader import NativeBinpackLoader

LINE_PATTERN = re.compile(r'^\s*(.+?)\s+"(0-1|1-0|1/2-1/2)"\s*$')
EVAL_PATTERN = re.compile(r"^\s*eval\s+([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)\s*$",re.IGNORECASE)
OUTCOME_TO_WDL = {
    "1-0": 1.0,
    "1/2-1/2": 0.5,
    "0-1": 0.0,
    -1: 0.0,
    0: 0.5,
    1: 1.0,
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

def _build_sparse_with_both_targets(
    chunks: list[tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]],
    num_features: int,
    dtype: torch.dtype,
    device: torch.device | str,
) -> tuple[torch.Tensor, torch.Tensor, torch.Tensor]:
    """
    Assemble a coalesced sparse COO tensor X of shape (N, num_features) and
    two dense target tensors of shape (N, 1): (y_result, y_eval).
    """
    if not chunks:
        raise ValueError("No positions matched the requested split.")

    row_parts: list[np.ndarray] = []
    col_parts: list[np.ndarray] = []
    result_parts: list[np.ndarray] = []
    eval_parts: list[np.ndarray] = []
    row_offset = 0

    for chunk_rows, chunk_cols, chunk_scores, chunk_outcomes in chunks:
        n_pos = int(len(chunk_outcomes))
        if n_pos == 0:
            continue

        if chunk_cols.size > 0:
            out_of_range = (chunk_cols < 0) | (chunk_cols >= num_features)
            if np.any(out_of_range):
                bad_val = int(chunk_cols[out_of_range][0])
                raise ValueError(f"Feature index {bad_val} out of range [0, {num_features})")
            row_parts.append(chunk_rows + row_offset)
            col_parts.append(chunk_cols)

        result_parts.append(chunk_outcomes.astype(np.float32))
        eval_parts.append(chunk_scores.astype(np.float32))
        row_offset += n_pos

    if row_offset == 0:
        raise ValueError("No valid positions collected.")

    if row_parts:
        all_rows = np.concatenate(row_parts)
        all_cols = np.concatenate(col_parts)
        indices = torch.from_numpy(np.vstack([all_rows, all_cols])).to(dtype=torch.int64)
        values = torch.ones(all_rows.shape[0], dtype=dtype)
    else:
        indices = torch.empty((2, 0), dtype=torch.int64)
        values = torch.empty((0,), dtype=dtype)

    X = (
        torch.sparse_coo_tensor(indices, values, size=(row_offset, num_features), dtype=dtype)
        .coalesce()
        .to(device)
    )
    y_result = (
        torch.from_numpy(np.concatenate(result_parts))
        .to(dtype=dtype, device=device)
        .unsqueeze(1)
    )
    y_eval = (
        torch.from_numpy(np.concatenate(eval_parts))
        .to(dtype=dtype, device=device)
        .unsqueeze(1)
    )
    return X, y_result, y_eval


def load_binpack_train_val_sparse(
    lib_path: str | Path,
    binpack_path: str | Path,
    val_fraction: float = 0.1,
    num_features: int = 768,
    max_active_features: int = 64,
    batch_size: int = 4096,
    num_positions:int = 1e7,
    feature_set: str = "APSAcc",
    seed: int = 42,
    dtype: torch.dtype = torch.float32,
    device: torch.device | str = "cpu",
) -> tuple[
    tuple[torch.Tensor, torch.Tensor, torch.Tensor],
    tuple[torch.Tensor, torch.Tensor, torch.Tensor],
]:
    """
    Stream one binpack file once and deterministically split positions into:
      train: (X_train, y_result_train, y_eval_train)
      val:   (X_val, y_result_val, y_eval_val)
    """
    if not (0.0 < val_fraction < 1.0):
        raise ValueError("val_fraction must be strictly between 0 and 1.")

    rng = np.random.default_rng(seed)
    train_chunks = []
    val_chunks = []
    nbatches = 0
    npostot = 0
    with NativeBinpackLoader(
        lib_path=lib_path,
        file_path=binpack_path,
        max_batch_size=batch_size,
        feature_set=feature_set,
        max_active_features=max_active_features,
        concurrency=2,
        cyclic=False,
    ) as loader:
        while True:
            batch = loader.next_batch()
            if batch is None:
                break
            nbatches+=1
            n = batch["num_positions"]
            npostot+=n
            is_val = rng.random(n) < val_fraction
            is_train = ~is_val

            pos_to_train_row = np.full(n, -1, dtype=np.int64)
            pos_to_val_row = np.full(n, -1, dtype=np.int64)
            pos_to_train_row[is_train] = np.arange(int(is_train.sum()), dtype=np.int64)
            pos_to_val_row[is_val] = np.arange(int(is_val.sum()), dtype=np.int64)

            rows = batch["rows"]
            cols = batch["cols"]


            train_mask = pos_to_train_row[rows] >= 0
            if np.any(train_mask):
                train_chunks.append((
                    pos_to_train_row[rows[train_mask]],
                    cols[train_mask],
                    batch["scores"][is_train],
                    batch["outcomes"][is_train],
                ))

            val_mask = pos_to_val_row[rows] >= 0
            if np.any(val_mask):
                val_chunks.append((
                    pos_to_val_row[rows[val_mask]],
                    cols[val_mask],
                    batch["scores"][is_val],
                    batch["outcomes"][is_val],
                ))
            if nbatches % 100 == 0:
                print("Batch",nbatches,"Number of positions loaded:", npostot )
            if npostot is not None and npostot >= num_positions:
                break

    train_data = _build_sparse_with_both_targets(train_chunks, num_features, dtype, device)
    val_data = _build_sparse_with_both_targets(val_chunks, num_features, dtype, device)
    return train_data, val_data

if __name__ == "__main__":
    dataset_path = Path("preprocessed_games.txt")
    num_features = 768
    hidden_dim = 64
    so = "build/Release/libbinpack_load.so"
    file="data/test80-2024-05-may-2tb7p.min-v2.v6.binpack"
    train, val = load_binpack_train_val_sparse(so,file,val_fraction=0.1, num_features=num_features, num_positions=3e6)
    XT, YR, YE = train
    XV, VR, VE = val
    print(f"Number of positions in training set: {len(YE) + len(VE)}")
    print("YR shape, dtype:", YR.shape, YR.dtype)
    print("YR[:10]:", YR[:10])

    print("YE shape, dtype:", YE.shape, YE.dtype)
    print("YE[:10]:", YE[:10])

    # For sparse XT, check shape/type first before printing values
    print("XT type, shape:", type(XT), getattr(XT, "shape", None))
