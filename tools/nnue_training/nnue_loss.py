import math
import torch
import torch.nn as nn
import torch.nn.functional as F


def output_to_wdl(output: torch.Tensor) -> torch.Tensor:
    """
    Convert raw network evaluation output into WDL win probability in [0, 1]
    using 1 / (1 + 10^(-output * 400)).
    """
    return 1.0 / (1.0 + torch.pow(10, -output / 400.0))


class NnueBceLoss(nn.Module):
    """
    Binary cross-entropy loss on WDL probabilities.
    Supports soft targets y in [0.0, 1.0] (e.g. 1.0 = win, 0.5 = draw, 0.0 = loss).
    """

    def __init__(self, eps: float = 1e-9) -> None:
        super().__init__()
        self.eps = eps

    def forward(self, raw_output: torch.Tensor, target_wdl: torch.Tensor) -> torch.Tensor:
        pred_wdl = output_to_wdl(raw_output).clamp(self.eps, 1.0 - self.eps)
        target = target_wdl.clamp(0.0, 1.0)
        loss = -(target * torch.log(pred_wdl) + (1.0 - target) * torch.log(1.0 - pred_wdl))
        return loss.mean()


class NnueMseLoss(nn.Module):
    """Mean squared error loss on WDL probabilities."""

    def forward(self, raw_output: torch.Tensor, target_wdl: torch.Tensor) -> torch.Tensor:
        pred_wdl = output_to_wdl(raw_output)
        return F.mse_loss(pred_wdl, target_wdl).sqrt()
