import pathlib

import numpy as np

from container import ArrayWriter, read_arrays
from roamed import Roamed
from roaming_file import Hold, Landmarks, Part, read_roaming, write_roaming

DATA = pathlib.Path(__file__).resolve().parents[3] / "data/creator"
NAMES = ["root", "wrist.L", *(f"toe{toe}-1.L" for toe in range(1, 6))]
FRAMES = 4


def still(count=FRAMES):
    """Someone of three muscles who stands for `count` frames with a wrist and the toes bent."""
    rotations = np.tile([0.0, 0.0, 0.0, 1.0], (count, len(NAMES), 1))
    rotations[:, 1:] = [0.6, 0.0, 0.0, 0.8]
    return Roamed(rotations, np.zeros((count, 3)), np.ones((count, 6)), np.zeros((count, 3)), np.ones((count, 3)))


def written(parts, credits, folder):
    writer = ArrayWriter()
    write_roaming(parts, credits, NAMES, writer)
    writer.write(folder / "roaming.mdca")
    return read_arrays(folder / "roaming.mdca")


def test_reads_what_it_wrote(tmp_path):
    hold = Hold(1, 2, 0.25, 0.125, np.array([0.0, 0.5, 0.0]), np.array([0.0, 0.0, 0.0, 1.0]))
    parts = [
        Part("stand", still(), tag="crouch", loops=True),
        Part("wall", still(), action="vault", marks=Landmarks((1, 2, 2, 3), 0.5, 0.75, (None, hold), 0.25, 1.5)),
    ]
    found, credits = read_roaming(written(parts, [{"source": "me"}, None], tmp_path), NAMES)
    stand, wall = found
    assert (stand.name, stand.tag, stand.loops, stand.action) == ("stand", "crouch", True, None)
    assert (wall.name, wall.tag, wall.loops, wall.action) == ("wall", None, False, "vault")
    np.testing.assert_allclose(stand.motion.rotations, still().rotations, atol=1e-4)
    marks = wall.marks
    assert (marks.frames, marks.soles, marks.front) == ((1, 2, 2, 3), 0.5, 0.75)
    assert (marks.room, marks.height) == (0.25, 1.5)
    left, right = marks.holds
    assert left is None and right.row(0)[:4] == [1, 2, 0.25, 0.125]
    assert credits == [{"source": "me"}]


def test_changes_nothing_in_the_shipped_file_by_reading_and_writing_it(tmp_path):
    shipped = read_arrays(DATA / "roaming.mdca")
    names = bytes(read_arrays(DATA / "body.mdca")["joints"][:, 0]).decode().split("\n")
    writer = ArrayWriter()
    write_roaming(*read_roaming(shipped, names), names, writer)
    writer.write(tmp_path / "roaming.mdca")
    again = read_arrays(tmp_path / "roaming.mdca")
    assert again.keys() == shipped.keys()
    for name, values in shipped.items():
        np.testing.assert_allclose(again[name], values, atol=1e-6, err_msg=name)
