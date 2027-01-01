import pathlib

import numpy as np
import pytest
from person import Person, upright
from scipy.spatial.transform import Rotation

from container import ArrayWriter, read_arrays
from gltf import Gltf, KitError
from kit_body import KitBody
from own_roaming import Palms, add_roaming
from roamed import LEVEL, about_up, seen
from roaming_file import read_roaming
from steps import RATE

DATA = pathlib.Path(__file__).resolve().parents[3] / "data/creator"
NEAR = 0.05
"""How far, in leg lengths, what an animation is turned into may be from what the animation was made of."""
GRASPS_WITHIN, FLAT_WITHIN = 0.08, 0.15
"""How far, in leg lengths, a palm may be from where it is held, and a wrist from where a flat hand has it, which a hand
in a take need not be."""
SEES_WITHIN = 0.1
"""How many seconds off a foot that skims over the ground may be seen to leave it."""


@pytest.fixture(scope="module")
def body():
    return read_arrays(DATA / "body.mdca")


@pytest.fixture(scope="module")
def palms():
    kit = KitBody(DATA)
    return Palms(kit.cage, read_arrays(DATA / "holds.mdca"), kit.rest, list(kit.names))


@pytest.fixture(scope="module")
def shipped():
    return read_arrays(DATA / "roaming.mdca")


@pytest.fixture(scope="module")
def recorded(body, shipped):
    """The first shipped part of each action, and the loops, by the names of the actions and the parts."""
    parts, _ = read_roaming(shipped, bytes(body["joints"][:, 0]).decode().split("\n"))
    return {part.action or part.name: part for part in reversed(parts) if part.action or part.loops}


class Animated(Person):
    """A person whose animations show recorded motion as it looks in the world."""

    def __init__(self, body):
        super().__init__(body, upright)
        self.leg = self.rest["upperleg01.L"][1] - self.rest["foot.L"][1]

    def way(self, motion, rounds=1):
        """Where the character of `motion` is and which way it faces, frame by frame."""
        place, heading, way = np.zeros(2), 0.0, []
        for x, turn, z in np.tile(motion.travel / RATE, (rounds, 1)):
            way.append((*place, heading))
            place = place + seen(about_up([heading]), np.array([[x, z]]))[0] * self.leg
            heading += turn
        return np.array(way), np.array([*place, heading])

    def shows(self, name, part, lifted=0.0, **extras):
        """Adds the animation `name` of what `part` has; its character ends `lifted` metres higher."""
        motion, (way, end) = part.motion, self.way(part.motion)
        rotations, pelvis = motion.rotations, motion.pelvis * self.leg
        if part.loops:
            way, rotations, pelvis = (np.concatenate([track, track[:1]]) for track in (way, rotations, pelvis))
            way[-1] = end
        turns = about_up(way[:, 2])
        places = turns.apply(pelvis + self.rest["root"] * [1.0, 0.0, 1.0]) + self.rest["root"] * [0.0, 1.0, 0.0]
        places[:, LEVEL] += way[:, :2]
        if lifted:
            leaves, lands = part.marks.frames[:2]
            share = np.clip((np.arange(len(places)) - leaves) / (lands - leaves), 0.0, 1.0)
            places[:, 1] += lifted * share * share * (3.0 - 2.0 * share)
        moving = {self.nodes[joint]: rotations[:, index] for index, joint in enumerate(self.names)}
        moving[self.nodes["root"]] = (turns * Rotation.from_quat(rotations[:, 0])).as_quat()
        times = np.arange(len(places)) / RATE
        self.file.animation(name, times, moving, {self.nodes["root"]: places}, **extras)
        return way


def added(person, body, palms, base, folder, wanted=None):
    """The parts that the animations of `person` make, and all in the file."""
    writer = ArrayWriter()
    path = person.file.write(folder / "person.glb")
    made = add_roaming(Gltf(path), body, palms, base, writer, wanted)
    writer.write(folder / "roaming.mdca")
    return made, read_roaming(read_arrays(folder / "roaming.mdca"), person.names)[0]


def assert_alike(made, meant):
    assert len(made) == len(meant)
    np.testing.assert_allclose(made.pelvis, meant.pelvis, atol=NEAR)
    np.testing.assert_allclose(made.travel[2:-2], meant.travel[2:-2], atol=0.35)
    apart = Rotation.from_quat(made.rotations[:, 1:].reshape(-1, 4)).inv() * Rotation.from_quat(
        meant.rotations[:, 1:].reshape(-1, 4)
    )
    assert np.degrees(apart.magnitude()).max() < 3.0


def test_sees_strides_as_the_character_does_that_goes_along(body, palms, shipped, recorded, tmp_path):
    loops = [part for part in recorded.values() if part.loops][:3]
    person = Animated(body)
    for index, part in enumerate(loops):
        person.shows(f"stride {index}", part, loops=True)
    made, _ = added(person, body, palms, shipped, tmp_path)
    for part, meant in zip(made, loops):
        assert (part.tag, part.loops) == ("go", True)
        assert_alike(part.motion, meant.motion)


@pytest.mark.parametrize("action", ["leap", "hop", "hop ahead"])
def test_sees_a_jump_as_the_character_does_that_makes_it(body, palms, shipped, recorded, tmp_path, action):
    person, meant = Animated(body), recorded[action]
    person.shows("mine", meant, action=action)
    (part,), _ = added(person, body, palms, shipped, tmp_path)
    assert part.action == action
    assert_alike(part.motion, meant.motion)
    np.testing.assert_allclose(part.marks.frames[:3], meant.marks.frames[:3], atol=SEES_WITHIN * RATE)
    np.testing.assert_allclose(part.marks.soles, meant.marks.soles, atol=NEAR)


