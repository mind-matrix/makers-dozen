import pathlib

import numpy as np
import pytest

from container import read_arrays
from generated import RigMap, read_made
from generated_parts import KINDS, PartMaker
from moves import Poser
from roaming_file import read_roaming

ROOT = pathlib.Path(__file__).resolve().parents[3]
OVER_OR_ONTO = ("vault", "climb")
NEAR = 2e-3


@pytest.fixture(scope="module")
def body():
    return read_arrays(ROOT / "data/creator/body.mdca")


@pytest.fixture(scope="module")
def made():
    return read_made(read_arrays(ROOT / "data/motion/generated.mdca"))


@pytest.fixture(scope="module")
def shipped(body):
    names = bytes(body["joints"][:, 0]).decode().split("\n")
    parts, _ = read_roaming(read_arrays(ROOT / "data/creator/roaming.mdca"), names)
    return {part.name: part for part in parts}


@pytest.fixture(scope="module")
def maker(body, made):
    poser = Poser(ROOT / "data/creator")
    muscles = bytes(body["muscles"][:, 0]).decode().split("\n")
    return PartMaker(RigMap(poser.retargeter, made[0]), poser, muscles)


@pytest.fixture(scope="module")
def getting_past(made, shipped):
    """What the takes that get over or onto something tell, and their parts."""
    return [(take.about, shipped[take.about["name"]]) for take in made[1] if "height" in take.about]


def test_every_take_has_a_name_of_its_own_and_is_of_a_known_kind(made):
    names = [take.about["name"] for take in made[1]]

    assert len(set(names)) == len(names)
    assert {take.about["kind"] for take in made[1]} == set(KINDS)


def test_every_take_is_shipped(made, shipped):
    assert {take.about["name"] for take in made[1]} <= set(shipped)


@pytest.mark.parametrize("kind", KINDS)
def test_the_shipped_part_is_what_the_take_is_made_into(made, shipped, maker, kind):
    take = next(take for take in made[1] if take.about["kind"] == kind)

    part, meant = maker.part(take), shipped[take.about["name"]]

    assert (part.tag, part.loops, part.action) == (meant.tag, meant.loops, meant.action)
    np.testing.assert_allclose(part.motion.pelvis, meant.motion.pelvis, atol=NEAR)
    np.testing.assert_allclose(part.motion.ankles, meant.motion.ankles, atol=NEAR)
    np.testing.assert_allclose(part.motion.travel, meant.motion.travel, atol=NEAR * 30)
    if part.marks:
        assert part.marks.frames == meant.marks.frames
        np.testing.assert_allclose(part.marks.soles, meant.marks.soles, atol=NEAR)


def test_hands_are_on_what_they_hold_while_no_foot_is_on_the_ground(getting_past):
    for about, part in getting_past:
        for side, hold in zip("LR", part.marks.holds):
            assert (hold is not None) == (side in about.get("hands", "")), about["name"]
            if hold:
                leaves, lands = part.marks.frames[:2]
                assert hold.first < lands and hold.last > leaves, about["name"]
                assert hold.beyond > 0.0 or about["kind"] != "climb", about["name"]


def test_each_side_holds_with_its_own_hand(getting_past):
    for about, part in getting_past:
        for sign, hold in zip((1.0, -1.0), part.marks.holds):
            assert hold is None or sign * hold.across > 0.0, about["name"]


def test_knows_how_high_the_obstacle_is(getting_past, made):
    for about, part in getting_past:
        np.testing.assert_allclose(part.marks.height, about["height"] / made[0].leg, atol=1e-3)


def test_somebody_who_climbs_is_as_high_over_the_top_in_the_end_as_over_the_ground_before(getting_past):
    for about, part in getting_past:
        if about["kind"] in ("climb", "step up"):
            pelvis = part.motion.pelvis[:, 1]
            assert abs(pelvis[-1] - pelvis[0]) < 0.15, about["name"]
