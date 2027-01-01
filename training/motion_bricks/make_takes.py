"""Makes takes of a character that a player steers with MotionBricks and puts them into a file of such takes.

    python -m motion_bricks.make_takes --network soma.onnx --takes <generated.mdca> --out <generated.mdca> \\
        way "two hands" --height 0.93 --depth 0.3 --begins "run stride 4.14 m/s" --name "my vault"
    python -m motion_bricks.make_takes ... stride --begins "walk stride 1.35 m/s" --speed 1.8 --turn 20
    python -m motion_bricks.make_takes ... change --begins stand --ends "walk stride 1.35 m/s" --turn 90

Every take begins with somebody in a stride of the file, or who stands. One of the same name takes the other's place.
"""

import argparse
import pathlib
import re

import numpy as np

from container import ArrayWriter, read_arrays
from generated import Made, read_made, write_made
from motion_bricks.network import LENGTHS, POSES, Network, Poses, length_of
from motion_bricks.strides import Changes, Stride, TRAILS, best_stride
from motion_bricks.ways import ONTO, STYLES, Way
from steps import RATE

STAND = "stand"
STANDS_IN = "walk to stand 1"
"""The take at whose end somebody stands."""
KINDS = {
    "one hand": "vault",
    "two hands": "vault",
    "leap": "leap",
    "step over": "step over",
    "step over, right first": "step over",
    "climb": "climb",
    "step up": "step up",
}
"""The kind of the takes of each style."""
EVERY = 4
"""The search begins with the best of every so many moments of the strides before and after the obstacle."""
STRETCHES = (0.9, 1.0, 1.2)


def strides_of(takes):
    """The strides among the `takes` and somebody who stands, by name."""
    found = {}
    for take in takes:
        about, poses = take.about, Poses(take.turns, take.hips)
        if about["kind"] == "stride":
            found[about["name"]] = Stride(poses, about["turn"], np.array(about["gone"]))
        elif about["name"] == STANDS_IN:
            found[STAND] = Stride(poses[1 - TRAILS :])
    return found


def moments_of(stride):
    """Four poses in a row from several moments of a `stride`, or of somebody who stands."""
    if stride.gone is None:
        return [stride.poses[:POSES]]
    return [stride.repeated(2)[at : at + POSES] for at in range(0, len(stride.poses), EVERY)]


def way(network, strides, options):
    begins, ends = (moments_of(strides[name]) for name in (options.begins, options.ends or options.begins))
    if strides[options.ends or options.begins].gone is None and STYLES[options.style].goes != ONTO:
        raise SystemExit("error: whoever gets over something goes on: name a stride with --ends")
    tried = [
        Way(network, options.style, options.height, 0.5 * options.depth, before, after)
        for before in begins
        for after in ends
    ]
    best = min(tried, key=lambda each: each.cost(each.usual))
    numbers = best.search(best.usual, options.seconds, seed=options.seed)
    poses, helds, flaws = best.made(numbers)
    for name, flaw in flaws.items():
        print(f"{name:16} {flaw:.2f}")
    about = {"kind": KINDS[options.style], "height": options.height}
    about["front"] = 0.0 if STYLES[options.style].goes == ONTO else -0.5 * options.depth
    hands = "".join(sorted({hand for key in best.keys for hand in key.hands}))
    if hands:
        about["hands"] = hands
    if KINDS[options.style] in ("vault", "leap", "climb"):
        about["held"] = helds[0]
    return f"{options.style} {options.height:.2f} m", about, poses


def stride(network, strides, options):
    turn, before = np.radians(options.turn), strides[options.begins]
    frames = len(before.poses)
    tokens = min(LENGTHS, key=lambda each: abs(length_of(each) + 2 - frames * before.speed / options.speed))
    metres = options.speed * (length_of(tokens) + 2) / RATE
    made = best_stride(network, before, tokens, metres, turn)
    about = {"kind": "stride", "pace": options.pace, "turn": turn, "gone": made.gone.tolist()}
    return f"{options.pace} stride {options.speed:.2f} m/s turning {options.turn:g}", about, made.poses


def change(network, strides, options):
    changes = Changes(network, {name: strides[name] for name in {options.begins, options.ends}})
    turn = np.radians(options.turn)
    poses = changes.best(options.begins, options.ends, turn, options.at, LENGTHS, STRETCHES)
    return (
        f"{options.begins} to {options.ends} turning {options.turn:g}",
        {"kind": "change", "pace": options.pace},
        poses,
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--network", type=pathlib.Path, required=True, help="MotionBricks for the SOMA body, as ONNX")
    parser.add_argument("--takes", type=pathlib.Path, required=True, help="a file of generated takes")
    parser.add_argument("--out", type=pathlib.Path, required=True, help="where the file with the new take goes")
    whats = parser.add_subparsers(required=True)
    for make in (way, stride, change):
        what = whats.add_parser(make.__name__)
        what.set_defaults(make=make)
        what.add_argument("--begins", required=True, help=f"the name of a stride, or {STAND}")
        what.add_argument("--name", help="what developers find the take by")
        if make is way:
            what.add_argument("style", choices=STYLES)
            what.add_argument("--ends", help="the stride it goes on with, if not the same")
            what.add_argument("--height", type=float, required=True, help="of the obstacle, in metres")
            what.add_argument("--depth", type=float, default=0.1, help="of the obstacle, in metres")
            what.add_argument("--seconds", type=float, default=100.0, help="how long to search")
            what.add_argument("--seed", type=int, default=1)
        else:
            what.add_argument("--pace", choices=("walk", "run"), default="walk")
            what.add_argument("--turn", type=float, default=0.0, help="to the left, in degrees")
        if make is stride:
            what.add_argument("--speed", type=float, required=True, help="in metres a second")
        if make is change:
            what.add_argument("--ends", required=True, help=f"the name of a stride, or {STAND}")
            what.add_argument("--at", type=int, default=0, help="the frame of the stride in which it begins")
    options = parser.parse_args()
    skeleton, takes = read_made(read_arrays(options.takes))
    strides = strides_of(takes)
    for name in filter(None, (options.begins, getattr(options, "ends", None))):
        if name not in strides:
            parser.error(f"there is no stride {name!r}; there are: {', '.join(strides)}")
    usual, about, poses = options.make(Network(options.network, skeleton), strides, options)
    about["name"] = re.sub(r"\s+", " ", options.name or usual)
    takes = [take for take in takes if take.about["name"] != about["name"]]
    writer = ArrayWriter()
    write_made(skeleton, [*takes, Made(about, poses.turns, poses.hips)], writer)
    writer.write(options.out)
    print(f"{about['name']}: {len(poses) / RATE:.1f} s")


if __name__ == "__main__":
    main()
