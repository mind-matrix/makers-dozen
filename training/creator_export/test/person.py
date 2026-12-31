"""The creator's skeleton in a glTF file, standing on the ground, with animations of it."""

from gltf_builder import GltfBuilder
from scipy.spatial.transform import Rotation

SECONDS = 1.0
BENT = 40.0
UNDER_THE_ANKLE = 0.072
"""How far under the ankle the sole is, in metres."""


def upright(_):
    return Rotation.identity()


def along_their_bones(index):
    return Rotation.random(random_state=index)


class Person:
    """The creator's skeleton in a glTF file whose bones lie in the turns `lying` at rest, by their names."""

    def __init__(self, body, lying):
        self.file = GltfBuilder()
        self.names = bytes(body["joints"][:, 0]).decode().split("\n")
        self.nodes, self.locals, whole = {}, {}, []
        parents, places = body["jointParents"][:, 0].astype(int), body["jointTemplate"].astype(float)
        places = places + [0.0, UNDER_THE_ANKLE - places[self.names.index("foot.L"), 1], 0.0]
        self.rest = dict(zip(self.names, places))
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
