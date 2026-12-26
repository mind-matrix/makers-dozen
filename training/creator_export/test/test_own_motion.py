import pathlib

import numpy as np
import pytest
from gltf_builder import GltfBuilder
from scipy.spatial.transform import Rotation

from container import ArrayWriter, read_arrays
from gltf import Gltf, KitError
from own_motion import read_events, write_motion
from steps import RATE

DATA = pathlib.Path(__file__).resolve().parents[3] / "data/creator"
SECONDS = 1.0
FRAMES = round(SECONDS * RATE) + 1
BENT = 40.0


@pytest.fixture(scope="module")
def body():
    return read_arrays(DATA / "body.mdca")


class Person:
    """The creator's skeleton in a glTF file whose bones lie in the turns `lying` at rest, by their names."""

    def __init__(self, body, lying):
        self.file = GltfBuilder()
        self.names = bytes(body["joints"][:, 0]).decode().split("\n")
        self.nodes, self.locals, whole = {}, {}, []
        parents, places = body["jointParents"][:, 0].astype(int), body["jointTemplate"].astype(float)
        for index, name in enumerate(self.names):
            turn = lying(index)
            parent = parents[index]
            above = whole[parent] if parent >= 0 else Rotation.identity()
            place = above.inv().apply(places[index] - (places[parent] if parent >= 0 else 0.0))
            self.locals[name] = above.inv() * turn
            whole.append(turn)
            above = self.nodes[self.names[parent]] if parent >= 0 else None
            self.nodes[name] = self.file.node(name, above, place, self.locals[name])
        self.whole = dict(zip(self.names, whole))

    def bend(self, joint, degrees):
        """The turn of the node of `joint` that bends it by `degrees` around the world's x axis."""
        own = self.whole[joint]
        around = own.inv() * Rotation.from_euler("x", degrees, degrees=True) * own
        return (self.locals[joint] * around).as_quat()

    def nods(self, name, joint="neck01", **extras):
        """Adds the clip `name`, in which `joint` bends to `BENT` and back."""
        keys = [self.bend(joint, degrees) for degrees in (0.0, BENT, 0.0)]
        self.file.animation(name, [0.0, SECONDS / 2, SECONDS], {self.nodes[joint]: keys}, **extras)


def upright(_):
    return Rotation.identity()


def along_their_bones(index):
    return Rotation.random(random_state=index)


def converted(person, body, folder, **options):
    path = person.file.write(folder / "person.glb")
    writer = ArrayWriter()
    write_motion(Gltf(path), body, writer, **options)
    writer.write(folder / "person.mdca")
    return read_arrays(folder / "person.mdca")


def bends(arrays, clip, joint, names):
    """How far `joint` is turned from rest at every frame of `clip`, in degrees."""
    used = arrays["joints"][:, 0].tolist()
    turns = arrays[f"{clip}Turns"].reshape(FRAMES, len(used), 4)[:, used.index(names.index(joint))]
    return np.degrees(Rotation.from_quat(turns).as_rotvec())


