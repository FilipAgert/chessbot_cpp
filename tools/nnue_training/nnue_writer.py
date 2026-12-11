from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Callable, TextIO
import numpy as np
import torch
import torch.nn as nn

from nnue_model import ClippedReLU, LayerSpec, ModularNNUE
def scalar_type_name(dtype: np.dtype | torch.dtype) -> str:
    if isinstance(dtype, torch.dtype):
        mapping = {
            torch.float64: "DOUBLE",
            torch.float32: "FLOAT",
            torch.int8: "INT8",
            torch.uint8: "UINT8",
            torch.int16: "INT16",
            torch.int32: "INT32",
            torch.int64: "INT64"
        }
        if dtype not in mapping:
            raise ValueError(f"Unsupported torch dtype: {dtype}")
        return mapping[dtype]

    np_dtype = np.dtype(dtype)
    if np_dtype == np.float64:
        return "DOUBLE"
    if np_dtype == np.float32:
        return "FLOAT"
    if np_dtype == np.int8:
        return "INT8"
    if np_dtype == np.uint8:
        return "UINT8"
    if np_dtype == np.int16:
        return "INT16"
    if np_dtype == np.int32:
        return "INT32"
    if np_dtype == np.int64:
        return "INT64"
    raise ValueError(f"Unsupported numpy dtype: {np_dtype}")
class NetworkWriter:
    """Text writer matching C++ NetworkWriter (1 value per line in matrices, no brackets)."""

    def __init__(self, fp: TextIO, float_repr: str = "repr") -> None:
        self.fp = fp
        self.float_repr = float_repr

    def _fmt_float(self, val: float) -> str:
        if self.float_repr == "repr":
            return repr(float(val))
        return format(float(val), self.float_repr)

    def header(self, h: str) -> None:
        self.fp.write(f"{h}\n")

    def value(self, name: str, v: int | float | str) -> None:
        if isinstance(v, float):
            self.fp.write(f"{name} {self._fmt_float(v)}\n")
        else:
            self.fp.write(f"{name} {v}\n")

    def write_matrix(self, name: str, arr: np.ndarray | torch.Tensor) -> None:
        if isinstance(arr, torch.Tensor):
            t = arr.detach().cpu()
            if t.ndim == 1:
                t = t.unsqueeze(1)
            type_tag = scalar_type_name(t.dtype)
            a = t.numpy()
            is_integral = t.dtype in (torch.int8, torch.uint8, torch.int16, torch.int32, torch.int64)
        else:
            a = np.asarray(arr)
            if a.ndim == 1:
                a = a[:, None]
            type_tag = scalar_type_name(a.dtype)
            is_integral = np.issubdtype(a.dtype, np.integer)

        if a.ndim != 2:
            raise ValueError(f"Expected 1D or 2D array for matrix {name!r}, got shape {a.shape}")

        rows, cols = a.shape
        self.fp.write(f"{name} {rows} {cols} {type_tag}\n")

        for r in range(rows):
            for c in range(cols):
                if is_integral:
                    self.fp.write(f"{int(a[r, c])}\n")
                else:
                    self.fp.write(f"{self._fmt_float(float(a[r, c]))}\n")
LayerWriterFn = Callable[[NetworkWriter, nn.Module, LayerSpec | None, bool], None]


