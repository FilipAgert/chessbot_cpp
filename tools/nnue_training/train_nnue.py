import argparse
import copy
from pathlib import Path
import time
import torch
import torch.nn as nn

from load_sparse_dataset import load_preprocessed_sparse
from nnue_loss import NnueBceLoss, output_to_wdl, NnueMseLoss
from nnue_model import build_mlp_nnue
from nnue_writer import NNUEExporter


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


def _export_checkpoint_path(base_output: Path, step_or_epoch: int) -> Path:
    """Build a checkpoint path like model1_step100.dat while preserving parent dir/suffix."""
    suffix = base_output.suffix if base_output.suffix else ".dat"
    stem = base_output.stem
    return base_output.with_name(f"{stem}_step{step_or_epoch}{suffix}")


def train_nnue(
    model: nn.Module,
    loss_fn: nn.Module,
    X: torch.Tensor,
    y: torch.Tensor,
    X_val: torch.Tensor | None = None,
    y_val: torch.Tensor | None = None,
    epochs: int = 1000,
    lr: float = 1e-3,
    weight_clip: tuple[float, float] | None = None,
    stagnation_limit: int = 3,
    min_delta: float = 0.0,
    exporter: NNUEExporter | None = None,
    export_path: Path | None = None,
    save_every: int = 100,
) -> list[float]:
    optimizer = torch.optim.Adam(model.parameters(), lr=lr)
    history: list[float] = []
    target_mean = float(y.mean().item())
    target_std = float(y.std(unbiased=True).item())
    val_target_mean = float(y_val.mean().item())
    val_target_std = float(y_val.std(False).item())

    has_val = X_val is not None and y_val is not None
    if (X_val is None) != (y_val is None):
        raise ValueError("Provide both X_val and y_val together, or neither.")

    best_val_loss = float("inf")
    best_state_dict: dict[str, torch.Tensor] | None = None
    best_epoch = 0
    stagnation_count = 0

    start = time.monotonic()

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

        if exporter is not None and export_path is not None and save_every > 0 and epoch % save_every == 0:
            ckpt_path = _export_checkpoint_path(export_path, epoch)
            ckpt_path.parent.mkdir(parents=True, exist_ok=True)
            exporter.export(model, ckpt_path)

        if epoch % 10 == 0 or epoch == 1:
            now = time.monotonic()
            rem_epochs = epochs - epoch
            time_elapsed = now - start
            time_per_epoch = time_elapsed / epoch
            estimated_time = rem_epochs * time_per_epoch

            val_str = ""
            should_stop = False

            if has_val and epoch % 10 == 0:
                model.eval()
                with torch.no_grad():
                    val_pred = model(X_val)
                    val_wdl=output_to_wdl(p)
                    val_wdl_mean = float(val_wdl.mean().item())
                    wdl_std=float(val_wdl.std(unbiased=False).item())
                    val_loss = float(loss_fn(val_pred, y_val).item())

                if val_loss < best_val_loss - min_delta:
                    best_val_loss = val_loss
                    best_state_dict = copy.deepcopy(model.state_dict())
                    best_epoch = epoch
                    stagnation_count = 0
                    stag_str = ""
                else:
                    stagnation_count += 1
                    stag_str = f" | (stag: {stagnation_count}/{stagnation_limit})"


                val_str = f" | Val Loss: {val_loss:.6f} | Val wdl: {val_wdl_mean:.4f}±{wdl_std:.4f} | Target mean: {val_target_mean:.4f}±{val_target_std:.4f}{stag_str} | "
                if stagnation_count >= stagnation_limit:
                    should_stop = True

            with torch.no_grad():
                p = pred.detach().float()
                wdl_p = output_to_wdl(p)
                wdl_mean = float(wdl_p.mean().item())
                wdl_std = float(wdl_p.std(unbiased=False).item())

            print(
                f"Epoch {epoch:4d}/{epochs} | "
                f"Loss: {loss_val:.6f} | "
                f"WDL mean: {wdl_mean:.4f}±{wdl_std:.4f} (y: {target_mean:.4f}±{target_std:.4f}) | "
                f"{val_str}"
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


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Train and export an NNUE model.")
    parser.add_argument("train_file", type=Path, help="Path to preprocessed training dataset file.")
    parser.add_argument("--val_file", type=Path, required=False,help="Path to preprocessed validation dataset file.")
    parser.add_argument(
        "--epochs",
        type=int,
        default=1000,
        help="Number of training epochs (default: 1000).",
    )
    parser.add_argument(
        "--lr",
        type=float,
        default=1e-3,
        help="Learning rate for Adam (default: 1e-3).",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("tools/nnue_training/model1.dat"),
        help="Base output path for exported NNUE parameters.",
    )
    parser.add_argument(
        "--save-every",
        type=int,
        default=100,
        help="Export model parameters every N epochs (default: 100).",
    )
    parser.add_argument(
        "--layers",
        type=int,
        nargs="+",
        default =[768,64,32,32,1]
    )
    parser.add_argument("--loss", type=str, choices=["MSE","BCE"] ,default="BCE")
    parser.add_argument("--accumulator",type=str, choices="APSAcc",required=False,default="APSAcc")
    parser.add_argument("--target",type=str,choices=["result","eval"],default="result")
    parser.add_argument("--s_out", type=int, default=32)
    return parser.parse_args()


if __name__ == "__main__":
    args = parse_args()
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")

    X_train, y_train = load_preprocessed_sparse(
        args.train_file,
        num_features=args.layers[0],
        device=device,
        target=args.target,
        acctype=args.accumulator
    )
    if args.val_file is not None:
        X_val, y_val = load_preprocessed_sparse(
            args.val_file,
            num_features=args.layers[0],
            device=device,
            target=args.target,
            acctype=args.accumulator
        )
    else:
        X_val, y_val = None, None
    print(f"Datasets loaded (train: {X_train.shape[0]}).")
    if X_val is not None:
        print(f"Datasets loaded (validation: {X_val.shape[0]}).")

    weight_clip = (-1.98, 1.98)
    model = build_mlp_nnue(args.layers, clip_hidden=True, s_out=args.s_out).to(device)
    loss_fn = NnueBceLoss().to(device) if args.loss == "BCE" else NnueMseLoss().to(device)
    exporter = NNUEExporter()

    print("Model defined.")
    train_nnue(
        model,
        loss_fn,
        X_train,
        y_train,
        X_val=X_val,
        y_val=y_val,
        epochs=args.epochs,
        lr=args.lr,
        weight_clip=weight_clip,
        exporter=exporter,
        export_path=args.output,
        save_every=args.save_every,
        stagnation_limit=100
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    exporter.export(model, args.output,acc_name=args.accumulator.upper())
    print(f"Exported final model to {args.output}")