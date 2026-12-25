"""The scorer: puts a clip and the words that describe it near each other in one space of unit vectors."""

import dataclasses

import torch
from torch import nn
from torch.nn import functional

from motion_model import layout
from motion_model.network import TEXT_WIDTH, Attention, FeedForward

SCORE_WIDTH = 256


@dataclasses.dataclass(frozen=True)
class ScorerSizes:
    """How large a scorer is: the layers of its two halves and their width, in heads of 64."""

    motion_layers: int = 4
    text_layers: int = 2
    width: int = 256
    features: int = layout.width(27)
    text_width: int = TEXT_WIDTH


class ScorerLayer(nn.Module):
    """Attention across a sequence and a feed-forward block, each on its normalised input."""

    def __init__(self, width):
        super().__init__()
        self.attn = Attention(width, width, positions=True)
        self.ff = FeedForward(width)

    def forward(self, values, mask, dropout):
        drop = lambda x: functional.dropout(x, dropout) if dropout else x
        normed = functional.layer_norm(values, values.shape[-1:], eps=1e-6)
        values = values + drop(self.attn(normed, normed, mask, dropout))
        return values + drop(self.ff(functional.layer_norm(values, values.shape[-1:], eps=1e-6)))


class ScorerHalf(nn.Module):
    """Sums a sequence up as one unit vector: what its layers make of the learned first element."""

    def __init__(self, inputs, layers, width):
        super().__init__()
        self.start = nn.Parameter(torch.randn(width) * 0.02)
        self.enter = nn.Linear(inputs, width)
        self.layers = nn.ModuleList(ScorerLayer(width) for _ in range(layers))
        self.leave = nn.Linear(width, SCORE_WIDTH)

    def forward(self, inputs, mask=None, dropout=0.0):
        batch = inputs.shape[0]
        values = torch.cat([self.start.expand(batch, 1, -1), self.enter(inputs)], dim=1)
        if mask is not None:
            mask = torch.cat([torch.ones(batch, 1, dtype=torch.bool, device=mask.device), mask], dim=1)
        for layer in self.layers:
            values = layer(values, mask, dropout)
        first = functional.layer_norm(values[:, 0], values.shape[-1:], eps=1e-6)
        return functional.normalize(self.leave(first), dim=-1)


class Scorer(nn.Module):
    """The two halves. The motion half reads normalised features turned to start at heading 0 (`faced_forward`), and the
    text half the word vectors of a prompt, marks included."""

    def __init__(self, sizes=ScorerSizes()):
        super().__init__()
        self.sizes = sizes
        self.motion = ScorerHalf(sizes.features, sizes.motion_layers, sizes.width)
        self.text = ScorerHalf(sizes.text_width, sizes.text_layers, sizes.width)


def turned(features, cos, sin):
    """`features` (..., frames, numbers; in metres, not normalised) turned about the vertical by the angle whose cosine and
    sine are given (one per clip), a positive angle turning +Z towards +X."""
    bones = layout.bones_of(features.shape[-1])
    cos, sin = cos[..., None], sin[..., None]
    turned_ = features.clone()

    def turn(x, z):
        return cos * x + sin * z, cos * z - sin * x

    turned_[..., 0], turned_[..., 2] = turn(features[..., 0], features[..., 2])
    turned_[..., 3] = cos * features[..., 3] - sin * features[..., 4]
    turned_[..., 4] = sin * features[..., 3] + cos * features[..., 4]
    first, last = layout.ROOT, layout.contacts(bones).start
    x, z = features[..., first:last:3], features[..., first + 2 : last : 3]
    turned_[..., first:last:3] = cos[..., None] * x + sin[..., None] * z
    turned_[..., first + 2 : last : 3] = cos[..., None] * z - sin[..., None] * x
    return turned_


def faced_forward(features):
    """`features` (..., frames, numbers; in metres) turned so that the first frame's heading is 0."""
    heading = features[..., 0, 3:5]
    heading = heading / heading.norm(dim=-1, keepdim=True).clamp_min(1e-6)
    return turned(features, heading[..., 0], -heading[..., 1])
