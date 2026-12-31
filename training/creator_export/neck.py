"""How the neck follows the head, and what a recorded head is off by when the person looks ahead."""

from scipy.spatial.transform import Rotation, Slerp

NECK = {"neck01": 0.2, "neck02": 0.45, "neck03": 0.75, "head": 1.0}
"""How far each joint has turned from the chest to the head."""
HEAD_PITCH = 2.5
"""How far down people look who look ahead, in degrees."""


def set_neck(turns, head):
    """Has the head turn as `head` in the world, and the neck lead there from the chest."""
    way = Slerp([0.0, 1.0], Rotation.concatenate([turns["spine01"], head]))
    for name, share in NECK.items():
        turns[name] = way(share)


def level_head(heads):
    """What makes a head look ahead on average that turns as `heads`, seen from whoever it belongs to."""
    return heads.mean().inv() * Rotation.from_euler("x", HEAD_PITCH, degrees=True)
