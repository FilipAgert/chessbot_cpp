import argparse
import copy
import time
from pathlib import Path

import torch
import torch.nn as nn
from nnue_loss import NnueBceLoss, output_to_wdl, NnueMseLoss
from nnue_model import build_mlp_nnue
from nnue_reader import NNUELoader
from nnue_writer import NNUEExporter
from position_stream import PositionBatchStream, load_validation_set
import math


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


def _export_checkpoint_path(base_output: Path, epoch: int) -> Path:
    """Build a checkpoint path like model1_epoch5.dat while preserving parent dir/suffix."""
    suffix = base_output.suffix if base_output.suffix else ".dat"
    return base_output.with_name(f"{base_output.stem}_epoch{epoch}{suffix}")


def train_nnue(
    model: nn.Module,
    loss_fn: nn.Module,
    stream: PositionBatchStream,
    X_val: torch.Tensor,
    y_val: torch.Tensor,
    epochs: int = 100,
    lr: float = 1e-3,
    min_lr:float = 1e-5,
    weight_clip: tuple[float, float] | None = None,
    stagnation_limit: int = 5,
    min_delta: float = 0.0,
    exporter: NNUEExporter | None = None,
    export_path: Path | None = None,
    acc_name: str = "APSACC",
    save_every: int = 10,
    validate_every: int = 1,
) -> list[float]:
    """
    One epoch = one pass over `stream` (stream.steps_per_epoch minibatches),
    one optimizer step per minibatch. save_every / validate_every are in epochs.
    Returns the mean training loss of each epoch.
    """
    optimizer = torch.optim.Adam(model.parameters(), lr=lr)

    steps_per_epoch = stream.steps_per_epoch
    total_steps = epochs * steps_per_epoch
    warmup_steps = min(500, total_steps // 20)

    def lr_lambda(step):
        if step < warmup_steps:
            return (step + 1) / warmup_steps
        progress = (step - warmup_steps) / max(1, total_steps - warmup_steps)
        cosine = 0.5 * (1 + math.cos(math.pi * progress))
        return (min_lr / lr) + (1 - min_lr / lr) * cosine   # floor at min_lr

    scheduler = torch.optim.lr_scheduler.LambdaLR(
        optimizer,
        lr_lambda
    )
    history: list[float] = []

    val_target_mean = float(y_val.mean().item())
    val_target_std = float(y_val.std(unbiased=False).item())

    best_val_loss = float("inf")
    best_state_dict: dict[str, torch.Tensor] | None = None
    best_epoch = 0
    stagnation_count = 0

    start = time.monotonic()
    acc_device = y_val.device

    for epoch in range(1, epochs + 1):
        model.train()

        # Running statistics over the epoch (accumulated on-device, no per-step sync)
        n_steps = 0
        n_pos = 0
        loss_sum = torch.zeros((), dtype=torch.float64, device=acc_device)
        w_sum = torch.zeros_like(loss_sum)
        w_sq = torch.zeros_like(loss_sum)
        y_sum = torch.zeros_like(loss_sum)
        y_sq = torch.zeros_like(loss_sum)

        stream_step = 0
        for X, y in stream:
            optimizer.zero_grad(set_to_none=True)
            pred = model(X)
            loss = loss_fn(pred, y)
            loss.backward()
            optimizer.step()
            scheduler.step()

            if weight_clip is not None:
                clip_weights_only(model, *weight_clip)

            with torch.no_grad():
                w = output_to_wdl(pred.detach().float()).double()
                yd = y.double()
                loss_sum += loss.detach().double()
                w_sum += w.sum()
                w_sq += (w * w).sum()
                y_sum += yd.sum()
                y_sq += (yd * yd).sum()
                n_steps += 1
                n_pos += y.numel()
            if stream_step % 100 == 0:
                print("Stream step", stream_step, "lr:", optimizer.param_groups[0]["lr"], "loss: ", loss.detach().double())
            stream_step+=1

        if stream.epoch != epoch:
            raise RuntimeError(f"Trainer is on epoch {epoch} but the stream is on epoch {stream.epoch}.")

        train_loss = float(loss_sum.item()) / n_steps
        history.append(train_loss)
        wdl_mean = float(w_sum.item()) / n_pos
        wdl_std = max(float(w_sq.item()) / n_pos - wdl_mean**2, 0.0) ** 0.5
        y_mean = float(y_sum.item()) / n_pos
        y_std = max(float(y_sq.item()) / n_pos - y_mean**2, 0.0) ** 0.5

        if exporter is not None and export_path is not None and save_every > 0 and epoch % save_every == 0:
            ckpt_path = _export_checkpoint_path(export_path, epoch)
            ckpt_path.parent.mkdir(parents=True, exist_ok=True)
            exporter.export(model,None, ckpt_path, acc_name=acc_name)

        val_str = ""
        should_stop = False
        if epoch % validate_every == 0:
            model.eval()
            with torch.no_grad():
                val_pred = model(X_val)
                val_loss = float(loss_fn(val_pred, y_val).item())
                val_wdl = output_to_wdl(val_pred.float())
                val_wdl_mean = float(val_wdl.mean().item())
                val_wdl_std = float(val_wdl.std(unbiased=False).item())

            if val_loss < best_val_loss - min_delta:
                best_val_loss = val_loss
                best_state_dict = copy.deepcopy(model.state_dict())
                best_epoch = epoch
                stagnation_count = 0
                stag_str = ""
            elif optimizer.param_groups[0]["lr"] < 0.1 * lr :
                # only start if lr is low enough
                stagnation_count += 1
                stag_str = f" | (stag: {stagnation_count}/{stagnation_limit})"

            val_str = (
                f"Val Loss: {val_loss:.6f} | "
                f"Val wdl: {val_wdl_mean:.4f}±{val_wdl_std:.4f} "
                f"(y: {val_target_mean:.4f}±{val_target_std:.4f}){stag_str} | "
            )
            should_stop = stagnation_count >= stagnation_limit

        elapsed = time.monotonic() - start
        eta = (epochs - epoch) * (elapsed / epoch)
        print(
            f"Epoch {epoch:4d}/{epochs} | "
            f"Loss: {train_loss:.6f} | "
            f"WDL mean: {wdl_mean:.4f}±{wdl_std:.4f} (y: {y_mean:.4f}±{y_std:.4f}) | "
            f"{val_str}"
            f"Time: {format_duration(elapsed)} | "
            f"ETA: {format_duration(eta)}"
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

def build_evals_list(
    model: nn.Module,
    X_val: torch.Tensor,
    num_positions: int = 128,
) -> list[dict[str, object]]:
    k = min(int(num_positions), X_val.shape[0])
    x_coal = X_val.coalesce()
    rows, cols = x_coal.indices()[0], x_coal.indices()[1]
    mask = rows < k
    slice_rows = rows[mask]
    slice_cols = cols[mask]

    x_slice = torch.sparse_coo_tensor(
        torch.stack([slice_rows, slice_cols], dim=0),
        torch.ones(slice_rows.numel(), dtype=X_val.dtype, device=X_val.device),
        size=(k, X_val.shape[1]),
        dtype=X_val.dtype,
        device=X_val.device,
    ).coalesce()

    was_training = model.training
    model.eval()
    with torch.no_grad():
        preds = model(x_slice).detach().cpu()
    if was_training:
        model.train()

    rows_cpu = slice_rows.cpu()
    cols_cpu = slice_cols.cpu()

    return [
        {
            "features": cols_cpu[rows_cpu == i].tolist(),
            "eval": preds[i].tolist(),
        }
        for i in range(k)
    ]
def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Train and export an NNUE model.")
    parser.add_argument("train_file", type=Path, help="Path to the training data file.")
    parser.add_argument("--lib", type=str, default="build/Release/libbinpack_load.so", help="Path to the native loader library.")
    parser.add_argument("--num_train_positions", type=float, default=1e7, help="Positions per epoch (rounded down to whole batches).")
    parser.add_argument("--num_val_positions", type=float, default=1e5, help="Positions in the validation set (loaded once).")
    parser.add_argument("--batch_size", type=int, default=16384, help="Positions per optimizer step.")
    parser.add_argument("--max_active_features", type=int, default=32)
    parser.add_argument("--epochs", type=int, default=100, help="Number of epochs.")
    parser.add_argument("--lr", type=float, default=1e-3, help="Starting learning rate for Adam (default: 1e-3).")
    parser.add_argument("--min_lr", type=float, default=1e-5, help="Minimum learning rate for Adam (default: 1e-5).")
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("tools/nnue_training/model1.dat"),
        help="Base output path for exported NNUE parameters.",
    )
    parser.add_argument("--save-every", type=int, default=10, help="Export model parameters every N epochs.")
    parser.add_argument("--validate_every", type=int, default=1, help="Validate every N epochs.")
    parser.add_argument("--stagnation_limit", type=int, default=5, help="Number of validations without improvement before training stops.")
    parser.add_argument("--target_blending", type=float, default=0.0, help="0.0 = pure game result, 1.0 = pure score WDL.")
    parser.add_argument("--cont", type=str, required=False, help="Continue training from a file")
    parser.add_argument(
        "--layers",
        type=int,
        nargs="+",
        required=False,
        help="Required if not continuing. Layer structure of network.",
    )
    parser.add_argument("--accumulator", type=str, choices=["APSAcc"], required=False, help="Accumulator for network. Required if not continuing", default="APSAcc")
    parser.add_argument("--s_out", type=int, default=400)
    return parser.parse_args()


if __name__ == "__main__":
    args = parse_args()
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")

    if not (0.0 <= args.target_blending <= 1.0):
        raise ValueError(f"Blending factor must be in [0, 1] but is {args.target_blending}")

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

    common = dict(
        batch_size=args.batch_size,
        num_features=input_size,
        max_active_features=args.max_active_features,
        feature_set=accumulator,
        target_blending=args.target_blending,
        device=device,
    )
    num_val = int(args.num_val_positions)

    X_val, y_val = load_validation_set(args.lib, args.train_file, num_val, **common)
    print(f"Validation set loaded ({X_val.shape[0]} positions).")

    weight_clip = (-1.98, 1.98)
    loss_fn = NnueMseLoss().to(device)
    exporter = NNUEExporter()

    with PositionBatchStream(
        args.lib,
        args.train_file,
        num_positions=int(args.num_train_positions),
        skip_positions=num_val,
        **common,
    ) as stream:
        print(f"Training stream ready ({stream.steps_per_epoch} steps of {args.batch_size} per epoch).")
        print("Model defined.")
        train_nnue(
            model,
            loss_fn,
            stream,
            X_val,
            y_val,
            epochs=args.epochs,
            lr=args.lr,
            min_lr=args.min_lr,
            weight_clip=weight_clip,
            stagnation_limit=args.stagnation_limit,
            exporter=exporter,
            export_path=args.output,
            acc_name=accumulator.upper(),
            save_every=args.save_every,
            validate_every=args.validate_every,
        )

    args.output.parent.mkdir(parents=True, exist_ok=True)

    res = build_evals_list(model, X_val,16)
    
    exporter.export(model, res, args.output, acc_name=args.accumulator.upper())
    print(f"Exported final model to {args.output}")
