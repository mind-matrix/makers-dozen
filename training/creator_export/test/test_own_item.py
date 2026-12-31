import pathlib

import numpy as np
import pytest
from gltf_builder import GltfBuilder
from scipy.spatial.transform import Rotation

from container import ArrayWriter, read_arrays
from gltf import Gltf, KitError
from holds import Carried
from kit_body import KitBody
from kit_template import write_hands, write_template
from own_item import write_item

DATA = pathlib.Path(__file__).resolve().parents[3] / "data" / "creator"
SMALL = 256
HALF = np.array([0.015, 0.2, 0.02])
"""Half the size of the bar that these tests hold, in metres."""
SIDEWAYS = Rotation.from_euler("y", 90, degrees=True)


@pytest.fixture(scope="module")
def body():
    return KitBody(DATA)


class Bar(GltfBuilder):
    """A bar that stands on end, with its middle at the origin."""

    def __init__(self, half=HALF, opened=None, key="open"):
        super().__init__()
        corners = np.array([[x, y, z] for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]) * half
        squares = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
        faces = np.array([face for a, b, c, d in squares for face in ((a, b, c), (a, c, d))], dtype=np.uint16)
        part = {"attributes": {"POSITION": self.points(corners)}, "indices": self.accessor(faces.reshape(-1))}
        mesh = {"name": "bar", "primitives": [part]}
        if opened is not None:
            part["targets"] = [{"POSITION": self.points(np.tile(opened, (8, 1)))}]
            mesh["extras"] = {"targetNames": [key]}
        self.json["meshes"] = [mesh]
        self.json["nodes"].append({"name": "bar", "mesh": 0})


def item(model, folder):
    """The arrays of the item that the command makes of `model`, and what it says."""
    writer = ArrayWriter()
    lines = write_item(Gltf(model.write(folder / "item.glb")), writer, SMALL)
    writer.write(folder / "item.mdca")
    return read_arrays(folder / "item.mdca"), "\n".join(lines)


def words(arrays, name):
    return bytes(arrays[name].ravel()).decode().strip("\0").split("\n")


def to_box(points, half):
    """How far `points` are from a box around the origin, less than 0 inside."""
    off = np.abs(points) - half
    return np.linalg.norm(np.maximum(off, 0.0), axis=1) + np.minimum(off.max(axis=1), 0.0)


def test_knows_how_far_the_item_is_all_around_a_palm(tmp_path):
    model = Bar()
    place = np.array([HALF[0], 0.05, 0.0])
    model.node("grip.right.handle", None, place, SIDEWAYS)

    arrays, _ = item(model, tmp_path)

    x, y, z = arrays["gripBoxSize"].ravel()
    *least, spacing = arrays["gripBox"].ravel()
    grid = np.stack(np.meshgrid(np.arange(z), np.arange(y), np.arange(x), indexing="ij")[::-1], axis=-1)
    expected = to_box(SIDEWAYS.apply(grid.reshape(-1, 3) * spacing + least) + place, HALF)
    near = np.abs(expected) < 0.06
    np.testing.assert_allclose(arrays["gripAround"].ravel()[near], expected[near], atol=0.0005)


def test_closes_the_hand_around_a_mesh_that_is_not_part_of_the_item(tmp_path):
    model = Bar()
    place, beside = np.array([HALF[0], 0.05, 0.0]), np.array([0.05, 0.0, 0.0])
    model.node("grip.left.handle", None, place)
    alone, _ = item(model, tmp_path)
    model.json["nodes"].append({"name": "around.left", "mesh": 0, "translation": beside.tolist()})

    arrays, _ = item(model, tmp_path)

    np.testing.assert_array_equal(arrays["positions"], alone["positions"])
    x, y, z = arrays["gripBoxSize"].ravel()
    *least, spacing = arrays["gripBox"].ravel()
    grid = np.stack(np.meshgrid(np.arange(z), np.arange(y), np.arange(x), indexing="ij")[::-1], axis=-1)
    points = grid.reshape(-1, 3) * spacing + least + place
    expected = np.minimum(to_box(points, HALF), to_box(points - beside, HALF))
    near = np.abs(expected) < 0.06
    np.testing.assert_allclose(arrays["gripAround"].ravel()[near], expected[near], atol=0.0005)


