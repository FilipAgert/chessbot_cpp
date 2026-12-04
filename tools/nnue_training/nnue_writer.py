from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Callable, TextIO
import numpy as np
import torch
import torch.nn as nn

from nnue_model import ClippedReLU, LayerSpec, ModularNNUE


class NetworkWriter:
    """Text writer matching C++ NetworkWriter conventions."""

    def __init__(self, fp: TextIO, float_fmt: str = "{:.8g}") -> None:
        self.fp = fp
        self.float_fmt = float_fmt

    def header(self, name: str) -> None:
        self.fp.write(f"[{name}]\n")

    def value(self, key: str, val: int | float | str) -> None:
        if isinstance(val, float):
            self.fp.write(f"{key} {self.float_fmt.format(val)}\n")
        else:
            self.fp.write(f"{key} {val}\n")

    def write_matrix(self, name: str, arr: np.ndarray | torch.Tensor) -> None:
        if isinstance(arr, torch.Tensor):
            t = arr.detach().cpu()
            if t.ndim == 1:
                t = t.unsqueeze(1)
            a = t.numpy()
        else:
            a = np.asarray(arr)
            if a.ndim == 1:
                a = a[:, None]

        if a.ndim != 2:
            raise ValueError(f"Expected 1D or 2D array for matrix {name!r}, got shape {a.shape}")

        rows, cols = a.shape
        self.header(name)
        self.fp.write(f"{rows} {cols}\n")
        for r in range(rows):
            row_str = " ".join(self.float_fmt.format(float(v)) for v in a[r])
            self.fp.write(f"{row_str}\n")



LayerWriterFn = Callable[[NetworkWriter, nn.Module, LayerSpec | None, bool], None]


class NNUEExporter:
    """Registry-driven exporter that serializes ModularNNUE without hardcoding layer counts."""

    def __init__(self, config: ExportConfig | None = None) -> None:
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
        cfg: ExportConfig,
        is_last_layer: bool,
    ) -> None:
        writer.header("ClippedReLU")

    def _write_identity(
        self,
        writer: NetworkWriter,
        module: nn.Module,
        spec: LayerSpec | None,
        cfg: ExportConfig,
        is_last_layer: bool,
    ) -> None:
        writer.header("Identity")

    def _write_dense_layer(
        self,
        writer: NetworkWriter,
        module: nn.Module,
        spec: LayerSpec | None,
        cfg: ExportConfig,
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
    ) -> None:
        in_size = first_linear.in_features
        out_size = first_linear.out_features

        writer.header("FEATURE_TRANSFORMER")
        writer.header("ACCUMULATOR")
        writer.header(acc_name)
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

    def export(self, model: ModularNNUE, output_path: Path | str, acc_name: str = "APSACC") -> None:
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
            writer.value("VERSION", 1)
            writer.value("IUTOCP", self._model_s_out)

            self._write_feature_transformer(writer, modules[0], acc_name=acc_name)

            writer.header("NETWORK")
            writer.value("NLAYERS", len(grouped_layers))

            for idx, (mod, postop) in enumerate(grouped_layers, start=1):
                writer.value("LAYER", idx)
                mod_type = type(mod)
                if mod_type not in self._layer_writers:
                    raise TypeError(f"No writer registered for layer type {mod_type.__name__}")
                self._next_postop_kind = postop
                is_last = idx == len(grouped_layers)
                self._layer_writers[mod_type](writer, mod, None, self.config, is_last)