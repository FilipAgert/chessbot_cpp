"""
Position loading for NNUE training.

- load_validation_set(): loads a fixed number of positions ONCE (the first
  `num_positions` of the file) as a sparse X and blended y.
- PositionBatchStream: yields (X, y) minibatches for training. One epoch is
  `num_positions // batch_size` full batches; afterwards the stream restarts
  from the same first training batch. The validation block is skipped, so
  training and validation never overlap.

The file is assumed to be shuffled, so "the first N positions" is an unbiased
validation set. The loader must be deterministic (concurrency=1) so that the
validation block and the epoch restart are reproducible.
"""

from pathlib import Path
from typing import Iterator

import numpy as np
import torch

from binpack_sparse_loader import NativeBinpackLoader
from nnue_loss import output_to_wdl


def blend_targets(outcomes: torch.Tensor, scores: torch.Tensor, alpha: float = 0.0) -> torch.Tensor:
    """
    Blend game-result targets and score-derived WDL targets, both in [0, 1].
    alpha = 0.0 -> pure game result; alpha = 1.0 -> pure score WDL.
    """
    target_a = outcomes.to(torch.float32)
    raw_b = scores.to(device=target_a.device, dtype=torch.float32)
    if target_a.shape != raw_b.shape:
        raw_b = raw_b.reshape(target_a.shape)
    target_b = output_to_wdl(raw_b)
    return torch.lerp(target_a, target_b, weight=alpha)


def _make_sparse(
    rows: np.ndarray,
    cols: np.ndarray,
    num_rows: int,
    num_features: int,
    dtype: torch.dtype,
    device: torch.device | str,
) -> torch.Tensor:
    if cols.size > 0:
        bad = (cols < 0) | (cols >= num_features)
        if np.any(bad):
            raise ValueError(f"Feature index {int(cols[bad][0])} out of range [0, {num_features})")
    indices = torch.from_numpy(np.stack([rows, cols])).to(device=device, dtype=torch.int64)
    values = torch.ones(rows.shape[0], dtype=dtype, device=device)
    return torch.sparse_coo_tensor(
        indices, values, size=(num_rows, num_features), dtype=dtype, device=device
    ).coalesce()


def _make_targets(
    scores: np.ndarray,
    outcomes: np.ndarray,
    alpha: float,
    dtype: torch.dtype,
    device: torch.device | str,
) -> torch.Tensor:
    s = torch.from_numpy(scores.astype(np.float32)).to(device=device, dtype=dtype).unsqueeze(1)
    o = torch.from_numpy(outcomes.astype(np.float32)).to(device=device, dtype=dtype).unsqueeze(1)
    return blend_targets(o, s, alpha)


def _full_batches(loader: NativeBinpackLoader, batch_size: int) -> Iterator[dict]:
    """Yield batches from the loader, discarding any batch smaller than batch_size."""
    while True:
        batch = loader.next_batch()
        if batch is None:
            return
        if batch["num_positions"] == batch_size:
            yield batch


def load_validation_set(
    lib_path: str | Path,
    file_path: str | Path,
    num_positions: int,
    *,
    batch_size: int,
    num_features: int = 768,
    max_active_features: int = 32,
    feature_set: str = "APSAcc",
    target_blending: float = 0.0,
    dtype: torch.dtype = torch.float32,
    device: torch.device | str = "cpu",
) -> tuple[torch.Tensor, torch.Tensor]:
    """
    Load exactly `num_positions` positions from the start of the file.
    Returns (X_val, y_val): sparse (N, num_features) and dense (N, 1).

    batch_size and max_active_features must match the values given to
    PositionBatchStream so the stream skips exactly the same block.
    """
    rows_parts, cols_parts, score_parts, outcome_parts = [], [], [], []
    collected = 0

    with NativeBinpackLoader(
        lib_path=lib_path,
        file_path=file_path,
        max_batch_size=batch_size,
        feature_set=feature_set,
        max_active_features=max_active_features,
        concurrency=1,
        cyclic=False,
    ) as loader:
        for batch in _full_batches(loader, batch_size):
            rows, cols = batch["rows"], batch["cols"]
            scores, outcomes = batch["scores"], batch["outcomes"]
            keep = min(batch["num_positions"], num_positions - collected)
            if keep < batch["num_positions"]:
                mask = rows < keep
                rows, cols = rows[mask], cols[mask]
                scores, outcomes = scores[:keep], outcomes[:keep]

            rows_parts.append(rows + collected)
            cols_parts.append(cols)
            score_parts.append(scores)
            outcome_parts.append(outcomes)
            collected += keep
            if collected >= num_positions:
                break

    if collected < num_positions:
        raise ValueError(f"File only has {collected} positions, {num_positions} requested for validation.")

    X_val = _make_sparse(
        np.concatenate(rows_parts), np.concatenate(cols_parts), collected, num_features, dtype, device
    )
    y_val = _make_targets(
        np.concatenate(score_parts), np.concatenate(outcome_parts), target_blending, dtype, device
    )
    return X_val, y_val


