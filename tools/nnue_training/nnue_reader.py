from __future__ import annotations

from pathlib import Path
from typing import TextIO
import numpy as np
import torch
import torch.nn as nn

from nnue_model import ClippedReLU, LayerSpec, ModularNNUE


DTYPE_FROM_TAG: dict[str, torch.dtype] = {
    "DOUBLE": torch.float64,
    "FLOAT": torch.float32,
    "INT8": torch.int8,
    "UINT8": torch.uint8,
    "INT16": torch.int16,
    "INT32": torch.int32,
}


def _parse_scalar(token: str, dtype: torch.dtype) -> int | float:
    if dtype in (torch.int8, torch.uint8, torch.int16, torch.int32, torch.int64):
        # Support decimal or float-formatted integer strings safely
        return int(float(token))
    return float(token)


class NetworkReader:
    """Line/token reader matching NetworkWriter's exact text format."""

    def __init__(self, fp: TextIO) -> None:
        self.fp = fp
        self._peeked_line: str | None = None
        self.line_num: int = 0

    def _next_raw_line(self) -> str | None:
        if self._peeked_line is not None:
            line = self._peeked_line
            self._peeked_line = None
            return line

        while True:
            raw = self.fp.readline()
            if raw == "":
                return None
            self.line_num += 1
            stripped = raw.strip()
            if stripped != "":
                return stripped

    def peek_line(self) -> str | None:
        if self._peeked_line is None:
            self._peeked_line = self._next_raw_line()
        return self._peeked_line

    def read_line(self) -> str:
        line = self._next_raw_line()
        if line is None:
            raise EOFError(f"Unexpected end of file at line {self.line_num}")
        return line

    def expect(self, expected_header: str) -> None:
        line = self.read_line()
        if line != expected_header:
            raise ValueError(
                f"Line {self.line_num}: expected header {expected_header!r}, got {line!r}"
            )

    def read_value(self, expected_name: str) -> str:
        line = self.read_line()
        parts = line.split(maxsplit=1)
        if len(parts) != 2 or parts[0] != expected_name:
            raise ValueError(
                f"Line {self.line_num}: expected value {expected_name!r}, got {line!r}"
            )
        return parts[1].strip()

    def read_int(self, expected_name: str) -> int:
        raw_val = self.read_value(expected_name)
        try:
            return int(raw_val)
        except ValueError as exc:
            raise ValueError(
                f"Line {self.line_num}: expected int for {expected_name!r}, got {raw_val!r}"
            ) from exc
    def read_bool(self, expected_name: str) ->bool:
        raw_val = self.read_value(expected_name)
        try:
            return bool(raw_val)
        except ValueError as exc:
            raise ValueError(
                f"Line {self.line_num}: expected bool for {expected_name!r}, got {raw_val!r}"
            ) from exc

    def read_float(self, expected_name: str) -> float:
        raw_val = self.read_value(expected_name)
        try:
            return float(raw_val)
        except ValueError as exc:
            raise ValueError(
                f"Line {self.line_num}: expected float for {expected_name!r}, got {raw_val!r}"
            ) from exc

    def expect_int(self, expected_name: str, expected_value: int) -> int:
        actual = self.read_int(expected_name)
        if actual != expected_value:
            raise ValueError(
                f"Line {self.line_num}: expected {expected_name}={expected_value}, got {actual}"
            )
        return actual

    def expect_bool(self, expected_name: str, expected_value: bool) -> bool:
        actual = self.read_bool(expected_name)
        if actual != expected_value:
            raise ValueError(
                f"Line {self.line_num}: expected {expected_name}={expected_value}, got {actual}"
            )
        return actual
    
    def read_matrix(self, expected_name: str) -> torch.Tensor:
        header_line = self.read_line()
        parts = header_line.split()
        if len(parts) != 4 or parts[0] != expected_name:
            raise ValueError(
                f"Line {self.line_num}: expected matrix header '{expected_name} <rows> <cols> <dtype>', "
                f"got {header_line!r}"
            )

        try:
            rows = int(parts[1])
            cols = int(parts[2])
        except ValueError as exc:
            raise ValueError(
                f"Line {self.line_num}: invalid matrix dimensions in {header_line!r}"
            ) from exc

        type_tag = parts[3]
        if type_tag not in DTYPE_FROM_TAG:
            raise ValueError(
                f"Line {self.line_num}: unsupported matrix type tag {type_tag!r}"
            )
        if rows <= 0 or cols <= 0:
            raise ValueError(
                f"Line {self.line_num}: matrix dimensions must be positive, got {rows}x{cols}"
            )

        dtype = DTYPE_FROM_TAG[type_tag]
        total = rows * cols
        values: list[int | float] = []

        for _ in range(total):
            val_line = self.read_line()
            # Guard against accidentally consuming a header/key line if count is short
            if len(val_line.split()) != 1:
                raise ValueError(
                    f"Line {self.line_num}: expected single scalar in matrix {expected_name!r}, "
                    f"got {val_line!r}"
                )
            try:
                values.append(_parse_scalar(val_line, dtype))
            except ValueError as exc:
                raise ValueError(
                    f"Line {self.line_num}: invalid scalar {val_line!r} for {type_tag}"
                ) from exc

        tensor = torch.tensor(values, dtype=dtype).reshape(rows, cols)
        return tensor