def test_keeps_grips_resting_places_and_other_places_apart(tmp_path):
    model = Bar()
    model.node("grip.left.pinch", None, (-HALF[0], 0.0, 0.0), SIDEWAYS)
    model.node("on.back", None, (0.0, 0.0, HALF[2]))
    model.node("tip", None, (0.0, HALF[1], 0.0))

    arrays, said = item(model, tmp_path)

    assert (words(arrays, "grips"), words(arrays, "rests"), words(arrays, "marks")) == (
        ["left\tpinch"],
        ["back"],
        ["tip"],
    )
    np.testing.assert_allclose(arrays["restPlaces"].reshape(-1, 3), [[0.0, 0.0, HALF[2]]], atol=1e-6)
    np.testing.assert_allclose(arrays["markPlaces"].reshape(-1, 3), [[0.0, HALF[1], 0.0]], atol=1e-6)
    assert "left hand (pinch)" in said


@pytest.mark.parametrize("key, name", [("open", "open"), ("open.left", "openLeft"), ("open.right", "openRight")])
def test_takes_another_shape_from_a_shape_key(key, name, tmp_path):
    arrays, said = item(Bar(opened=(0.0, 0.1, 0.0), key=key), tmp_path)

    moved = arrays[f"{name}Positions"].reshape(-1, 3) - arrays["positions"].reshape(-1, 3)
    np.testing.assert_allclose(moved, np.tile([0.0, 0.1, 0.0], (len(moved), 1)), atol=1e-6)
    assert "opens" in said


@pytest.mark.parametrize(
    "names, reason",
    [
        (["grip.middle.handle"], "no name for a grip"),
        (["grip.right.claw"], "no name for a grip"),
        (["grip.right.handle", "grip.right.pinch"], "two grips"),
        (["on.nose"], "no attachment point nose"),
        (["tip", "tip.001"], "two empties called tip"),
    ],
)
def test_says_which_empty_it_cannot_use(names, reason, tmp_path):
    model = Bar()
    for name in names:
        model.node(name)

    with pytest.raises(KitError, match=reason):
        item(model, tmp_path)


def test_says_when_the_item_was_not_modelled_in_metres(tmp_path):
    with pytest.raises(KitError, match="metres"):
        item(Bar(HALF * 100.0), tmp_path)


def test_notes_a_grip_that_is_off_the_item(tmp_path):
    model = Bar()
    model.node("grip.right", None, (HALF[0] + 0.1, 0.0, 0.0), SIDEWAYS)

    _, said = item(model, tmp_path)

    assert "the right palm is 10 cm away" in said


def test_notes_an_item_that_no_hand_can_hold(tmp_path):
    _, said = item(Bar(), tmp_path)

    assert "no grips" in said


def test_the_mannequin_carries_the_attachment_points(body, tmp_path):
    write_template(body, tmp_path / "mannequin.glb")

    file, carried = Gltf(tmp_path / "mannequin.glb"), Carried(body)
    for name in carried.names:
        joint, place, turn = carried.frame(name)
        index = file.names.index(f"point.{name}")
        above = next(node for node in file.nodes if index in node.get("children", ()))
        world = file.world(index)
        assert above["name"] == joint
        np.testing.assert_allclose(world[:3, 3], place - [0.0, body.floor, 0.0], atol=1e-5)
        np.testing.assert_allclose(world[:3, :3], turn.as_matrix(), atol=1e-5)


@pytest.mark.parametrize("word", ["left", "right"])
def test_the_hands_of_the_template_lie_with_the_palm_on_their_grips(body, word, tmp_path):
    write_hands(body, tmp_path / "hands.glb")

    file = Gltf(tmp_path / "hands.glb")
    grip = file.names.index(f"grip.{word}.handle")
    hand = file.nodes[file.names.index(f"Hand.{word}")]
    part = file.json["meshes"][hand["mesh"]]["primitives"][0]
    points = file.accessor(part["attributes"]["POSITION"])
    assert file.nodes[grip]["children"] == [file.names.index(f"Hand.{word}")]
    assert np.linalg.norm(points, axis=1).min() < 0.01
    beside = points[np.hypot(points[:, 0], points[:, 1]) < 0.01]
    assert beside[:, 2].max() == pytest.approx(0.0, abs=0.004)
    assert points[:, 1].max() > 0.06
