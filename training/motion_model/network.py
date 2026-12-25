"""The two-stage network: the root stage finds the path across the ground and the body stage everything else.

Every array is normalised, batch by frames by numbers, and every mask is 1 (or true) where something is there.
"""

import dataclasses
import math

import torch
from torch import nn
from torch.nn import functional

from motion_model import layout

ENTER_SCALE = 0.1
"""What the first weights a clip meets start as a part of: the noise is several times as wide as a clip and would drown
the words."""
HEAD_WIDTH = 64
TEXT_WIDTH = 768
TIME_WIDTH = 256
LOCAL_WIDTH = 4
LENGTH_WIDTH = 256
LENGTHS = tuple(2.0 + 0.5 * index for index in range(17))
"""The clip lengths the length head chooses from, in seconds."""


@dataclasses.dataclass(frozen=True)
class Sizes:
    """How large a network is. The body and the root stage each have layers of `width` numbers in heads of 64."""

    root_layers: int = 4
    root_width: int = 384
    body_layers: int = 8
    body_width: int = 512
    features: int = layout.width(27)
    styles: int = 0
    text_width: int = TEXT_WIDTH


def full_precision():
    """Where numbers of 32 bits are used although the rest of the network runs at 16."""
    return torch.autocast("cpu", enabled=False)


def rotated(values):
    """`values` (batch, heads, frames, 64) turned pair by pair by an angle that grows with the frame."""
    frames, size = values.shape[-2:]
    rates = 10000.0 ** (-torch.arange(0, size, 2, dtype=torch.float32, device=values.device) / size)
    angles = torch.arange(frames, dtype=torch.float32, device=values.device)[:, None] * rates
    cos, sin = angles.cos(), angles.sin()
    even, odd = values[..., 0::2], values[..., 1::2]
    return torch.stack([even * cos - odd * sin, even * sin + odd * cos], dim=-1).flatten(-2)


class Attention(nn.Module):
    """Attention from `width` numbers a frame to a sequence `source_width` wide, in heads of 64 and without biases."""

    def __init__(self, width, source_width, positions):
        super().__init__()
        self.q = nn.Linear(width, width, bias=False)
        self.k = nn.Linear(source_width, width, bias=False)
        self.v = nn.Linear(source_width, width, bias=False)
        self.o = nn.Linear(width, width, bias=False)
        self.positions = positions

    def forward(self, values, source, mask):
        split = lambda x: x.unflatten(-1, (-1, HEAD_WIDTH)).transpose(1, 2)
        q, k, v = split(self.q(values)), split(self.k(source)), split(self.v(source))
        if self.positions:
            q, k = rotated(q), rotated(k)
        with full_precision():
            found = functional.scaled_dot_product_attention(
                q.float(), k.float(), v.float(), None if mask is None else mask[:, None, None, :]
            )
        return self.o(found.transpose(1, 2).flatten(-2))


class FeedForward(nn.Module):
    """Two linear layers with a SiLU between them, four times as wide inside."""

    def __init__(self, width):
        super().__init__()
        self.first = nn.Linear(width, 4 * width)
        self.second = nn.Linear(4 * width, width)

    def forward(self, values):
        return self.second(functional.silu(self.first(values)))


class Layer(nn.Module):
    """Attention across the frames, attention to the words and a feed-forward block, each scaled and shifted by time."""

    def __init__(self, width, text_width):
        super().__init__()
        self.attn = Attention(width, width, positions=True)
        self.cross = Attention(width, text_width, positions=False)
        self.ff = FeedForward(width)
        self.mod = nn.Parameter(torch.zeros(12, width))

    def forward(self, values, frames, words, word_mask, time, dropout):
        width = values.shape[-1:]
        drop = lambda x: functional.dropout(x, dropout) if dropout else x

        def modulated(part):
            a, b, c, d = self.mod[4 * part : 4 * part + 4]
            normed = functional.layer_norm(values, width, eps=1e-6)
            return normed * (1.0 + a * time + b) + (c * time + d)

        inner = modulated(0)
        values = values + drop(self.attn(inner, inner, frames))
        values = values + drop(self.cross(modulated(1), words, word_mask))
        return values + drop(self.ff(modulated(2)))


