"""Writes `data/creator/holds.mdca`: the attachment points of the body and the grasps of its hands.

python export_holds.py [folder of data/creator]
"""

import sys
from pathlib import Path

import numpy as np
from container import ArrayWriter
from grasp import JOINTS
from holds import GRASPS, Carried, Grasps
from kit_body import KitBody
from limits import JointLimits
from scipy.spatial.transform import Rotation

DATA = Path(__file__).resolve().parents[2] / "data" / "creator"


def main():
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else DATA
    body = KitBody(folder)
    carried, grasps = Carried(body), Grasps(body, JointLimits(body.names, body.rest))
    writer = ArrayWriter()
    writer.add_text("points", carried.names)
    points = [carried.points[name] for name in carried.names]
    writer.add("pointJoints", np.array([body.names.index(point.joint) for point in points], dtype=np.uint16))
    writer.add("pointSkin", np.array(carried.skin, dtype=np.uint16))
    writer.add("pointShares", np.array(carried.shares, dtype=np.float32))
    writer.add("pointAxes", Rotation.from_matrix(np.array(carried.axes)).as_quat().astype(np.float32))
    writer.add("pointClothes", np.array([point.clothes for point in points], dtype=np.float32))
    writer.add_text("grasps", list(GRASPS))
    joints = [[body.names.index(f"{joint}.{side}") for joint in JOINTS] for side in "LR"]
    writer.add("fingerJoints", np.array(joints, dtype=np.uint16))
    for array, is_closed in (("graspsOpen", False), ("graspsClosed", True)):
        turns = [[[turn.as_quat() for turn in grasps.turns(name, is_closed, side)] for side in "LR"] for name in GRASPS]
        writer.add(array, np.round(np.array(turns).reshape(-1, 4) * 32767).astype(np.int16), 1 / 32767)
    writer.write(folder / "holds.mdca")
    for name, place, axes in zip(carried.names, carried.places, carried.axes):
        print(f"{name:20} {np.round(place, 3)} away {np.round(axes[:, 2], 2)} up {np.round(axes[:, 1], 2)}")


main()