class PositionBatchStream:
    """
    Endless stream of training minibatches with epoch bookkeeping.

        stream = PositionBatchStream(...)
        for epoch in range(1, epochs + 1):
            for X, y in stream:          # exactly steps_per_epoch batches
                ...

    Each next() returns one blended (X, y) minibatch on `device`. After
    `steps_per_epoch` batches the epoch is over; the next call restarts from
    the beginning of the training data (identical to the first batch of epoch 1).
    `epoch` starts at 1 and increments when the next epoch actually begins.
    """

    def __init__(
        self,
        lib_path: str | Path,
        file_path: str | Path,
        *,
        batch_size: int,
        num_positions: int,
        skip_positions: int = 0,
        num_features: int = 768,
        max_active_features: int = 32,
        feature_set: str = "APSAcc",
        target_blending: float = 0.0,
        dtype: torch.dtype = torch.float32,
        device: torch.device | str = "cpu",
    ) -> None:
        if not (0.0 <= target_blending <= 1.0):
            raise ValueError(f"target_blending must be in [0, 1], got {target_blending}")
        self.batch_size = batch_size
        self.steps_per_epoch = num_positions // batch_size
        if self.steps_per_epoch < 1:
            raise ValueError("num_positions must be at least batch_size.")
        self.num_features = num_features
        self.target_blending = target_blending
        self.dtype = dtype
        self.device = device
        self._skip_positions = skip_positions
        self._epoch = 1
        self._step_in_epoch = 0

        self._loader = NativeBinpackLoader(
            lib_path=lib_path,
            file_path=file_path,
            max_batch_size=batch_size,
            feature_set=feature_set,
            max_active_features=max_active_features,
            concurrency=1,
            cyclic=False,
        )
        self._batches = self._start_pass()

    @property
    def epoch(self) -> int:
        return self._epoch

    def _start_pass(self) -> Iterator[dict]:
        """Create a fresh batch iterator positioned just after the validation block."""
        batches = _full_batches(self._loader, self.batch_size)
        skipped = 0
        while skipped < self._skip_positions:
            if next(batches, None) is None:
                raise ValueError("File ended while skipping the validation block.")
            skipped += self.batch_size
        return batches

    def next(self) -> tuple[torch.Tensor, torch.Tensor]:
        if self._step_in_epoch == self.steps_per_epoch:
            self._loader.reset()
            self._batches = self._start_pass()
            self._step_in_epoch = 0
            self._epoch += 1

        batch = next(self._batches, None)
        if batch is None:
            raise RuntimeError(
                f"File ran out of data after {self._step_in_epoch} batches in epoch {self._epoch}, "
                f"but {self.steps_per_epoch} are needed. Lower num_train_positions."
            )
        self._step_in_epoch += 1

        X = _make_sparse(
            batch["rows"], batch["cols"], batch["num_positions"], self.num_features, self.dtype, self.device
        )
        y = _make_targets(batch["scores"], batch["outcomes"], self.target_blending, self.dtype, self.device)
        return X, y

    def __iter__(self) -> Iterator[tuple[torch.Tensor, torch.Tensor]]:
        """Iterate over one epoch's worth of batches."""
        for _ in range(self.steps_per_epoch):
            yield self.next()

    def close(self) -> None:
        self._loader.close()

    def __enter__(self) -> "PositionBatchStream":
        return self

    def __exit__(self, exc_type, exc_val, exc_tb) -> None:
        self.close()
