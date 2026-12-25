import json

import numpy as np
import pytest
import torch

from motion_model import layout, measures
from motion_model.clips import clip_json, joint_places
from motion_model.scorer import turned

NAMES = ("root", "foot.L", "toe2-1.L", "foot.R", "toe2-1.R")
OFFSETS = np.array([[0.0, 0.0, 0.0], [0.1, -0.9, 0.0], [0.0, 0.0, 0.15], [-0.1, -0.9, 0.0], [0.0, 0.0, 0.15]])
SKELETON = layout.Skeleton(NAMES, (-1, 0, 1, 0, 3), np.tile([0.0, 0.0, 0.0, 1.0], (5, 1)), OFFSETS)
WIDTH = layout.width(5)


def about_y(angle):
    cos, sin = np.cos(angle), np.sin(angle)
    return np.array([[cos, 0.0, sin], [0.0, 1.0, 0.0], [-sin, 0.0, cos]])


def clip(place=lambda time: 0.0, heading=lambda time: 0.0, frames=40, contacts=1.0):
    """A stiff body that is `place(time)` metres along z and turned by `heading(time)`."""
    rows = np.zeros((frames, WIDTH))
    reach = np.array([OFFSETS[0], OFFSETS[1], OFFSETS[1] + OFFSETS[2], OFFSETS[3], OFFSETS[3] + OFFSETS[4]])
    for frame in range(frames):
        turn = about_y(heading(frame / 30.0))
        rows[frame, :5] = 0.0, 0.9, place(frame / 30.0), np.cos(heading(frame / 30.0)), np.sin(heading(frame / 30.0))
        rows[frame, layout.positions(5)] = (reach @ turn.T + [0.0, 0.9, 0.0]).ravel()
        rows[frame, layout.rotations(5)] = np.tile(turn[:, :2].T.ravel(), 5)
        rows[frame, layout.contacts(5)] = contacts
    return rows


def test_joints_are_where_the_rotations_put_them():
    places = joint_places(clip(lambda time: 2.0 * time, lambda time: np.pi / 2.0), SKELETON)
    assert np.allclose(places[30], [[0, 0.9, 2.0], [0, 0, 1.9], [0.15, 0, 1.9], [0, 0, 2.1], [0.15, 0, 2.1]], atol=1e-9)


def test_a_clip_file_holds_the_rotations_relative_to_the_parent():
    written = json.loads(json.dumps(clip_json(clip(heading=lambda time: 0.5), SKELETON, "a", {"source": "s"})))
    assert len(written["rootPositions"]) == 40
    assert np.allclose(written["rotations"][3][:4], [0.0, np.sin(0.25), 0.0, np.cos(0.25)])
    assert np.allclose(written["rotations"][3][4:], np.tile([0.0, 0.0, 0.0, 1.0], 4))
    assert written["contacts"][0] == [True] * 4


def test_feet_skate_at_the_speed_they_slide_in_contact():
    assert np.isclose(measures.foot_skate(clip(lambda time: 0.3 * time), SKELETON), 0.3)
    assert measures.foot_skate(clip(contacts=0.0), SKELETON) is None


def test_jerk_is_the_third_change_of_the_places():
    assert np.isclose(measures.jerk(clip(lambda time: 4.0 * time**3), SKELETON), 24.0, rtol=1e-6)
    assert measures.jerk(clip(lambda time: 3.0 * time**2), SKELETON) < 1e-6


def test_target_error_counts_only_what_was_asked_for():
    asked, found = clip(), clip()
    mask = np.zeros_like(asked)
    mask[5] = 1.0
    found[5, 0] += 0.04
    found[7, 0] += 9.0
    turn = about_y(np.radians(3.0))
    found[5, layout.rotations(5)][6:12] = 0.0
    start = layout.rotations(5).start
    found[5, start + 6 : start + 12] = turn[:, :2].T.ravel()
    place, angle = measures.target_error(found, asked, mask, SKELETON)
    assert np.isclose(place, 0.04)
    assert np.isclose(angle, 3.0)
    mask[:] = 0.0
    mask[5, 0] = 1.0
    assert measures.target_error(found, asked, mask, SKELETON)[1] is None


def test_retrieval_ranks_the_right_caption_among_others():
    # Clip 0 is nearest to its own text; clip 1 has one better text; clip 2 has two.
    texts = np.eye(3)
    motions = np.array([[0.9, 0.3, 0.1], [0.8, 0.5, 0.1], [0.8, 0.5, 0.2]])
    first, third = measures.retrieval(motions, texts, ["a", "b", "c"], size=3)
    assert np.isclose(first, 1.0 / 3.0)
    assert np.isclose(third, 1.0)
    # The same caption twice never counts against itself.
    first, _ = measures.retrieval(motions[:2], texts[:2], ["a", "a"], size=2)
    assert first == 1.0


def test_frechet_distance_of_two_normal_sets():
    random = np.random.default_rng(0)
    points = random.normal(size=(500, 2))
    points = (points - points.mean(0)) @ np.linalg.inv(np.linalg.cholesky(np.cov(points, rowvar=False)).T)
    # Means 5 apart, spreads 1 and 3 on both axes: 25 + 2 * (1 - 3) ** 2.
    assert np.isclose(measures.frechet_distance(points, 3.0 * points + [3.0, 4.0]), 33.0)


def lively(seed):
    random = np.random.default_rng(seed)
    rates = random.uniform(0.5, 3.0, 2)
    rows = clip(lambda time: rates[0] * time, lambda time: rates[1] * time, frames=90)
    wave = np.sin(np.arange(90)[:, None] / 30.0 * random.uniform(2.0, 8.0, 12) + random.uniform(0.0, 6.0, 12))
    rows[:, layout.positions(5).start + 3 : layout.positions(5).stop] += 0.2 * wave
    return rows


def test_a_slightly_changed_part_of_a_training_clip_is_found_as_a_copy():
    others = [lively(seed) for seed in range(6)]
    seen = [measures.seen_from_root(each) for each in others]
    noise = np.random.default_rng(9).normal(0.0, 0.005, (45, WIDTH))
    part = torch.tensor(others[4][18:63] + noise)
    moved = turned(part, torch.tensor(np.cos(1.0)), torch.tensor(np.sin(1.0))).numpy()
    index, distance = measures.nearest_copy(moved, seen)
    assert index == 4
    assert distance < 0.02
    assert measures.nearest_copy(lively(77)[:45], seen)[1] > 0.05


@pytest.mark.parametrize("frames", [20, 90])
def test_a_clip_longer_than_a_training_clip_is_compared_with_all_of_it(frames):
    assert measures.nearest_copy(lively(2), [measures.seen_from_root(lively(2)[:frames])])[1] < 1e-6
