from dataclasses import dataclass
from typing import Literal

import torch
import torch.nn as nn


class ClippedReLU(nn.Module):
    """Activation function clamping values to [0.0, 1.0]."""

    def __init__(self, min_val: float = 0.0, max_val: float = 1.0) -> None:
        super().__init__()
        self.min_val = min_val
        self.max_val = max_val

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        return torch.clamp(x, min=self.min_val, max=self.max_val)
class SqClippedReLU(nn.Module):
    """Activation function clamping values to [0.0, 1.0] and then squaring."""

    def __init__(self, min_val: float = 0.0, max_val: float = 1.0) -> None:
        super().__init__()
        self.min_val = min_val
        self.max_val = max_val

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        return torch.clamp(x, min=self.min_val, max=self.max_val).square()


@dataclass(frozen=True)
class LayerSpec:
    """Declarative specification for one step in a modular network."""

    kind: Literal["dense", "clipped_relu", "sq_clipped_relu"]
    in_features: int | None = None
    out_features: int | None = None
    bias: bool = True
    clip_min: float = 0.0
    clip_max: float = 1.0


class ModularNNUE(nn.Module):
    """
    Modular feed-forward / NNUE-style network supporting sparse or dense inputs
    on the first layer, arbitrary dense layers, and (0, 1) ClippedReLU layers.
    """

    def __init__(self, specs: list[LayerSpec], s_out:float = 1.0) -> None:
        super().__init__()
        if not specs:
            raise ValueError("specs must contain at least one LayerSpec")

        self.specs = specs
        layers: list[nn.Module] = []
        current_dim: int | None = None
        self._first_layer_is_linear = False

        for i, spec in enumerate(specs):
            if spec.kind == "dense":
                in_f = spec.in_features if spec.in_features is not None else current_dim
                out_f = spec.out_features
                if in_f is None or out_f is None:
                    raise ValueError(
                        f"Layer {i} ('dense') requires out_features and a known in_features."
                    )
                if current_dim is not None and spec.in_features is not None and spec.in_features != current_dim:
                    raise ValueError(
                        f"Layer {i} in_features ({spec.in_features}) != previous output size ({current_dim})."
                    )

                if i == 0:
                    self._first_layer_is_linear = True

                layers.append(nn.Linear(in_f, out_f, bias=spec.bias))
                current_dim = out_f

            elif spec.kind == "clipped_relu":
                in_f = spec.in_features if spec.in_features is not None else current_dim
                out_f = spec.out_features if spec.out_features is not None else in_f
                if in_f is None or out_f is None or in_f != out_f:
                    raise ValueError(
                        f"Layer {i} ('clipped_relu') must preserve feature size (got {in_f} -> {out_f})."
                    )
                layers.append(ClippedReLU(spec.clip_min, spec.clip_max))
                current_dim = out_f
            elif spec.kind == "sq_clipped_relu":
                in_f = spec.in_features if spec.in_features is not None else current_dim
                out_f = spec.out_features if spec.out_features is not None else in_f
                if in_f is None or out_f is None or in_f != out_f:
                    raise ValueError(
                        f"Layer {i} ('sq_clipped_relu') must preserve feature size (got {in_f} -> {out_f})."
                    )
                layers.append(SqClippedReLU(spec.clip_min, spec.clip_max))
                current_dim = out_f
                
            else:
                raise ValueError(f"Unknown layer kind: {spec.kind!r}")

        self.layers = nn.ModuleList(layers)
        self.in_features = specs[0].in_features
        self.out_features = current_dim
        self.s_out = float(s_out)

        self.reset_parameters(bound=0.05)
    def reset_parameters(self, bound):
        with torch.no_grad():
            for module in self.modules():
                if isinstance(module, nn.Linear):
                    nn.init.uniform_(module.weight, -bound, bound)
                    if module.bias is not None:
                        nn.init.zeros_(module.bias)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        for idx, layer in enumerate(self.layers):
            if idx == 0 and isinstance(layer, nn.Linear) and x.is_sparse:
                # PyTorch supports sparse (N, in_f) @ dense (in_f, out_f).T via torch.sparse.mm
                # or matmul; add bias explicitly so sparse input works cleanly across versions.
                out = torch.sparse.mm(x, layer.weight.t())
                if layer.bias is not None:
                    out = out + layer.bias
                x = out
            else:
                x = layer(x)

        if self.s_out != 1.0:
            x*=self.s_out
        return x


def build_mlp_nnue(
    layer_dims: list[int],
    accumulator: Literal["APSAcc"],
    clip_hidden: bool = True,
    bias: bool = True,
    s_out:float=1.0
) -> ModularNNUE:
    """
    Quick helper to build a network from a list of sizes, e.g.:
    [768, 64, 32, 1] -> Dense(768, 64) -> ClippedReLU -> Dense(64, 32) -> ClippedReLU -> Dense(32, 1)
    """
    if len(layer_dims) < 2:
        raise ValueError("layer_dims must have at least input and output sizes")
    
    specs: list[LayerSpec] = []
    num_dense = len(layer_dims) - 1
    for idx in range(num_dense):
        in_d = layer_dims[idx]
        out_d = layer_dims[idx + 1]
        specs.append(LayerSpec(kind="dense", in_features=in_d, out_features=out_d, bias=bias))

        # Apply ClippedReLU (0, 1) after hidden dense layers, not after the final raw output
        is_last = idx == num_dense - 1
        if clip_hidden and not is_last:
            specs.append(LayerSpec(kind="sq_clipped_relu", in_features=out_d, out_features=out_d))
    return ModularNNUE(specs,s_out)


if __name__ == "__main__":
    # Example 1: Quick size-list builder (768 -> 64 -> 32 -> 1 with (0, 1) clipping on hidden layers)
    net_small = build_mlp_nnue([768, 64, 32, 1], clip_hidden=True)

    # Example 2: Fully custom LayerSpec list (easy to mix/match custom clipping or unclipped layers)
    custom_net = ModularNNUE([
        LayerSpec("dense", 768, 128),
        LayerSpec("clipped_relu", 128, 128, clip_min=0.0, clip_max=1.0),
        LayerSpec("dense", 128, 32),
        LayerSpec("clipped_relu", 32, 32, clip_min=0.0, clip_max=1.0),
        LayerSpec("dense", 32, 1),
    ])

    # Test with a sparse input batch of 4 positions, 768 features
    indices = torch.tensor([[0, 0, 1, 2, 3], [12, 405, 88, 700, 5]], dtype=torch.int64)
    values = torch.ones(indices.shape[1], dtype=torch.float32)
    x_sparse = torch.sparse_coo_tensor(indices, values, size=(4, 768)).coalesce()

    out = net_small(x_sparse)
    print("Output shape:", out.shape)
    print("Output values:", out.detach().squeeze())
    print("Trainable parameters:", sum(p.numel() for p in net_small.parameters() if p.requires_grad))