class NNUELoader:
    """Reads an NNUE file produced by NNUEExporter into a ModularNNUE."""

    def load(
        self,
        input_path: Path | str,
        dtype: torch.dtype = torch.float32,
        device: torch.device | str = "cpu",
    ) -> tuple[ModularNNUE, str]:
        path = Path(input_path)
        target_device = torch.device(device)

        with path.open("r", encoding="utf-8") as fp:
            reader = NetworkReader(fp)

            reader.expect("NNUE")
            version = reader.read_int("VERSION")
            if version != 1:
                raise ValueError(f"Unsupported NNUE version: {version}")

            s_out = reader.read_float("IUTOCP")

            # --- Feature Transformer ---
            reader.expect("FEATURE_TRANSFORMER")
            reader.expect("ACCUMULATOR")
            acc_name = reader.read_line()
            white_relative = reader.read_bool("WHITE_RELATIVE")
            ft_in = reader.read_int("INPUT_SIZE")
            ft_out = reader.read_int("OUTPUT_SIZE")

            # Handle duplicate INPUT_SIZE / OUTPUT_SIZE if present in exported file
            nxt = reader.peek_line()
            if nxt is not None and nxt.startswith("INPUT_SIZE "):
                reader.expect_int("INPUT_SIZE", ft_in)
            nxt = reader.peek_line()
            if nxt is not None and nxt.startswith("OUTPUT_SIZE "):
                reader.expect_int("OUTPUT_SIZE", ft_out)

            ft_bias_mat = reader.read_matrix("BIASES")  # shape (ft_out, 1)
            ft_weight_mat = reader.read_matrix("WEIGHTS")  # shape (ft_in, ft_out) in file

            if ft_bias_mat.shape != (ft_out, 1):
                raise ValueError(
                    f"FT BIASES shape mismatch: expected ({ft_out}, 1), got {tuple(ft_bias_mat.shape)}"
                )
            if ft_weight_mat.shape != (ft_in, ft_out):
                raise ValueError(
                    f"FT WEIGHTS shape mismatch: expected ({ft_in}, {ft_out}), got {tuple(ft_weight_mat.shape)}"
                )

            specs: list[LayerSpec] = [
                LayerSpec(kind="dense", in_features=ft_in, out_features=ft_out, bias=True)
            ]
            weight_assignments: list[tuple[int, torch.Tensor, torch.Tensor]] = []

            # nn.Linear.weight has shape (out_features, in_features), so transpose ft_weight_mat
            ft_w = ft_weight_mat.t().to(dtype=dtype, device=target_device)
            ft_b = ft_bias_mat.squeeze(1).to(dtype=dtype, device=target_device)
            weight_assignments.append((0, ft_w, ft_b))

            # --- Network Layers ---
            reader.expect("NETWORK")
            n_layers = reader.read_int("NLAYERS")
            current_dim = ft_out

            for expected_idx in range(1, n_layers + 1):
                reader.expect_int("LAYER", expected_idx)
                kind_header = reader.read_line()

                if kind_header == "TRANSFORM":
                    t_in = reader.read_int("INPUT_SIZE")
                    t_out = reader.read_int("OUTPUT_SIZE")
                    if t_in != current_dim or t_out != current_dim:
                        raise ValueError(
                            f"Layer {expected_idx} TRANSFORM size mismatch: got {t_in}->{t_out}, "
                            f"expected {current_dim}->{current_dim}"
                        )
                    reader.expect("OPERATION")
                    op_name = reader.read_line()
                    if op_name != "ClippedReLU":
                        raise ValueError(f"Unsupported TRANSFORM operation: {op_name!r}")

                    specs.append(
                        LayerSpec(
                            kind="clipped_relu",
                            in_features=t_in,
                            out_features=t_out,
                            clip_min=0.0,
                            clip_max=1.0,
                        )
                    )

                elif kind_header == "DENSE":
                    nin = reader.read_int("INPUT_SIZE")
                    nout = reader.read_int("OUTPUT_SIZE")
                    if nin != current_dim:
                        raise ValueError(
                            f"Layer {expected_idx} DENSE input_size mismatch: got {nin}, expected {current_dim}"
                        )

                    reader.expect("POSTOP")
                    postop = reader.read_line()
                    if postop not in ("ClippedReLU", "Identity"):
                        raise ValueError(f"Unsupported POSTOP: {postop!r}")

                    b_mat = reader.read_matrix("BIASES")  # shape (nout, 1)
                    w_mat = reader.read_matrix("WEIGHTS")  # shape (nout, nin)

                    if b_mat.shape != (nout, 1):
                        raise ValueError(
                            f"Layer {expected_idx} BIASES shape mismatch: expected ({nout}, 1), got {tuple(b_mat.shape)}"
                        )
                    if w_mat.shape != (nout, nin):
                        raise ValueError(
                            f"Layer {expected_idx} WEIGHTS shape mismatch: expected ({nout}, {nin}), got {tuple(w_mat.shape)}"
                        )

                    layer_idx = len(specs)
                    specs.append(
                        LayerSpec(
                            kind="dense",
                            in_features=nin,
                            out_features=nout,
                            bias=True,
                        )
                    )
                    weight_assignments.append((
                        layer_idx,
                        w_mat.to(dtype=dtype, device=target_device),
                        b_mat.squeeze(1).to(dtype=dtype, device=target_device),
                    ))

                    current_dim = nout

                    if postop == "ClippedReLU":
                        specs.append(
                            LayerSpec(
                                kind="clipped_relu",
                                in_features=nout,
                                out_features=nout,
                                clip_min=0.0,
                                clip_max=1.0,
                            )
                        )

                else:
                    raise ValueError(
                        f"Line {reader.line_num}: unexpected layer header {kind_header!r} in layer {expected_idx}"
                    )

            model = ModularNNUE(specs).to(device=target_device)
            if hasattr(model, "s_out"):
                model.s_out = s_out
            else:
                model.s_out = s_out

            with torch.no_grad():
                for mod_idx, w_tensor, b_tensor in weight_assignments:
                    linear_mod = model.layers[mod_idx]
                    assert isinstance(linear_mod, nn.Linear)
                    linear_mod.weight.copy_(w_tensor)
                    if linear_mod.bias is not None:
                        linear_mod.bias.copy_(b_tensor)

            return model, acc_name