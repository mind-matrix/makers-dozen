import numpy as np
import pytest

from motion_model import layout, targets

NAMES = ("root", "wrist.L", "wrist.R", "foot.L", "foot.R")
SKELETON = layout.Skeleton(NAMES, (-1, 0, 0, 0, 0), np.tile([0.0, 0.0, 0.0, 1.0], (5, 1)), np.zeros((5, 3)))
FRAMES = 90
WIDTH = layout.width(5)


def masks(pattern, count=200):
    random = np.random.default_rng(3)
    return [targets.pattern_mask(pattern, FRAMES, SKELETON, random) for _ in range(count)]


def runs(rows):
    """How often a run of true starts in `rows`."""
    return int((np.diff(np.concatenate([[False], rows]).astype(int)) == 1).sum())


def test_poses_hold_everything_but_perhaps_where_on_the_ground():
    kinds = set()
    for mask in masks(targets.POSES):
        rows = mask.any(axis=1)
        assert 1 <= rows.sum() <= 20
        without = np.delete(mask[rows], [0, 2], axis=1)
        assert without.all()
        kinds.add(bool(mask[rows][:, [0, 2]].all()))
    assert kinds == {True, False}


def test_ends_hold_a_start_or_an_end_and_leave_the_middle():
    for mask in masks(targets.ENDS):
        rows = mask[:, 1]
        assert rows.any()
        assert not rows[30 : FRAMES - 30].any()


def test_a_gap_lies_between_poses_and_lasts_up_to_three_seconds():
    for mask in masks(targets.GAP):
        rows = mask[:, 1]
        assert runs(rows) == 2
        first = int(np.argmax(rows))
        inside = ~rows[first : FRAMES - int(np.argmax(rows[::-1]))]
        assert 9 <= inside.sum() <= 88


def test_a_path_holds_the_ground_perhaps_the_heading_and_never_the_height():
    seen = set()
    for mask in masks(targets.PATH):
        columns = tuple(np.flatnonzero(mask.any(axis=0)))
        assert columns in {(0, 2), (0, 2, 3, 4)}
        seen.add((columns, bool(mask[:, 0].all())))
    assert len(seen) == 4


def test_a_limb_holds_the_place_of_one_hand_or_foot():
    places = {tuple(range(5 + 3 * bone, 8 + 3 * bone)) for bone in (1, 2, 3, 4)}
    seen = set()
    for mask in masks(targets.LIMBS):
        assert 1 <= mask.any(axis=1).sum() <= 5
        columns = tuple(np.flatnonzero(mask.any(axis=0)))
        assert columns in places or (columns[:2] == (0, 2) and columns[2:] in places)
        seen.add(columns)
    assert len(seen) == 8


def test_contacts_hold_the_four_flags_on_a_run_of_frames():
    for mask in masks(targets.CONTACTS):
        assert tuple(np.flatnonzero(mask.any(axis=0))) == tuple(range(WIDTH - 4, WIDTH))
        assert runs(mask[:, -1]) == 1


def test_a_clip_has_one_pattern_or_two():
    random = np.random.default_rng(5)
    held = [targets.draw_mask(FRAMES, SKELETON, random) for _ in range(50)]
    assert all(mask.any() for mask in held)
