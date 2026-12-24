"""Works out how the template body's skin moves with its joints and writes that as a working file for `export_body.py`.

    python export_flesh.py --anny ../../data/anny/anny.mdanny --out <folder>/flesh.npz
"""

import argparse
import multiprocessing
import os
import pathlib

import numpy as np
from scipy.spatial import cKDTree

from container import read_anny
from flesh import Flesh, Lattice
from flesh_bones import RIGID_ENDS, Bones
from flesh_fit import MIRROR, FleshFit
from flesh_poses import Skeleton, spread_poses
from template_body import TemplateBody

POSES = 64


class Simulation:
    """The template body's flesh, ready to be posed."""

    def __init__(self, body):
        self.body = body
        self.skeleton = Skeleton(body.names, body.parents, body.joint_template)
        self.lattice = Lattice(body.surface, body.faces)
        self.bones = Bones(self.skeleton, body.surface, body.weights, self.lattice.nodes)
        self.flesh = Flesh(self.lattice, self.bones.held)

    def pose(self, held):
        """The turns and the moves of the joints in the pose `held`, and where the skin is."""
        turns, moves = self.skeleton.posed(*held)
        carried = np.einsum("nj,nja->na", self.bones.shares,
                            np.einsum("jab,nb->nja", turns, self.lattice.nodes) + moves[None])
        return turns, moves, self.lattice.surface(self.flesh.settle(carried)).astype(np.float32)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--anny", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    options = parser.parse_args()

    body = TemplateBody(*read_anny(options.anny))
    simulation = Simulation(body)
    with multiprocessing.get_context("fork").Pool(os.cpu_count()) as pool:
        turns, moves, skin = map(np.stack, zip(*pool.imap(simulation.pose, spread_poses(POSES))))
    apart, mirrored = cKDTree(body.surface).query(body.surface * MIRROR)
    assert apart.max() < 1e-3, "the template is not symmetric"
    ends = [at for at, name in enumerate(body.names) if name.startswith(RIGID_ENDS)]
    soft = body.weights[:, ends].sum(axis=1) < 0.5
    fit = FleshFit(simulation.skeleton, body.surface, body.faces, body.weights, soft, mirrored, turns, moves, skin)
    print("painted weights: %.1f mm off, %.0f mm at most" % fit.errors(body.weights))
    fit.run(body.stencils)
    print("fitted weights: %.1f mm off, %.0f mm at most" % fit.errors(fit.weights))
    joints = fit.joints
    carried = fit.weights[:, len(body.names) :]
    np.savez_compressed(
        options.out,
        weights=fit.weights.astype(np.float32),
        names=np.array([joint.name for joint in joints]),
        parents=np.array([joint.parent for joint in joints]),
        shares=np.stack([joint.shares for joint in joints]),
        limbs=(carried / carried.sum(axis=0)).T @ body.weights,
        drivers=np.array([[driver for pair in (joint.drivers + ((-1, -1),))[:2] for driver in pair] for joint in joints]),
        coefficients=np.stack([np.pad(joint.coefficients, ((0, 27 - len(joint.coefficients)), (0, 0)))
                               for joint in joints]),
    )


if __name__ == "__main__":
    main()
