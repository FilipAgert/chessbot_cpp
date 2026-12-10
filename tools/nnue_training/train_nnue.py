import argparse
import copy
import time
from pathlib import Path

import torch
import torch.nn as nn
from load_sparse_dataset import (load_binpack_train_val_sparse,
                                 load_preprocessed_sparse)
from nnue_loss import NnueBceLoss, NnueMseLoss, output_to_wdl
from nnue_model import build_mlp_nnue
from nnue_reader import NNUELoader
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
    validate_every:int = 10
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

        if epoch % validate_every == 0 or epoch == 1:
            now = time.monotonic()
            rem_epochs = epochs - epoch
            time_elapsed = now - start
            time_per_epoch = time_elapsed / epoch
            estimated_time = rem_epochs * time_per_epoch

            val_str = ""
            should_stop = False

            with torch.no_grad():
                p = pred.detach().float()
                wdl_p = output_to_wdl(p)
                wdl_mean = float(wdl_p.mean().item())
                wdl_std = float(wdl_p.std(unbiased=False).item())

            if has_val and epoch % validate_every == 0:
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

def blend_targets(
    y: torch.Tensor,
    scores: torch.Tensor,
    alpha: float = 0.5,
) -> torch.Tensor:
    """
    Blend outcome targets `y` and score-derived targets in [0, 1].
    alpha = 1.0 -> pure `y`; alpha = 0.0 -> pure score WDL.
    """
    target_a = y.to(dtype=torch.float32)
    raw_b = torch.as_tensor(scores, dtype=torch.float32, device=target_a.device)

    # Align trailing singleton dimensions if needed, e.g. (B,) vs (B, 1)
    if target_a.ndim != raw_b.ndim and target_a.numel() == raw_b.numel():
        raw_b = raw_b.reshape(target_a.shape)

    target_b = output_to_wdl(raw_b)
    return torch.lerp(target_a, target_b, weight=alpha)

def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Train and export an NNUE model.")
    parser.add_argument("train_file", type=Path, help="Path to preprocessed training dataset file.")
    parser.add_argument("--val_fraction", type=float, help="Fraction of training dataset to use as validation data.", default=0.1)
    parser.add_argument(
        "--epochs",
        type=int,
        default=1000,
        help="Number of training epochs (default: 1000).",
    )
    parser.add_argument("--num_positions", type=float, default=1e7, help="Number of positions to load in total")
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
    parser.add_argument("--validate_every", type=int, default = 10, help="Validate every # epochs")
    parser.add_argument("--stagnation_limit", type=int, default = 5, help="Number of failed increases of validation until training stops")
    parser.add_argument("--target_blending",type=float,default=0.0)
    parser.add_argument("--cont", type=str, required=False, help="Continue training from a file")
    parser.add_argument(
        "--layers",
        type=int,
        nargs="+",
        required=False,
        help="Required if not continuing. layer structure of network."
    )
    parser.add_argument("--accumulator",type=str, choices="APSAcc",required=False,help="Accumulator for network. Required if not continuing", default="APSAcc")
    parser.add_argument("--s_out", type=int, default=32)
    return parser.parse_args()


if __name__ == "__main__":
    args = parse_args()
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    if args.cont:
        loader = NNUELoader()
        model, accumulator = loader.load(args.cont, device=device)
    else:
        if args.layers is None or args.s_out is None or args.accumulator is None:
            raise ValueError("Must provide layers, s_out and accumulator")
        model = build_mlp_nnue(args.layers, args.accumulator, clip_hidden=True, s_out=args.s_out).to(device)
        accumulator = args.accumulator

    if accumulator.upper() == "APSACC":
        input_size = 768
    else:
        raise ValueError("Unknown accumulator")
    lib = "build/Release/libbinpack_load.so"
    train, validation = load_binpack_train_val_sparse(lib,args.train_file,args.val_fraction, input_size, 32, batch_size=2048,num_positions=args.num_positions, feature_set=accumulator,seed=42,device=device)
    X_train, train_results, train_eval = train
    X_val, val_results, val_eval = validation
    print(f"Datasets loaded (train: {X_train.shape[0]}).")
    print(f"Datasets loaded (validation: {X_val.shape[0]}).")

    gamma = args.target_blending
    if gamma < 0 or gamma > 1:
        raise ValueError(f"Blending factor must be in [0, 1] but is {gamma}")

    y_train = blend_targets(train_results, train_eval, gamma)
    y_val = blend_targets(val_results, val_eval, gamma)
    print(train_results[0:5],"\n",train_eval[0:5],"\n", y_train[0:5])


    weight_clip = (-1.98, 1.98)
    loss_fn = NnueBceLoss().to(device)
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
        validate_every = args.validate_every,
        stagnation_limit=args.stagnation_limit
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    exporter.export(model, args.output,acc_name=args.accumulator.upper())
    print(f"Exported final model to {args.output}")
