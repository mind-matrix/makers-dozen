"""Turns of bones and the axes they are given about: x to the left, y up and z ahead."""

import numpy as np
from scipy.spatial.transform import Rotation, Slerp

UP = np.array([0.0, 1.0, 0.0])
FRONT = np.array([0.0, 0.0, 1.0])


def unit(vector):
    return vector / np.linalg.norm(vector)


def frame(along, across):
    """The rotation whose columns are `along`, `across` made perpendicular to it, and their cross product."""
    along = unit(along)
    across = unit(across - along * (across @ along))
    return np.stack([along, across, np.cross(along, across)], axis=1)


def between(source, target):
    """The rotation that takes a frame's rows from `source` to `target`, each a pair of directions."""
    return Rotation.from_matrix(frame(*target) @ frame(*source).T)


def shortest(source, target):
    axis = np.cross(source, target)
    length = np.linalg.norm(axis)
    if length < 1e-9:
        return Rotation.identity()
    return Rotation.from_rotvec(axis / length * np.arctan2(length, source @ target))


def average(turns):
    return turns[0] if len(turns) == 1 else Slerp([0.0, 1.0], Rotation.concatenate(turns))(0.5)


def twist_about(turn, axis):
    x, y, z, w = turn.as_quat()
    along = np.array([x, y, z]) @ axis
    length = np.hypot(along, w)
    return Rotation.identity() if length < 1e-6 else Rotation.from_quat([*(axis * along / length), w / length])


def twists_about(turns, axis):
    """`twist_about` for each of many turns."""
    x, y, z, w = turns.as_quat().T
    along = np.stack([x, y, z], axis=1) @ axis
    return Rotation.from_quat(np.concatenate([np.outer(along, axis), w[:, None]], axis=1) + [0.0, 0.0, 0.0, 1e-12])


def part(turn, share):
    return Rotation.from_rotvec(turn.as_rotvec() * share)


def shares(turns, share):
    """`part` for each of many turns."""
    return Rotation.from_rotvec(turns.as_rotvec() * share)


def level(turn):
    """`turn` without what tilts it."""
    return shortest(turn.apply(UP), UP) * turn


def unrolled(turn):
    """`turn` without what lifts one side of a foot."""
    across = turn.apply([1.0, 0.0, 0.0])
    return shortest(across, unit(across * [1.0, 0.0, 1.0])) * turn


def towards(turn, goal, share):
    return Slerp([0.0, 1.0], Rotation.concatenate([turn, goal]))(np.clip(share, 0.0, 1.0))