@pytest.mark.parametrize("lying", [upright, along_their_bones])
def test_turns_joints_as_the_animation_does_however_their_bones_lie(body, tmp_path, lying):
    person = Person(body, lying)
    person.nods("nod", joint="lowerarm01.L")
    turned = bends(converted(person, body, tmp_path), "nod", "lowerarm01.L", person.names)
    np.testing.assert_allclose(np.linalg.norm(turned[FRAMES // 2]), BENT, atol=1.0)
    np.testing.assert_allclose(turned[[0, -1]], 0.0, atol=0.1)


def test_keeps_a_standing_person_on_the_floor(body, tmp_path):
    person = Person(body, along_their_bones)
    person.nods("nod")
    arrays = converted(person, body, tmp_path)
    np.testing.assert_allclose(arrays["nodPelvis"], 0.0, atol=1e-4)
    np.testing.assert_allclose(arrays["nodAnkles"][:, [1, 4]], 0.0, atol=0.01)


def test_takes_what_a_clip_does_from_its_extras(body, tmp_path):
    person = Person(body, upright)
    person.nods("nod", loops=True, events="0.25 free right; 0.75 guard right; 0.5 grab cup")
    arrays = converted(person, body, tmp_path)
    assert arrays["loops"].tolist() == [[1]]
    assert bytes(arrays["nodEvents"][:, 0]).decode().split("\n") == ["free\tright", "grab\tcup", "guard\tright"]
    np.testing.assert_allclose(arrays["nodEventTimes"][:, 0], [0.25, 0.5, 0.75])
    np.testing.assert_allclose(arrays["nodFree"][[0, FRAMES // 2, FRAMES - 1]], [[0, 0], [0, 1], [0, 0]], atol=1e-6)


def test_takes_the_speed_of_a_clip_that_walks_away(body, tmp_path):
    person = Person(body, upright)
    root = person.nodes["root"]
    start = np.array(person.file.json["nodes"][root]["translation"])
    person.file.animation("walk", [0.0, SECONDS], places={root: [start, start + [0.0, 0.0, 1.2]]}, loops=True)
    arrays = converted(person, body, tmp_path)
    places = dict(zip(person.names, body["jointTemplate"]))
    leg = places["upperleg01.L"][1] - places["foot.L"][1]
    np.testing.assert_allclose(arrays["walkSpeed"][0, 0] * leg, 1.2, rtol=1e-3)
    np.testing.assert_allclose(arrays["walkPelvis"], 0.0, atol=1e-4)


def test_takes_only_the_clips_asked_for(body, tmp_path):
    person = Person(body, upright)
    person.nods("yes")
    person.nods("no")
    arrays = converted(person, body, tmp_path, wanted=["no"])
    assert bytes(arrays["clips"][:, 0]).decode() == "no"


def test_holds_joints_back_within_a_persons_limits(body, tmp_path, capsys):
    person = Person(body, upright)
    turn = [person.bend("lowerleg01.L", degrees) for degrees in (0.0, -90.0, 0.0)]
    person.file.animation("kick", [0.0, SECONDS / 2, SECONDS], {person.nodes["lowerleg01.L"]: turn})
    turned = bends(converted(person, body, tmp_path), "kick", "lowerleg01.L", person.names)
    assert np.linalg.norm(turned, axis=1).max() < 20.0
    assert "kick: lowerleg01.L bends" in capsys.readouterr().out


def test_says_which_clip_is_missing(body, tmp_path):
    person = Person(body, upright)
    person.nods("nod")
    with pytest.raises(KitError, match="has no animation bow"):
        converted(person, body, tmp_path, wanted=["bow"])


def test_says_when_an_event_comes_after_the_end(body, tmp_path):
    person = Person(body, upright)
    person.nods("nod", events="3.0 grab")
    with pytest.raises(KitError, match="the event grab is at 3.00 s"):
        converted(person, body, tmp_path)


def test_refuses_another_skeleton(body, tmp_path):
    file = GltfBuilder()
    file.animation("walk", [0.0, 1.0], places={file.node("Hips"): [[0, 0, 0], [0, 0, 1]]})
    with pytest.raises(KitError, match="has no joint root"):
        write_motion(Gltf(file.write(tmp_path / "other.glb")), body, ArrayWriter())


def test_refuses_a_file_that_is_no_gltf(tmp_path):
    (tmp_path / "notes.txt").write_text("walk")
    with pytest.raises(KitError, match="is no glTF file"):
        Gltf(tmp_path / "notes.txt")


def test_reads_events_from_a_list():
    listed = [{"name": "release", "time": 1.2}, {"name": "grab", "time": 0.4, "payload": "right"}]
    assert read_events(listed, "lift") == [(0.4, "grab", "right"), (1.2, "release", "")]


def test_explains_events_it_cannot_read():
    with pytest.raises(KitError, match="Write them like"):
        read_events("grab at 0.4", "lift")
