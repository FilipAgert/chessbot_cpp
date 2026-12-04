from pathlib import Path

from load_sparse_dataset import load_preprocessed_sparse
from nnue_loss import NnueBceLoss, output_to_wdl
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
import copy
import time
import torch


def train_nnue(
    model: torch.nn.Module,
    loss_fn: torch.nn.Module,
    X: torch.Tensor,
    y: torch.Tensor,
    X_val: torch.Tensor | None = None,
    y_val: torch.Tensor | None = None,
    epochs: int = 1000,
    lr: float = 1e-3,
    weight_clip: tuple[float, float] | None = None,
    stagnation_limit: int = 3,
    min_delta: float = 0.0,
) -> list[float]:
    optimizer = torch.optim.Adam(model.parameters(), lr=lr)
    history: list[float] = []
    target_mean = float(y.mean().item())

    has_val = X_val is not None and y_val is not None
    if (X_val is None) != (y_val is None):
        raise ValueError("Provide both X_val and y_val together, or neither.")

    best_val_loss = float("inf")
    best_state_dict: dict[str, torch.Tensor] | None = None
    best_epoch = 0
    stagnation_count = 0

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
            rem_epochs = epochs - epoch
            time_elapsed = now - start
            time_per_epoch = time_elapsed / epoch
            estimated_time = rem_epochs * time_per_epoch

            with torch.no_grad():
                p = pred.detach().float()
                pred_mean = float(p.mean().item())
                pred_std = float(p.std(unbiased=False).item())
                pred_min = float(p.min().item())
                pred_max = float(p.max().item())

            val_str = ""
            should_stop = False

            if has_val and epoch % 10 == 0:
                model.eval()
                with torch.no_grad():
                    val_pred = model(X_val)
                    val_loss = float(loss_fn(val_pred, y_val).item())

                if val_loss < best_val_loss - min_delta:
                    best_val_loss = val_loss
                    best_state_dict = copy.deepcopy(model.state_dict())
                    best_epoch = epoch
                    stagnation_count = 0
                else:
                    stagnation_count += 1

                val_str = f" | Val Loss: {val_loss:.6f} (stag: {stagnation_count}/{stagnation_limit})"
                if stagnation_count >= stagnation_limit:
                    should_stop = True
                with torch.no_grad():
                    p = pred.detach().float()
                    wdl_p = output_to_wdl(p)

                    wdl_mean = float(wdl_p.mean().item())
                    wdl_std = float(wdl_p.std(unbiased=False).item())

                print(
                    f"Epoch {epoch:4d}/{epochs} | "
                    f"Loss: {loss_val:.6f}{val_str} | "
                    f"WDL mean: {wdl_mean:.4f} (y: {target_mean:.4f}, std: {wdl_std:.4f}) | "
                    f"Time: {format_duration(time_elapsed)} | "
                    f"ETA: {format_duration(estimated_time)}"
                )

            if should_stop:
                print(
                    f"Stopping early at epoch {epoch}: validation loss stagnated "
                    f"{stagnation_count} times (best val loss: {best_val_loss:.6f} at epoch {best_epoch})."
                )
                break

    if best_state_dict is not None:
        model.load_state_dict(best_state_dict)
        print(f"Restored best weights from epoch {best_epoch} (val loss: {best_val_loss:.6f}).")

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