def test_finds_when_a_jump_leaves_the_ground_and_lands(body, palms, shipped, tmp_path):
    person, high = Animated(body), 0.4
    stands = person.rest["root"]
    places = [stands, stands, stands + [0.0, high, 0.0], stands, stands]
    person.file.animation("mine", [0.0, 0.5, 0.8, 1.1, 1.6], places={person.nodes["root"]: places}, action="hop")
    (part,), _ = added(person, body, palms, shipped, tmp_path)
    np.testing.assert_allclose(part.marks.frames, [16, 33, 33, 47], atol=1)
    np.testing.assert_allclose(part.marks.soles, high / person.leg, atol=0.02)


@pytest.mark.parametrize("action", ["vault", "climb"])
def test_sees_the_obstacle_and_the_hands_on_it(body, palms, shipped, recorded, tmp_path, action):
    person, meant = Animated(body), recorded[action]
    marks = meant.marks
    way, _ = person.way(meant.motion)
    height = marks.height * person.leg
    front = way[marks.frames[0], 1] + marks.front * person.leg
    events = "; ".join(
        f"{hold.first / RATE:.4f} hold {side}; {hold.last / RATE:.4f} releases {side}"
        for side, hold in zip(("left", "right"), marks.holds)
        if hold
    )
    moments = (f"{frame / RATE:.4f} {what}" for frame, what in zip(marks.frames, ("leaves", "lands", "stands")))
    extras = {"action": action, "obstacleHeight": height, "obstacleFront": front}
    person.shows("mine", meant, height if action == "climb" else 0.0, events="; ".join((*moments, events)), **extras)
    (part,), _ = added(person, body, palms, shipped, tmp_path)
    assert part.marks.frames[:3] == marks.frames[:3]
    np.testing.assert_allclose(part.marks.height, marks.height, atol=0.01)
    ahead = [each.marks.front - each.motion.pelvis[marks.frames[0], 2] for each in (part, meant)]
    np.testing.assert_allclose(*ahead, atol=0.01)
    np.testing.assert_allclose(part.motion.pelvis[:, 1], meant.motion.pelvis[:, 1], atol=NEAR)
    for own, hold in zip(part.marks.holds, marks.holds):
        assert (own is None) == (hold is None)
        if hold:
            np.testing.assert_allclose(own.row(0)[:4], hold.row(0)[:4], atol=GRASPS_WITHIN)
            np.testing.assert_allclose(own.wrist, hold.wrist, atol=FLAT_WITHIN)


@pytest.mark.parametrize("action", ["rise from the front", "rise from the back"])
def test_faces_one_way_while_getting_up(body, palms, shipped, recorded, tmp_path, action):
    person, meant = Animated(body), recorded[action]
    person.shows("mine", meant, action=action)
    (part,), _ = added(person, body, palms, shipped, tmp_path)
    np.testing.assert_allclose(part.motion.travel[:, 1], 0.0, atol=1e-6)
    np.testing.assert_allclose(part.marks.frames, meant.marks.frames, atol=2)
    np.testing.assert_allclose(part.motion.pelvis[:, 1], meant.motion.pelvis[:, 1], atol=NEAR)


def test_takes_the_speed_of_a_stride_on_the_spot(body, palms, shipped, tmp_path):
    person = Animated(body)
    person.nods("walk", loops=True, metresPerSecond=1.2)
    (part,), _ = added(person, body, palms, shipped, tmp_path)
    np.testing.assert_allclose(part.motion.travel, np.tile([0.0, 0.0, 1.2 / person.leg], (30, 1)), atol=1e-3)


def test_adds_to_what_is_there_and_replaces_what_has_the_name(body, palms, shipped, recorded, tmp_path):
    before, _ = read_roaming(shipped, bytes(body["joints"][:, 0]).decode().split("\n"))
    person = Animated(body)
    person.nods(before[0].name, loops=True)
    person.nods("mine", loops=True, crouches=True)
    _, after = added(person, body, palms, shipped, tmp_path)
    assert [part.name for part in after] == [*(part.name for part in before[1:]), before[0].name, "mine"]
    assert after[-1].tag == "crouch"


@pytest.mark.parametrize(
    ("extras", "says"),
    [
        ({}, "Make it at least 1.5 seconds"),
        ({"action": "fly"}, '"fly" is no action'),
        ({"action": "hop", "loops": True}, "Leave out the property `loops`"),
        ({"action": "hop"}, "both feet never leave the ground"),
        ({"action": "rise from the back"}, "has to begin on the ground"),
        ({"action": "vault", "events": "0.3 leaves; 0.6 lands"}, "say where the obstacle is"),
        ({"action": "hop", "events": "0.6 leaves; 0.3 lands"}, "in this order"),
    ],
)
def test_says_what_is_wrong_with_an_animation(body, palms, shipped, tmp_path, extras, says):
    person = Animated(body)
    person.nods("mine", **extras)
    with pytest.raises(KitError, match=says):
        added(person, body, palms, shipped, tmp_path)


def test_wants_to_know_how_the_character_stands(body, palms, tmp_path):
    person = Animated(body)
    person.nods("mine", action="hop", events="0.3 leaves; 0.6 lands")
    with pytest.raises(KitError, match="how the character stands and walks"):
        added(person, body, palms, None, tmp_path)