class NNUEExporter:
    """Registry-driven exporter that serializes ModularNNUE without hardcoding layer counts."""

    def __init__(self) -> None:
        self._layer_writers: dict[type, LayerWriterFn] = {}
        self.register_layer(nn.Linear, self._write_dense_layer)
        self.register_layer(ClippedReLU, self._write_clipped_relu)

    def register_layer(self, module_type: type, fn: LayerWriterFn) -> None:
        self._layer_writers[module_type] = fn

    def _write_clipped_relu(
        self,
        writer: NetworkWriter,
        module: nn.Module,
        spec: LayerSpec | None,
        is_last_layer: bool,
    ) -> None:
        postop_kind = getattr(self, "_next_postop_kind", "none")
        if postop_kind == "none":
            size = getattr(self, "_current_layer_size", None)
            if size is None:
                raise ValueError("Layer size must be known to serialize standalone ClippedReLU.")
            writer.header("TRANSFORM")
            writer.value("INPUT_SIZE", size)
            writer.value("OUTPUT_SIZE", size)
            writer.header("OPERATION")
        writer.header("ClippedReLU")

    def _write_identity(
        self,
        writer: NetworkWriter,
        module: nn.Module,
        spec: LayerSpec | None,
        is_last_layer: bool,
    ) -> None:
        writer.header("Identity")

    def _write_dense_layer(
        self,
        writer: NetworkWriter,
        module: nn.Module,
        spec: LayerSpec | None,
        is_last_layer: bool,
    ) -> None:
        assert isinstance(module, nn.Linear)
        nin = module.in_features
        nout = module.out_features

        # Inspect next module in parent network to determine PostOp (ClippedReLU vs Identity)
        writer.header("DENSE")
        writer.value("INPUT_SIZE", nin)
        writer.value("OUTPUT_SIZE", nout)
        writer.header("POSTOP")

        # PostOp is written by the caller if a ClippedReLU follows, or Identity otherwise
        postop_kind = getattr(self, "_next_postop_kind", "Identity")
        if postop_kind == "clipped_relu":
            writer.header("ClippedReLU")
        else:
            writer.header("Identity")

        w = module.weight.detach().cpu().numpy()  # shape (nout, nin) in PyTorch nn.Linear
        if module.bias is not None:
            b = module.bias.detach().cpu().numpy()  # shape (nout,)
        else:
            b = np.zeros((nout,), dtype=w.dtype)

        w_scaled = w 
        b_scaled = b 
        writer.write_matrix("BIASES", b_scaled.reshape(nout, 1))
        writer.write_matrix("WEIGHTS", w_scaled.reshape(nout, nin))

    def _write_feature_transformer(
        self,
        writer: NetworkWriter,
        first_linear: nn.Linear,
        acc_name: str = "APSACC",
        white_relative = True,
    ) -> None:
        in_size = first_linear.in_features
        out_size = first_linear.out_features

        writer.header("FEATURE_TRANSFORMER")
        writer.header("ACCUMULATOR")
        writer.header(acc_name)
        writer.value("WHITE_RELATIVE", int(white_relative))
        writer.value("INPUT_SIZE", in_size)
        writer.value("OUTPUT_SIZE", out_size)
        writer.value("INPUT_SIZE", in_size)
        writer.value("OUTPUT_SIZE", out_size)

        # PyTorch nn.Linear.weight has shape (out_features, in_features);
        # C++ FeatureTransformer WeightsMatrix is (input_size, output_size) RowMajor.
        w_ft = first_linear.weight.detach().cpu().numpy().T
        if first_linear.bias is not None:
            b_ft = first_linear.bias.detach().cpu().numpy()
        else:
            b_ft = np.zeros((out_size,), dtype=w_ft.dtype)

        writer.write_matrix("BIASES", b_ft.reshape(out_size, 1))
        writer.write_matrix("WEIGHTS", w_ft.reshape(in_size, out_size))

    def export(self, model: ModularNNUE, validation, output_path: Path | str, acc_name: str = "APSACC") -> None:
        path = Path(output_path)
        self._model_s_out = getattr(model, "s_out", 1.0)

        modules = list(model.layers)
        if not modules or not isinstance(modules[0], nn.Linear):
            raise ValueError("Expected first layer of ModularNNUE to be an nn.Linear feature transformer.")

        # Dense layers after the first linear layer form the C++ Network layers
        remaining = modules[1:]
        # Group each Linear with an optional following ClippedReLU so PostOp matches C++ DenseLayer
        grouped_layers: list[tuple[nn.Module, str]] = []
        i = 0
        while i < len(remaining):
            mod = remaining[i]
            if isinstance(mod, ClippedReLU):
                # Standalone ClippedReLU if not paired with a preceding Linear
                grouped_layers.append((mod, "none"))
                i += 1
            else:
                postop = "Identity"
                if i + 1 < len(remaining) and isinstance(remaining[i + 1], ClippedReLU):
                    postop = "clipped_relu"
                    i += 2
                else:
                    i += 1
                grouped_layers.append((mod, postop))

        with path.open("w", encoding="utf-8") as fp:
            writer = NetworkWriter(fp)
            writer.header("NNUE")
            writer.value("VERSION", 2)
            writer.value("IUTOCP", self._model_s_out)
            if validation:
                writer.value("NVALIDATION", len(validation))
                for i, d in enumerate(validation):
                    writer.value("POSITION",i)
                    writer.value("EVAL", d["eval"][0])
                    feats = d["features"]
                    writer.write_matrix("FEATURES",np.array(feats))


            self._write_feature_transformer(writer, modules[0], acc_name=acc_name)
            self._current_layer_size = getattr(modules[0], "out_features", None)

            writer.header("NETWORK")
            writer.value("NLAYERS", len(grouped_layers))

            for idx, (mod, postop) in enumerate(grouped_layers, start=1):
                writer.value("LAYER", idx)
                mod_type = type(mod)
                if mod_type not in self._layer_writers:
                    raise TypeError(f"No writer registered for layer type {mod_type.__name__}")
                self._next_postop_kind = postop
                is_last = idx == len(grouped_layers)
                self._layer_writers[mod_type](writer, mod, None, is_last)
                self._current_layer_size = getattr(mod,"out_features",None)