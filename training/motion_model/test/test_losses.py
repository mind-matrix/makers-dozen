import numpy as np
import torch

from motion_model import layout, losses
from motion_model.network import MotionNetwork, Sizes

NAMES = ("root", "foot.L", "toe2-1.L", "foot.R", "toe2-1.R")
OFFSETS = np.array([[0.0, 0.0, 0.0], [0.1, -0.9, 0.0], [0.0, 0.0, 0.15], [-0.1, -0.9, 0.0], [0.0, 0.0, 0.15]])
SKELETON = layout.Skeleton(NAMES, (-1, 0, 1, 0, 3), np.tile([0.0, 0.0, 0.0, 1.0], (5, 1)), OFFSETS)
BODY = losses.Body(SKELETON)
WIDTH = layout.width(5)
FRAMES = 6
THERE = torch.ones(1, FRAMES, dtype=torch.bool)


def about_y(angle):
    cos, sin = np.cos(angle), np.sin(angle)
    return np.array([[cos, 0.0, sin], [0.0, 1.0, 0.0], [-sin, 0.0, cos]])


def clip(speed=0.0, turning=0.0, contacts=1.0):
    """A stiff body that slides forward and turns about the vertical, in metres a second and radians a second."""
    rows = np.zeros((FRAMES, WIDTH))
    for frame in range(FRAMES):
        time = frame / 30.0
        turn = about_y(turning * time)
        reach = [np.zeros(3), OFFSETS[1], OFFSETS[1] + OFFSETS[2], OFFSETS[3], OFFSETS[3] + OFFSETS[4]]
        rows[frame, [1, 2]] = 0.9, speed * time
        rows[frame, layout.positions(5)] = np.concatenate([[0.0, 0.9, 0.0] + turn @ place for place in reach])
        rows[frame, layout.rotations(5)] = np.tile(turn[:, :2].T.ravel(), 5)
        rows[frame, layout.contacts(5)] = contacts
    return torch.tensor(rows, dtype=torch.float32)[None]


def terms(found, real):
    network = MotionNetwork(
        Sizes(root_layers=1, root_width=64, body_layers=1, body_width=64, features=WIDTH, text_width=8)
    )
    return {name: float(value) for name, value in losses.body_losses(found, real, network, BODY, THERE).items()}


def test_a_real_clip_loses_nothing():
    assert max(terms(clip(turning=2.0, contacts=0.0), clip(turning=2.0, contacts=0.0)).values()) < 1e-6


def test_the_step_error_is_divided_by_what_is_left_of_the_way():
    real = torch.zeros(1, FRAMES, WIDTH)
    loss = lambda time: float(losses.clip_loss(real + 0.1, real, torch.tensor([time]), THERE))
    assert np.isclose(loss(0.0), 0.01)
    assert np.isclose(loss(0.8), 0.25)
    assert np.isclose(loss(0.99), 4.0)


def test_frames_after_a_clip_do_not_count():
    real = torch.zeros(1, FRAMES, WIDTH)
    found = real.clone()
    found[:, 3:] = 7.0
    frames = THERE.clone()
    frames[:, 3:] = False
    assert float(losses.clip_loss(found, real, torch.tensor([0.0]), frames)) == 0.0


def test_moved_joints_disagree_with_the_rotations_alone():
    real = clip()
    found = real.clone()
    found[..., layout.positions(5).start + 3 * 1 + 1] += 0.3
    lost = terms(found, real)
    # One number of 15 is 0.3 m off.
    assert np.isclose(lost["agreement"], 0.09 / 15.0)
    assert lost["joints"] < 1e-9 and lost["turning"] < 1e-9


def test_a_joint_that_turns_too_fast_is_measured_in_radians_a_frame():
    lost = terms(clip(turning=0.5, contacts=0.0), clip(contacts=0.0))
    # One of the three axes is off by 0.5 rad/s for every bone; Huber's loss halves the square.
    assert np.isclose(lost["turning"], 0.5 * (0.5 / 30.0) ** 2 / 3.0, rtol=1e-3)


def test_feet_in_contact_have_to_stay_still():
    lost = terms(clip(speed=0.6), clip())
    # One of the three axes moves at 0.6 m/s.
    assert np.isclose(lost["contact"], (0.6 / 30.0) ** 2 / 3.0, rtol=1e-3)
    assert terms(clip(speed=0.6, contacts=0.0), clip(contacts=0.0))["contact"] == 0.0


def test_rotations_are_the_nearest_true_ones():
    turn = about_y(0.7)
    columns = torch.tensor(np.concatenate([turn[:, 0] * 2.0, turn[:, 1] * 0.5 + 0.1 * turn[:, 0]]), dtype=torch.float32)
    assert np.allclose(losses.true_rotations(columns).numpy(), turn, atol=1e-6)
