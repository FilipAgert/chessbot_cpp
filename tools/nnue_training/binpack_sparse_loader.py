import ctypes
from pathlib import Path
from typing import Literal
import numpy as np
import torch


class _CustomBatchC(ctypes.Structure):
    _fields_ = [
        ("size", ctypes.c_int),
        ("max_active_features", ctypes.c_int),
        ("scores", ctypes.POINTER(ctypes.c_int)),
        ("outcomes", ctypes.POINTER(ctypes.c_int)),
        ("is_white", ctypes.POINTER(ctypes.c_uint8)),
        ("feature_indices", ctypes.POINTER(ctypes.c_int32)),
        ("num_features", ctypes.POINTER(ctypes.c_int32)),
    ]


class NativeBinpackLoader:
    """Thin ctypes wrapper around the extern \"C\" BinpackLoader shared library."""

    def __init__(
        self,
        lib_path: str | Path,
        file_path: str | Path,
        max_batch_size: int = 4096,
        feature_set: str = "APSAcc",
        max_active_features: int = 64,
        concurrency: int = 2,
        cyclic: bool = False,
    ) -> None:
        self._lib = ctypes.CDLL(str(lib_path))
        self._configure_signatures()

        self._handle = self._lib.binpack_loader_create(
            str(file_path).encode("utf-8"),
            int(max_batch_size),
            feature_set.encode("utf-8"),
            int(max_active_features),
            int(concurrency),
            bool(cyclic),
        )
        if not self._handle:
            raise RuntimeError(f"binpack_loader_create failed for {file_path!r}")

    def _configure_signatures(self) -> None:
        self._lib.binpack_loader_create.argtypes = [
            ctypes.c_char_p,
            ctypes.c_int,
            ctypes.c_char_p,
            ctypes.c_int,
            ctypes.c_int,
            ctypes.c_bool,
        ]
        self._lib.binpack_loader_create.restype = ctypes.c_void_p

        self._lib.binpack_loader_next.argtypes = [ctypes.c_void_p]
        self._lib.binpack_loader_next.restype = ctypes.POINTER(_CustomBatchC)

        self._lib.binpack_loader_reset.argtypes = [ctypes.c_void_p]
        self._lib.binpack_loader_reset.restype = None

        self._lib.binpack_loader_destroy.argtypes = [ctypes.c_void_p]
        self._lib.binpack_loader_destroy.restype = None

        self._lib.custom_batch_destroy.argtypes = [ctypes.POINTER(_CustomBatchC)]
        self._lib.custom_batch_destroy.restype = None

    def next_batch(self) -> dict[str, np.ndarray] | None:
        if not self._handle:
            return None
        ptr = self._lib.binpack_loader_next(self._handle)
        if not ptr:
            return None

        try:
            b = ptr.contents
            n = int(b.size)
            k = int(b.max_active_features)
            if n <= 0 or k <= 0:
                return None

            # Wrap C arrays without copying until we extract valid entries
            feat_2d = np.ctypeslib.as_array(b.feature_indices, shape=(n, k))
            counts = np.ctypeslib.as_array(b.num_features, shape=(n,))
            is_white = np.ctypeslib.as_array(b.is_white, shape=(n,)).copy()
            scores = np.ctypeslib.as_array(b.scores, shape=(n,)).copy()
            outcomes = np.ctypeslib.as_array(b.outcomes, shape=(n,)).copy()
            outcomes = ((outcomes.astype(np.float32) + 1.0) * 0.5)
            # Vectorized mask of valid (row, slot) pairs using num_features
            col_grid = np.arange(k, dtype=np.int32)[None, :]
            valid_mask = col_grid < counts[:, None]
            cols = feat_2d[valid_mask]
            rows = np.broadcast_to(np.arange(n, dtype=np.int32)[:, None], (n, k))[valid_mask]

            # Filter out sentinel padding (-1) if num_features ever exceeds actual valid keys
            keep = cols >= 0
            assert np.all(outcomes >= 0) and np.all(outcomes <= 1)
            return {
                "rows": rows[keep].astype(np.int64, copy=False),
                "cols": cols[keep].astype(np.int64, copy=False),
                "is_white": is_white,
                "scores": scores,
                "outcomes": outcomes,
                "num_positions": n,
            }
        finally:
            self._lib.custom_batch_destroy(ptr)

    def reset(self) -> None:
        if self._handle:
            self._lib.binpack_loader_reset(self._handle)

    def close(self) -> None:
        if self._handle:
            self._lib.binpack_loader_destroy(self._handle)
            self._handle = None

    def __enter__(self) -> "NativeBinpackLoader":
        return self

    def __exit__(self, exc_type, exc_val, exc_tb) -> None:
        self.close()

    def __del__(self) -> None:
        self.close()