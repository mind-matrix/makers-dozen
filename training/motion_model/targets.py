"""The targets the second phase of training practises: which numbers of a clip are given and have to be kept."""

import numpy as np

from motion_model import layout

ENDS, GAP, POSES, PATH, LIMBS, CONTACTS = PATTERNS = ("ends", "gap", "poses", "path", "limbs", "contacts")
MOST_END = 30
GAP_SECONDS = (0.3, 3.0)
MOST_POSES = 20
MOST_POINTS = 10
MOST_LIMB_FRAMES = 5
GROUND = [0, 2]
"""Where the body is on the ground."""
HEADING = [3, 4]
LIMB_BONES = ("wrist.L", "wrist.R", "foot.L", "foot.R")


def pattern_mask(pattern, frames, skeleton, random, seconds=layout.FRAME_SECONDS):
    """A mask (frames by numbers, true where a number is given) of one kind of targets, drawn by `random`."""
    bones = len(skeleton.names)
    mask = np.zeros((frames, layout.width(bones)), dtype=bool)
    often = random.random() < 0.5
    some = lambda most: random.choice(frames, size=random.integers(1, min(most, frames) + 1), replace=False)
    if pattern == ENDS:
        first, last = random.integers(0, min(MOST_END, frames // 2) + 1, size=2)
        first = max(first, 1) if last == 0 else first
        mask[:first] = mask[frames - last :] = True
        mask[frames - last :, GROUND] &= often
    elif pattern == GAP:
        shortest, longest = (int(round(length / seconds)) for length in GAP_SECONDS)
        length = random.integers(min(shortest, frames - 2), min(longest, frames - 2) + 1)
        start = random.integers(1, frames - length)
        around = random.integers(1, MOST_END + 1) if random.random() < 0.5 else frames
        mask[max(start - around, 0) : start + length + around] = True
        mask[start : start + length] = False
        mask[start + length :, GROUND] &= often
    elif pattern == POSES:
        mask[some(MOST_POSES)] = True
        mask[:, GROUND] &= often
    elif pattern == PATH:
        rows = np.arange(frames) if random.random() < 0.5 else some(MOST_POINTS)
        mask[np.ix_(rows, GROUND + HEADING if often else GROUND)] = True
    elif pattern == LIMBS:
        limbs = [skeleton.index(name) for name in LIMB_BONES if name in skeleton.names]
        first = layout.positions(bones).start + 3 * limbs[random.integers(len(limbs))]
        mask[np.ix_(some(MOST_LIMB_FRAMES), [*(GROUND if often else []), first, first + 1, first + 2])] = True
    elif pattern == CONTACTS:
        length = random.integers(1, frames + 1)
        start = random.integers(0, frames - length + 1)
        mask[start : start + length, layout.contacts(bones)] = True
    else:
        raise ValueError(pattern)
    return mask


def draw_mask(frames, skeleton, random):
    """The mask of one or two different patterns."""
    patterns = random.choice(PATTERNS, size=random.integers(1, 3), replace=False)
    return np.logical_or.reduce([pattern_mask(pattern, frames, skeleton, random) for pattern in patterns])
