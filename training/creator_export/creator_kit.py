"""Turns what developers make for characters of the creator into files that `CharacterKit` loads.

python creator_kit.py motion salute.glb --out game/data/salute.mdca
"""

import argparse
import pathlib
import sys

from container import ArrayWriter, read_arrays
from gltf import Gltf, KitError
from own_motion import write_motion

DATA = pathlib.Path(__file__).resolve().parents[2] / "data" / "creator"


def motion(options):
    writer = ArrayWriter()
    file = Gltf(options.model)
    clips = write_motion(file, read_arrays(options.data / "body.mdca"), writer, options.clip, options.loop)
    writer.write(options.out)
    print(f"clips: {', '.join(clips)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--data", type=pathlib.Path, default=DATA, help="the folder of body.mdca")
    kinds = parser.add_subparsers(required=True, metavar="kind")
    animations = kinds.add_parser("motion", help="animations of a character")
    animations.add_argument("model", type=pathlib.Path, help="a .glb or .gltf file")
    animations.add_argument("--clip", action="append", help="an animation to take; all when left out")
    animations.add_argument("--loop", action="append", default=[], help="an animation that goes on and on")
    animations.add_argument("--out", type=pathlib.Path, required=True)
    animations.set_defaults(run=motion)
    options = parser.parse_args()
    try:
        options.run(options)
    except KitError as failure:
        sys.exit(f"error: {failure}")


if __name__ == "__main__":
    main()
