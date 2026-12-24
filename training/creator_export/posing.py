"""The default body's joints as the recorded clips hold them."""

import numpy as np

from flesh_fit import FleshJoint


def rotations_of(turns):
    """The rotation matrices of unit quaternions with x, y, z before w."""
    x, y, z, w = np.moveaxis(turns, -1, 0)
    return np.stack([
        np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], axis=1),
        np.stack([2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], axis=1),
        np.stack([2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], axis=1),
    ], axis=1)


def flesh_joints(body):
    """The joints of `body` that only carry flesh. They are its last ones."""
    rest, parents = body["jointTemplate"].astype(np.float64), body["jointParents"].ravel()
    polynomials = body["fleshPolynomials"].astype(np.float64).reshape(len(body["fleshDrivers"]), -1, 6)
    first = len(rest) - len(polynomials)
    for joint, (drivers, polynomial) in enumerate(zip(body["fleshDrivers"].reshape(-1, 2, 2), polynomials), first):
        pairs = tuple(tuple(pair) for pair in drivers if pair[0] >= 0)
        found = FleshJoint("", parents[joint], pairs, rest[joint])
        found.coefficients = polynomial[: found.terms()]
        yield joint, found


def pose(body, motion, clip, frame):
    """The turn and the move of each joint of `body` from rest to the frame `frame` of `clip`."""
    rest, parents = body["jointTemplate"].astype(np.float64), body["jointParents"].ravel()
    recorded = np.tile([0.0, 0.0, 0.0, 1.0], (len(parents), 1))
    recorded[motion["joints"].ravel()] = motion[f"{clip}Turns"][frame].reshape(-1, 4)
    local = rotations_of(recorded / np.linalg.norm(recorded, axis=1, keepdims=True))
    turns, places = np.empty_like(local), np.empty((len(parents), 3))
    for joint, parent in enumerate(parents):
        if parent < 0:
            turns[joint], places[joint] = local[joint], rest[joint]
            continue
        turns[joint] = turns[parent] @ local[joint]
        places[joint] = places[parent] + turns[parent] @ (rest[joint] - rest[parent])
    moves = places - np.einsum("jab,jb->ja", turns, rest)
    for joint, flesh in flesh_joints(body):
        carried, moved = flesh.posed(turns[None], moves[None])
        turns[joint], moves[joint] = carried[0], moved[0]
    return turns, moves
