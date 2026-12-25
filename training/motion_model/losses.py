"""What training holds the network to: the clip itself and the body its numbers describe."""

import dataclasses

import torch
from torch.nn import functional

from motion_model import layout

LEAST_LEFT = 0.05
"""The least part of the way to the finished clip that a step's error is divided by."""
FEET = ("foot.L", "toe2-1.L", "foot.R", "toe2-1.R")
"""The joints the contacts are about, in their order."""


@dataclasses.dataclass(frozen=True)
class Weights:
    """How much each term beside the clip itself counts: joints where the real ones are, rotations that agree with the
    positions, joints that turn as much from frame to frame as the real ones do, and feet in contact that stay still,
    in metres a frame."""

    joints: float = 1.0
    agreement: float = 0.5
    turning: float = 1.0
    contact: float = 1.0


def true_rotations(columns):
    """The rotations (..., 3, 3) nearest to the first two `columns` (..., 6) in the way of Gram and Schmidt."""
    first = functional.normalize(columns[..., :3], dim=-1, eps=1e-6)
    second = columns[..., 3:]
    second = functional.normalize(second - (first * second).sum(-1, keepdim=True) * first, dim=-1, eps=1e-6)
    return torch.stack([first, second, torch.linalg.cross(first, second, dim=-1)], dim=-1)


def turns_between(rotations):
    """How each bone turns from frame to frame in `rotations` (batch, frames, bones, 3, 3), as rotation vectors."""
    step = rotations[:, :-1].transpose(-1, -2) @ rotations[:, 1:]
    axis = 0.5 * torch.stack(
        [step[..., 2, 1] - step[..., 1, 2], step[..., 0, 2] - step[..., 2, 0], step[..., 1, 0] - step[..., 0, 1]],
        dim=-1,
    )
    sine = (axis.square().sum(-1) + 1e-12).sqrt()
    cosine = 0.5 * (step.diagonal(dim1=-2, dim2=-1).sum(-1) - 1.0)
    return axis * (torch.atan2(sine, cosine) / sine)[..., None]


class Body:
    """Forward kinematics on a skeleton from the bones' rotations in the world."""

    def __init__(self, skeleton):
        self.parents = skeleton.parents
        self.offsets = torch.tensor(skeleton.rest_offsets, dtype=torch.float32)
        self.feet = [skeleton.index(name) for name in FEET]

    def joints(self, rotations, root):
        """Where each joint is, given the bones' world `rotations` (..., bones, 3, 3) and the `root` joint's place."""
        reached = torch.einsum("...ij,...j->...i", rotations[..., list(self.parents[1:]), :, :], self.offsets[1:])
        places = [root]
        for bone, parent in enumerate(self.parents[1:]):
            places.append(places[parent] + reached[..., bone, :])
        return torch.stack(places, dim=-2)


def masked_mean(values, frames):
    """The mean of `values` (batch, frames, ...) over the frames that are there."""
    values = values.flatten(2).mean(-1) if values.dim() > 2 else values
    return (values * frames).sum() / frames.sum().clamp_min(1)


def clip_loss(found, real, time, frames):
    """The squared error of the way to the finished clip that `found` implies, at the step `time` of each clip."""
    left = (1.0 - time).clamp_min(LEAST_LEFT)[:, None, None]
    return masked_mean(((found - real) / left).square(), frames)


def body_losses(found, real, network, body, frames):
    """The four other terms, by the names in `Weights`. `found` and `real` are normalised."""
    bones = layout.bones_of(found.shape[-1])
    spread, mean = network.spread, network.mean
    clip, truth = found * spread + mean, real * spread + mean
    at, turn = layout.positions(bones), layout.rotations(bones)
    place = lambda values: values[..., at].unflatten(-1, (bones, 3))
    rotate = lambda values: true_rotations(values[..., turn].unflatten(-1, (bones, 6)))
    size = place(spread)
    places, real_places = place(clip), place(truth)
    rotations = rotate(clip)
    reached = body.joints(rotations, real_places[..., 0, :])
    own = reached - real_places[..., :1, :] + places[..., :1, :]
    losses = {
        "joints": masked_mean(((reached - real_places) / size).square(), frames),
        "agreement": masked_mean(((own - places) / size).square(), frames),
    }
    pairs, triples = frames[:, 1:], frames[:, 2:]
    turning, real_turning = (turns_between(value) for value in (rotations, rotate(truth)))
    speed = functional.huber_loss(turning, real_turning, reduction="none")
    change = functional.huber_loss(turning.diff(dim=1), real_turning.diff(dim=1), reduction="none")
    losses["turning"] = masked_mean(speed, pairs) + masked_mean(change, triples)
    path = torch.stack([clip[..., 0], torch.zeros_like(clip[..., 0]), clip[..., 2]], dim=-1)[..., None, :]
    feet = (own + path)[..., body.feet, :]
    touching = truth[..., layout.contacts(bones)]
    held = ((touching[:, 1:] > 0.5) & (touching[:, :-1] > 0.5))[..., None]
    losses["contact"] = masked_mean(feet.diff(dim=1).square() * held, pairs)
    return losses


def total_loss(found, real, time, frames, network, body, weights):
    """The loss and its terms by name, before they are weighted."""
    terms = {"clip": clip_loss(found, real, time, frames)} | body_losses(found, real, network, body, frames)
    return terms["clip"] + sum(getattr(weights, name) * terms[name] for name in dataclasses.asdict(weights)), terms
