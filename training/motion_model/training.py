"""Trains the motion network in two phases and keeps the running average of its weights."""

import copy
import dataclasses
import pathlib
import time

import numpy as np
import torch
from torch.nn import functional

from motion_model.batches import Mixture
from motion_model.losses import Body, Weights, total_loss

CHECKED = 256
"""How many clips a check looks at."""
MOMENT_SPREAD = 0.8
PROGRESS = ("step", "best", "best_step", "smooth", "lowest", "lowest_step")
DIVERGED, STOPPED, FINISHED = "diverged", "no longer improving", "finished"


@dataclasses.dataclass(frozen=True)
class Phase:
    """A stretch of training: its steps, the rate it starts and ends at, and what batches leave out. The steps between
    noise and clip to learn at are all as likely, or bell-shaped about the logit `moment_middle`."""

    steps: int
    rate: float
    last_rate: float
    dropout: float
    mixture: Mixture
    moment_middle: float | None = None


TEXT_ALONE = Phase(120_000, 2e-4, 2e-4, 0.1, Mixture(no_targets=1.0))
WITH_TARGETS = Phase(80_000, 1e-4, 1e-5, 0.0, Mixture(no_targets=0.1))


@dataclasses.dataclass(frozen=True)
class Settings:
    """How to train. `most_rising` is how many steps in a row the loss may be worse than at its best, and by how much
    (`rise`), before training counts as diverging."""

    phases: tuple = (TEXT_ALONE, WITH_TARGETS)
    batch: int = 128
    warm_up: int = 2000
    noise_width: float = 5.0
    decay: float = 0.9999
    length_weight: float = 0.1
    clip_gradient: float = 1.0
    most_frames: int = 300
    check_every: int = 1000
    patience: int = 20
    most_rising: int = 5000
    rise: float = 1.5
    half_precision: bool = False
    seed: int = 0
    weights: Weights = Weights()

    @property
    def steps(self):
        return sum(phase.steps for phase in self.phases)

    def phase_at(self, step):
        """The phase of `step` and the learning rate there."""
        first = 0
        for phase in self.phases:
            if step < first + phase.steps:
                break
            first += phase.steps
        part = (step - first) / phase.steps
        rate = phase.rate + (phase.last_rate - phase.rate) * part
        return phase, rate * min((step + 1) / self.warm_up, 1.0) if self.warm_up else rate


def noisy(clips, noise, moment, noise_width):
    """`clips` on the way from `noise` (of width 1) at the step `moment` of each."""
    at = moment[:, None, None]
    return at * clips + (1.0 - at) * noise_width * noise


def moments(count, middle, generator):
    """`count` steps between noise (0) and clip (1): all as likely, or bell-shaped about the logit `middle`."""
    if middle is None:
        return torch.rand(count, generator=generator)
    return torch.sigmoid(middle + MOMENT_SPREAD * torch.randn(count, generator=generator))


def batch_loss(network, batch, body, settings, generator, dropout, middle=None):
    """The loss of `batch` at random steps (`moments`) and its terms by name."""
    moment = moments(len(batch.clips), middle, generator)
    noise = torch.randn(batch.clips.shape, generator=generator)
    sequence, word_mask = network.words(batch.words, batch.word_mask, batch.styles)
    with torch.autocast("cpu", torch.bfloat16, enabled=settings.half_precision):
        found = network(
            noisy(batch.clips, noise, moment, settings.noise_width), moment, sequence,
            None if batch.mask is None else batch.clips, batch.mask, word_mask, batch.frames, dropout,
        )  # fmt: skip
    loss, terms = total_loss(found, batch.clips, moment, batch.frames, network, body, settings.weights)
    asked = batch.word_mask.any(1)
    if asked.any():
        inner = batch.word_mask[asked].clone()
        inner[:, 0] = False
        inner[torch.arange(len(inner)), batch.word_mask[asked].sum(1) - 1] = False
        pooled = (batch.words[asked] * inner[..., None]).sum(1) / inner.sum(1, keepdim=True).clamp_min(1)
        terms["length"] = functional.cross_entropy(network.length(pooled), batch.lengths[asked])
        loss = loss + settings.length_weight * terms["length"]
    return loss, terms