class TimeEmbedding(nn.Module):
    """The step time, 0 to 1, as `width` numbers."""

    def __init__(self, width):
        super().__init__()
        self.first = nn.Linear(TIME_WIDTH, width)
        self.second = nn.Linear(width, width)

    def forward(self, time):
        half = TIME_WIDTH // 2
        rates = torch.exp(-math.log(10000.0) * torch.arange(half, dtype=torch.float32, device=time.device) / half)
        angles = 1000.0 * time[:, None] * rates
        waves = torch.cat([angles.cos(), angles.sin()], dim=-1)
        return self.second(functional.silu(self.first(waves)))


class Stage(nn.Module):
    """A stack of layers from `inputs` numbers a frame to `outputs`."""

    def __init__(self, inputs, outputs, layers, width, text_width):
        super().__init__()
        self.time = TimeEmbedding(width)
        self.enter = nn.Linear(inputs, width)
        with torch.no_grad():
            self.enter.weight.mul_(ENTER_SCALE)
        self.layers = nn.ModuleList(Layer(width, text_width) for _ in range(layers))
        self.leave = nn.Linear(width, outputs)

    def forward(self, inputs, frames, words, word_mask, time, dropout):
        embedded = self.time(time)[:, None]
        values = self.enter(inputs)
        for layer in self.layers:
            values = layer(values, frames, words, word_mask, embedded, dropout)
        with full_precision():
            return self.leave(functional.layer_norm(values.float(), values.shape[-1:], eps=1e-6))


class LengthHead(nn.Module):
    """How long a clip its prompt asks for: a score for each of `LENGTHS`, from the mean of the word vectors."""

    def __init__(self, text_width):
        super().__init__()
        self.first = nn.Linear(text_width, LENGTH_WIDTH)
        self.second = nn.Linear(LENGTH_WIDTH, len(LENGTHS))

    def forward(self, pooled):
        return self.second(functional.silu(self.first(pooled)))


def local_path(root, seconds, frames=None):
    """The path `root` (x, height, z, cosine and sine of the heading, in metres) as a body feels it: how fast it turns,
    moves sideways and moves forward, `seconds` a frame, and its height. The last frame repeats the rates before it;
    `frames` tells a clip's frames from the padding after them."""
    heading = root[..., 3:5]
    heading = heading / heading.norm(dim=-1, keepdim=True).clamp_min(1e-6)
    cos, sin = heading.unbind(-1)
    height = root[..., 1:2]
    if root.shape[-2] < 2:
        return torch.cat([torch.zeros_like(root[..., :3]), height], dim=-1)
    turn = torch.atan2(
        sin[..., 1:] * cos[..., :-1] - cos[..., 1:] * sin[..., :-1],
        cos[..., 1:] * cos[..., :-1] + sin[..., 1:] * sin[..., :-1],
    )
    x, z = (root[..., 1:, index] - root[..., :-1, index] for index in (0, 2))
    sideways = x * cos[..., :-1] - z * sin[..., :-1]
    forward = x * sin[..., :-1] + z * cos[..., :-1]
    rates = torch.stack([turn, sideways, forward], dim=-1) / seconds
    rates = torch.cat([rates, rates[..., -1:, :]], dim=-2)
    if frames is not None:
        last = frames & ~functional.pad(frames[..., 1:], (0, 1))
        rates = torch.where(last[..., None], functional.pad(rates[..., :-1, :], (0, 0, 1, 0)), rates)
    return torch.cat([rates, height], dim=-1)


