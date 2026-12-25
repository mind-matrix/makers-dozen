"""The measures of a clip and of a set of clips. Places are in metres, times in seconds."""

import numpy as np
from scipy import linalg

from motion_model import layout
from motion_model.clips import joint_places, world_rotations

FEET = ("foot.L", "toe2-1.L", "foot.R", "toe2-1.R")
"""The joints the contacts are about, in their order."""


def foot_skate(features, skeleton, seconds=layout.FRAME_SECONDS):
    """How fast feet slide across the ground while their contact is set, in metres a second, or None without contact."""
    places = joint_places(features, skeleton)[:, [skeleton.index(name) for name in FEET]]
    touching = features[:, layout.contacts(len(skeleton.names))] > 0.5
    held = touching[1:] & touching[:-1]
    speeds = np.linalg.norm(np.diff(places, axis=0)[..., [0, 2]], axis=-1) / seconds
    return float(speeds[held].mean()) if held.any() else None


def jerk(features, skeleton, seconds=layout.FRAME_SECONDS):
    """The mean size of the joints' jerk, in metres a second cubed."""
    places = joint_places(features, skeleton)
    return float(np.linalg.norm(np.diff(places, n=3, axis=0), axis=-1).mean() / seconds**3) if len(places) > 3 else 0.0


def target_error(features, asked, mask, skeleton):
    """How far the clip misses the numbers `asked` for where `mask` holds: the places in metres and the turns in
    degrees, each the worst, or None where none are asked for. Joints are where the clip's rotations put them."""
    bones = len(skeleton.names)
    features = np.array(features, dtype=np.float64)
    reached = joint_places(features, skeleton)
    reached[..., [0, 2]] -= features[:, None, [0, 2]]
    features[:, layout.positions(bones)] = reached.reshape(len(features), -1)
    places = np.zeros(mask.shape[1], dtype=bool)
    places[:3], places[layout.positions(bones)] = True, True
    off = np.abs(features - asked)
    held = mask[:, places].astype(bool)
    place = float(off[:, places][held].max()) if held.any() else None
    turned = mask[:, layout.rotations(bones)].reshape(len(mask), bones, 6).all(-1)
    if not turned.any():
        return place, None
    between = np.einsum("...ji,...jk->...ik", world_rotations(features)[turned], world_rotations(asked)[turned])
    cosines = (np.trace(between, axis1=-2, axis2=-1) - 1.0) / 2.0
    return place, float(np.degrees(np.arccos(np.clip(cosines, -1.0, 1.0))).max())


def retrieval(motions, texts, groups, size=32, random=None):
    """How often the right caption is the first, and among the first three, of `size` captions ranked by how near they
    are to a clip. `motions` and `texts` are unit vectors, one pair a row; rows of the same group count as right for
    each other and never stand against each other."""
    random = random or np.random.default_rng(0)
    groups = np.asarray(groups)
    first = third = 0
    for row, motion in enumerate(motions):
        others = np.flatnonzero(groups != groups[row])
        _, distinct = np.unique(groups[others], return_index=True)
        others = others[random.permutation(distinct)[: size - 1]]
        better = int((texts[others] @ motion > texts[row] @ motion).sum())
        first, third = first + (better < 1), third + (better < 3)
    return first / len(motions), third / len(motions)


def frechet_distance(first, second):
    """How far apart two sets of vectors are, each taken as a normal distribution (FID)."""
    mean = first.mean(0) - second.mean(0)
    one, two = np.cov(first, rowvar=False), np.cov(second, rowvar=False)
    root = np.real(linalg.sqrtm(one @ two))
    return float(mean @ mean + np.trace(one + two - 2.0 * root))


def seen_from_root(features):
    """The joints of a clip as its root sees them, one row of places a frame, whichever way it faces."""
    rows = np.asarray(features, dtype=np.float32)
    bones = layout.bones_of(rows.shape[1])
    places = rows[:, layout.positions(bones)].reshape(len(rows), bones, 3).copy()
    places[..., [0, 2]] -= places[:, :1, [0, 2]]
    heading = rows[:, 3:5] / np.linalg.norm(rows[:, 3:5], axis=1, keepdims=True).clip(1e-9)
    cos, sin = heading[:, :1], heading[:, 1:]
    x, z = places[..., 0].copy(), places[..., 2].copy()
    places[..., 0], places[..., 2] = cos * x - sin * z, sin * x + cos * z
    return places


def _least_distance(clip, other, step, between):
    """The least mean distance of the joints of `clip`, whose frames are `step` apart, from a stretch of `other` that
    starts at any `between`-th frame."""
    length = min(len(clip), (len(other) - 1) // step + 1)
    starts = np.arange(0, len(other) - (length - 1) * step, between)
    windows = other[starts[:, None] + np.arange(length) * step]
    return float(np.linalg.norm(windows - clip[:length], axis=-1).mean((1, 2)).min())


def nearest_copy(features, others, step=3, likely=40):
    """Which of `others`, each as `seen_from_root`, holds a stretch most like the clip, and the mean distance of their
    joints there in metres: near 0 for a copy, also of a part and wherever it stands. Looks at a few frames of all
    others, and at every `step`-th frame of the `likely` nearest."""
    clip = seen_from_root(features)
    rough = [_least_distance(clip[:: 5 * step], other, 5 * step, 2 * step) for other in others]
    nearest = np.argsort(rough)[:likely]
    distances = [_least_distance(clip[::step], others[index], step, step) for index in nearest]
    return int(nearest[np.argmin(distances)]), min(distances)