class Trainer:
    """Trains `network` on batches of `drawer`, checking it on those of `checker`. `keep(name, state)` stores a state
    and `log(entry)` takes a line for each check."""

    def __init__(self, network, skeleton, drawer, checker, settings, keep, log=print):
        self.network, self.settings, self.drawer, self.checker = network, settings, drawer, checker
        self.body, self.keep, self.log = Body(skeleton), keep, log
        self.average = copy.deepcopy(network).eval().requires_grad_(False)
        learned = [weight for weight in network.parameters() if weight.requires_grad]
        self.optimizer = torch.optim.AdamW(learned, lr=0.0)
        self.random, self.generator = np.random.default_rng(settings.seed), torch.Generator().manual_seed(settings.seed)
        # Clips of like length together, so that little of a batch is padding.
        count = len(checker.segments)
        self.checked = np.linspace(0, count - 1, min(count, CHECKED)).astype(int)
        self.checked = self.checked[np.argsort([len(checker.features[row]) for row in self.checked])]
        self.step, self.best, self.best_step, self.smooth = 0, float("inf"), 0, None
        self.lowest, self.lowest_step, self.phase = float("inf"), 0, None

    def state(self):
        """Everything needed to go on from here."""
        parts = {
            "network": self.network.state_dict(),
            "average": self.average.state_dict(),
            "optimizer": self.optimizer.state_dict(),
            "random": self.random.bit_generator.state,
            "generator": self.generator.get_state(),
        }
        return parts | {name: getattr(self, name) for name in PROGRESS}

    def restore(self, state):
        """Goes back to a `state()`."""
        self.network.load_state_dict(state["network"])
        self.average.load_state_dict(state["average"])
        self.optimizer.load_state_dict(state["optimizer"])
        self.random.bit_generator.state = state["random"]
        self.generator.set_state(state["generator"])
        for name in PROGRESS:
            setattr(self, name, state[name])
        self.phase = self.settings.phase_at(self.step - 1)[0] if self.step else None

    def check(self):
        """The loss of the averaged weights on the same clips, noise and steps every time."""
        settings = dataclasses.replace(self.settings, length_weight=0.0)
        random, generator = np.random.default_rng(1), torch.Generator().manual_seed(1)
        phase, _ = self.settings.phase_at(max(self.step - 1, 0))
        size = min(self.settings.batch, 32)
        losses = []
        with torch.no_grad():
            for rows in np.array_split(self.checked, max(len(self.checked) // size, 1)):
                batch = self.checker.batch(rows, random, dataclasses.replace(phase.mixture, no_words=0.0))
                losses.append(float(batch_loss(self.average, batch, self.body, settings, generator, 0.0)[0]))
        return float(np.mean(losses))

    def _one_step(self, phase, rate):
        batch = self.drawer.draw(self.settings.batch, self.random, phase.mixture)
        loss, terms = batch_loss(
            self.network, batch, self.body, self.settings, self.generator, phase.dropout, phase.moment_middle
        )
        value = float(loss.detach())
        if not np.isfinite(value):
            return value, terms
        for group in self.optimizer.param_groups:
            group["lr"] = rate
        self.optimizer.zero_grad(set_to_none=True)
        loss.backward()
        torch.nn.utils.clip_grad_norm_(self.optimizer.param_groups[0]["params"], self.settings.clip_gradient)
        self.optimizer.step()
        self.step += 1
        keep = min(self.settings.decay, (1.0 + self.step) / (10.0 + self.step))
        with torch.no_grad():
            for mean, weight in zip(self.average.parameters(), self.network.parameters()):
                mean.lerp_(weight, 1.0 - keep)
        return value, terms

    def _diverges(self, value):
        if not np.isfinite(value):
            return True
        self.smooth = value if self.smooth is None else 0.99 * self.smooth + 0.01 * value
        if self.smooth <= self.lowest * self.settings.rise:
            self.lowest_step = self.step
        self.lowest = min(self.lowest, self.smooth)
        return self.step - self.lowest_step >= self.settings.most_rising

    def run(self, seconds=None):
        """Trains to the end and returns how it ended, or None when `seconds` ran out first. The best averaged weights
        are kept as `best` and the last state from before the loss rose as `last`."""
        started = time.monotonic()
        while self.step < self.settings.steps:
            phase, rate = self.settings.phase_at(self.step)
            if phase is not self.phase:
                self.phase, self.best, self.best_step = phase, float("inf"), self.step
                self.lowest, self.lowest_step, self.smooth = float("inf"), self.step, None
            value, terms = self._one_step(phase, rate)
            if self._diverges(value):
                self.log({"step": self.step, "loss": value, "end": DIVERGED})
                return DIVERGED
            done = self.step == self.settings.steps
            if self.step % self.settings.check_every == 0 or done:
                score = self.check()
                if score < self.best:
                    self.best, self.best_step = score, self.step
                    self.keep("best", self.average.state_dict())
                if self.lowest_step == self.step:
                    self.keep("last", self.state())
                self.log(
                    {"step": self.step, "rate": rate, "loss": self.smooth, "check": score}
                    | {name: float(term) for name, term in terms.items()}
                    | {"minutes": (time.monotonic() - started) / 60.0}
                )
                if self.step - self.best_step >= self.settings.patience * self.settings.check_every:
                    if phase is self.settings.phases[-1]:
                        return STOPPED
                    self._skip_to_next(phase)
            if seconds is not None and time.monotonic() - started > seconds:
                self.keep("last", self.state())
                return None
        return FINISHED

    def _skip_to_next(self, phase):
        first = 0
        for each in self.settings.phases:
            first += each.steps
            if each is phase:
                break
        self.step = first


def keeper(directory):
    """Stores states as `<name>.pt` in `directory`, each whole or not at all."""
    directory = pathlib.Path(directory)
    directory.mkdir(parents=True, exist_ok=True)

    def keep(name, state):
        torch.save(state, directory / f"{name}.pt.part")
        (directory / f"{name}.pt.part").replace(directory / f"{name}.pt")

    return keep
