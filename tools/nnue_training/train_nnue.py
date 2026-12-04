from pathlib import Path

from load_sparse_dataset import load_preprocessed_sparse
from nnue_loss import NnueBceLoss
from nnue_model import build_mlp_nnue
import torch
import torch.nn as nn
from nnue_writer import NNUEExporter
import time
def clip_weights_only(model: nn.Module, min_val: float = -1.98, max_val: float = 1.98) -> None:
    """Clamp weight parameters on linear layers while leaving biases unclipped."""
    with torch.no_grad():
        for module in model.modules():
            if isinstance(module, nn.Linear) and module.weight is not None:
                module.weight.clamp_(min_val, max_val)
def format_duration(seconds: float) -> str:
    seconds = max(0.0, float(seconds))
    if seconds < 60.0:
        return f"{seconds:.2f}s"

    total_secs = int(round(seconds))
    days, rem = divmod(total_secs, 86400)
    hours, rem = divmod(rem, 3600)
    minutes, secs = divmod(rem, 60)

    parts = []
    if days > 0:
        parts.append(f"{days}d")
    if hours > 0:
        parts.append(f"{hours}h")
    if minutes > 0:
        parts.append(f"{minutes}m")
    if secs > 0 or not parts:
        parts.append(f"{secs}s")

    return " ".join(parts)
def train_nnue(
    model: torch.nn.Module,
    loss_fn: torch.nn.Module,
    X: torch.Tensor,
    y: torch.Tensor,
    epochs: int = 1000,
    lr: float = 1e-3,
    weight_clip: tuple[float, float] | None = None,
) -> list[float]:
    # All parameters in `model` with requires_grad=True are passed automatically
    optimizer = torch.optim.Adam(model.parameters(), lr=lr)
    history: list[float] = []
    start = time.monotonic()
    last_time = start
    for epoch in range(1, epochs + 1):
        model.train()
        optimizer.zero_grad(set_to_none=True)

        pred = model(X)
        loss = loss_fn(pred, y)
        loss.backward()
        optimizer.step()

        if weight_clip is not None:
            lo, hi = weight_clip
            clip_weights_only(model, lo, hi)

        loss_val = float(loss.item())
        history.append(loss_val)
        if epoch % 10 == 0 or epoch == 1:
            now = time.monotonic()
            rem_epochs = epochs - epoch - 1
            time_elapsed = now - start
            time_per_epoch = time_elapsed / (epoch + 1)
            estimated_time = rem_epochs * time_per_epoch
            print(
                f"Epoch {epoch:3d}/{epochs} | Loss: {loss_val:.6f} | "
                f"Total time taken: {format_duration(now - start)} | "
                f"Estimated finish: {format_duration(estimated_time)}"
            )
            last_time = now

    return history


if __name__ == "__main__":
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")

    X, y = load_preprocessed_sparse(
        Path("data/quiet-labeled_nnue.epd"),
        num_features=768,
        device=device,
    )
    print("Dataset loaded.")

    weight_clip = (-1.98, 1.98)
    s_out = 32
    model = build_mlp_nnue([768, 64, 32, 32,1], clip_hidden=True, s_out=s_out).to(device)
    loss_fn = NnueBceLoss().to(device)

    print("model defined.")
    train_nnue(model, loss_fn, X, y, epochs=3000, lr=1e-3, weight_clip=weight_clip)

    writer = NNUEExporter()
    writer.export(model, "tools/nnue_training/model1.dat")