class MotionNetwork(nn.Module):
    """Finds the finished clip in a noisy one, from the words that describe it and the numbers it has to keep.

    `mean`, `spread`, `local_scale` and `local_offset` are fixed: they normalise the features and the body stage's view
    of the path."""

    def __init__(self, sizes, seconds=layout.FRAME_SECONDS):
        super().__init__()
        self.sizes, self.seconds = sizes, seconds
        root, text = layout.ROOT, sizes.text_width
        self.root = Stage(2 * sizes.features, root, sizes.root_layers, sizes.root_width, text)
        body = sizes.features - root
        self.body = Stage(2 * body + LOCAL_WIDTH, body, sizes.body_layers, sizes.body_width, text)
        self.length = LengthHead(text)
        self.text_start = nn.Parameter(torch.randn(text) * 0.02)
        self.style_embedding = nn.Parameter(torch.randn(sizes.styles, text) * 0.02)
        self.register_buffer("mean", torch.zeros(sizes.features))
        self.register_buffer("spread", torch.ones(sizes.features))
        self.register_buffer("local_scale", torch.ones(LOCAL_WIDTH))
        self.register_buffer("local_offset", torch.zeros(LOCAL_WIDTH))

    def words(self, vectors=None, mask=None, styles=None, batch=1):
        """The sequence the layers attend to and its mask: the learned start, the word `vectors` (batch, words, 768)
        under `mask`, and the learned vector of each of `styles` (-1 for none)."""
        batch = vectors.shape[0] if vectors is not None else (styles.shape[0] if styles is not None else batch)
        start = self.text_start.expand(batch, 1, -1)
        there = torch.ones(batch, 1, dtype=torch.bool, device=start.device)
        parts, masks = [start], [there]
        if vectors is not None:
            parts.append(vectors)
            masks.append(torch.ones(vectors.shape[:2], dtype=torch.bool, device=start.device) if mask is None else mask)
        if styles is not None:
            known = styles >= 0
            parts.append((self.style_embedding[styles.clamp_min(0)] * known[:, None])[:, None])
            masks.append(known[:, None])
        return torch.cat(parts, dim=1), torch.cat(masks, dim=1)

    def forward(self, noisy, time, words, targets=None, mask=None, word_mask=None, frames=None, dropout=0.0):
        """The finished clip in `noisy` (batch, frames, features) at the step `time` (batch), given the sequence `words`
        of `words()`. Where `mask` is 1 the clip has to hold `targets`. `frames` tells the frames of each clip from
        padding.
        The root stage does not learn from the errors of the body stage, which reads its path."""
        if mask is None:
            mask = torch.zeros_like(noisy)
            given = noisy
        else:
            given = mask * targets + (1.0 - mask) * noisy
        root = layout.ROOT
        left = (1.0 - time)[:, None, None]
        if word_mask is not None and bool(word_mask.all()):
            word_mask = None
        found = self.root(torch.cat([given, mask], dim=-1), frames, words, word_mask, time, dropout)
        found = self.finished(found, given[..., :root], left)
        path = found if targets is None else mask[..., :root] * targets[..., :root] + (1.0 - mask[..., :root]) * found
        local = local_path(path.detach() * self.spread[:root] + self.mean[:root], self.seconds, frames)
        local = (local - self.local_offset) * self.local_scale
        body = self.body(
            torch.cat([given[..., root:], mask[..., root:], local], dim=-1), frames, words, word_mask, time, dropout
        )
        return torch.cat([path, self.finished(body, given[..., root:], left)], dim=-1)

    def finished(self, output, noisy, left):
        """The finished clip a stage's `output` stands for: the output itself. `noisy` is what the stage was given and
        `left` the part of the way from noise to clip that is left."""
        return output


class DirectionNetwork(MotionNetwork):
    """A network whose stages find the direction from the noise to the clip instead of the clip, to compare the two. The
    generator does not run it."""

    def finished(self, output, noisy, left):
        return noisy + left * output


def parameter_count(module):
    """How many numbers `module` learns."""
    return sum(parameter.numel() for parameter in module.parameters())
