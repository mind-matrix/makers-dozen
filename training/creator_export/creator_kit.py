"""Turns what developers make for characters of the creator into files that `CharacterKit` loads.

python creator_kit.py template --out mannequin.glb
python creator_kit.py motion salute.glb --out game/data/salute.mdca
python creator_kit.py roaming strides.glb --to ../../data/creator/roaming.mdca --out game/data/roaming.mdca
python creator_kit.py garment gloves.glb --out game/data/clothes/gloves.mdca
python creator_kit.py item sword.glb --out game/data/items/sword.mdca
"""

import argparse
import pathlib
import sys

from container import ArrayWriter, read_arrays
from gltf import Gltf, KitError
from kit_body import PARTS, KitBody
from kit_model import read_model
from kit_template import write_hands, write_template
from own_garment import LAYERS, Options, write_garment
from own_item import write_item
from own_motion import write_motion
from own_roaming import Palms, add_roaming
from steps import RATE

DATA = pathlib.Path(__file__).resolve().parents[2] / "data" / "creator"


def motion(options):
    writer = ArrayWriter()
    file = Gltf(options.model)
    clips = write_motion(file, read_arrays(options.data / "body.mdca"), writer, options.clip, options.loop)
    writer.write(options.out)
    print(f"clips: {', '.join(clips)}")


def roaming(options):
    body, writer = read_arrays(options.data / "body.mdca"), ArrayWriter()
    kit = KitBody(options.data)
    palms = Palms(kit.cage, read_arrays(options.data / "holds.mdca"), kit.rest, list(kit.names))
    base = read_arrays(options.to) if options.to else None
    for part in add_roaming(Gltf(options.model), body, palms, base, writer, options.clip):
        use = f"action {part.action}" if part.action else f"{part.tag}{', loops' if part.loops else ''}"
        print(f"{part.name}: {use}, {len(part.motion) / RATE:.2f} s")
    writer.write(options.out)


def add_roaming_command(kinds):
    command = kinds.add_parser("roaming", help="animations of a character that a player steers")
    command.add_argument("model", type=pathlib.Path, help="a .glb or .gltf file")
    command.add_argument("--clip", action="append", help="an animation to take; all when left out")
    command.add_argument("--to", type=pathlib.Path, metavar="FILE", help="the roaming.mdca to add them to")
    command.add_argument("--out", type=pathlib.Path, required=True)
    command.set_defaults(run=roaming)


def layer(text):
    """A layer by its name or by its number."""
    if text in LAYERS:
        return LAYERS[text]
    if text.isdigit() and 1 <= int(text) <= 255:
        return int(text)
    raise argparse.ArgumentTypeError(f"{text} is none of {', '.join(LAYERS)} and no number from 1 to 255")


def garment(options):
    body, model = KitBody(options.data), read_model(Gltf(options.model))
    model.spots[:, 1] += body.floor
    writer = ArrayWriter()
    worn = Options(
        options.layer, options.covers, options.stiff or (), options.tucks_in, options.swing, options.picture_size
    )
    _, lines = write_garment(model, body, writer, worn)
    writer.write(options.out)
    print("\n".join(lines))


def add_garment(kinds):
    clothes = kinds.add_parser(
        "garment",
        help="clothes for any part of the body",
        description="Turns a garment modelled around the mannequin of the template into a file that fits every body.",
    )
    clothes.add_argument("model", type=pathlib.Path, help="a .glb or .gltf file")
    clothes.add_argument(
        "--layer", type=layer, help=f"what it is worn over: {', '.join(LAYERS)}, or a number in between ("
        f"{', '.join(f'{name} is {number}' for name, number in LAYERS.items())})"
    )  # fmt: skip
    clothes.add_argument(
        "--covers",
        nargs="+",
        choices=list(PARTS),
        metavar="PART",
        help=f"the parts of the body it is for, when they are not found right: {', '.join(PARTS)}",
    )
    clothes.add_argument(
        "--stiff",
        action="append",
        metavar="OBJECT",
        help="an object of the model that keeps its shape, such as a buckle; `all` for all of them",
    )
    clothes.add_argument("--tucks-in", action="store_true", help="what is worn under it is tucked into it")
    clothes.add_argument("--swing", type=float, metavar="METRES", help="how far it swings; 0 for not at all")
    clothes.add_argument("--picture-size", type=int, default=1024, choices=(256, 512, 1024, 2048))
    clothes.add_argument("--out", type=pathlib.Path, required=True)
    clothes.set_defaults(run=garment)


def item(options):
    writer = ArrayWriter()
    lines = write_item(Gltf(options.model), writer, options.picture_size)
    writer.write(options.out)
    print("\n".join(lines))


def add_item(kinds):
    thing = kinds.add_parser(
        "item",
        help="things to hold and to wear, such as weapons, tools, crates and backpacks",
        description="Turns a model with empties for its grips into an item that characters hold and wear.",
    )
    thing.add_argument("model", type=pathlib.Path, help="a .glb or .gltf file")
    thing.add_argument("--picture-size", type=int, default=1024, choices=(256, 512, 1024, 2048))
    thing.add_argument("--out", type=pathlib.Path, required=True)
    thing.set_defaults(run=item)


def template(options):
    body = KitBody(options.data)
    if options.hands:
        write_hands(body, options.out)
        print(f"{options.out}: move the hands onto your item, and export it with their empties")
        return
    write_template(body, options.out)
    print(f"{options.out}: model and animate with this, and export without moving it")


def add_template(kinds):
    mannequin = kinds.add_parser(
        "template",
        help="the mannequin and its skeleton, or the hands for an item, for programs other than Blender",
        description="Writes the fitting mannequin on its skeleton, or a pair of hands that mark the grips of an item. "
        "For Blender, open template/mannequin.blend or template/item.blend instead.",
    )
    mannequin.add_argument("--hands", action="store_true", help="the hands, to put on an item")
    mannequin.add_argument("--out", type=pathlib.Path, required=True, help="a .glb file")
    mannequin.set_defaults(run=template)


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
    add_roaming_command(kinds)
    add_garment(kinds)
    add_item(kinds)
    add_template(kinds)
    options = parser.parse_args()
    try:
        options.run(options)
    except KitError as failure:
        sys.exit(f"error: {failure}")


if __name__ == "__main__":
    main()
