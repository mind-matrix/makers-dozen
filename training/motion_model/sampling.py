"""Turns noise into a clip: the noise schedule, guidance and the solver's steps (UniPC of the second order)."""

import dataclasses

import numpy as np
import torch


@dataclasses.dataclass(frozen=True)
class Guidance:
    """How far a clip is pushed towards its words and towards its targets."""

    text: float = 2.0
    target: float = 2.0


@dataclasses.dataclass
class Condition:
    """What one clip is asked for: word vectors (words, 768), a style's index, and targets with their mask (frames by
    features, normalised)."""

    words: torch.Tensor | None = None
    style: int | None = None
    targets: torch.Tensor | None = None
    mask: torch.Tensor | None = None


def guided(network, noisy, time, condition, guidance):
    """The finished clip `network` sees in `noisy` (frames by features) at `time`, pushed by `guidance` and with the
    targets written in."""
    batch, at = noisy[None], torch.tensor([time], dtype=torch.float32)

    def run(words=None, style=None, targets=None, mask=None):
        sequence, _ = network.words(
            None if words is None else words[None], None, None if style is None else torch.tensor([style])
        )
        held = (None, None) if mask is None else (targets[None], mask[None])
        return network(batch, at, sequence, *held)[0]

    found = nothing = run()
    if condition.words is not None or condition.style is not None:
        found = found + guidance.text * (run(condition.words, condition.style) - nothing)
    if condition.mask is not None:
        found = found + guidance.target * (run(None, None, condition.targets, condition.mask) - nothing)
        found = condition.mask * condition.targets + (1.0 - condition.mask) * found
    return found


def solve(predict, noise, steps, noise_width):
    """The clip that `predict(x, time)` leads to from `noise` (of width 1) in `steps` steps."""
    times = np.arange(steps + 1) / steps
    signal, spread = times, (1.0 - times) * noise_width
    with np.errstate(divide="ignore"):
        ratio = np.log(signal) - np.log(spread)
    points, found = [noise_width * noise], []

    def corrected(step):
        before = step - 1
        gap = ratio[step] - ratio[before]
        growth = np.expm1(-gap)
        change = found[step] - found[before]
        point = float(spread[step] / spread[before]) * points[before] - float(signal[step] * growth) * found[before]
        if before < 2:
            return point - float(signal[step] * growth * 0.5) * change
        r = (ratio[before - 1] - ratio[before]) / gap
        second = growth / -gap - 1.0
        third = second / -gap - 0.5
        first_moment, second_moment = second / growth, 2.0 * third / growth
        older = (first_moment - second_moment) / (1.0 - r)
        newer = first_moment - older
        bend = float(older / r) * (found[before - 1] - found[before]) + float(newer) * change
        return point - float(signal[step] * growth) * bend

    def predicted(step):
        gap = ratio[step + 1] - ratio[step]
        growth = np.expm1(-gap)
        point = float(spread[step + 1] / spread[step]) * points[step] - float(signal[step + 1] * growth) * found[step]
        if step < 2:
            return point
        r = (ratio[step - 1] - ratio[step]) / gap
        return point - float(signal[step + 1] * growth * 0.5 / r) * (found[step - 1] - found[step])

    for step in range(steps):
        found.append(predict(points[step], float(times[step])))
        if step == steps - 1:
            return found[step]
        if step >= 1:
            points[step] = corrected(step)
        points.append(predicted(step))


def sample(network, noise, condition=None, guidance=None, steps=16, noise_width=5.0):
    """The clip (frames by features, normalised) `network` makes from `noise` of width 1 under `condition`."""
    condition, guidance = condition or Condition(), guidance or Guidance()
    with torch.no_grad():
        return solve(lambda x, time: guided(network, x, time, condition, guidance), noise, steps, noise_width)
