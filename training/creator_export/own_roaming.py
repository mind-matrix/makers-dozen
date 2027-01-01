"""Adds animations of a character of the creator, in which it goes about, to the motion of a character that is steered.

The character travels in them as it would in the world. What each is for is told by its custom properties, which glTF
keeps as the animation's extras:

    loops            true for a stride or a stance that goes on and on
    metresPerSecond  how fast the character travels in a clip that stays on the spot
    crouches         true for going about bent low
    action           what the animation is for if it is not gone about with, one of `ACTIONS`
    obstacleHeight, obstacleFront
                     how high the obstacle of a vault or a climb is, in metres, and how far along +Z its front
    events           when a foot `leaves` the ground last, `lands` and `stands`, and when a hand takes `hold` of the
                     obstacle and `releases` it, as in "0.4 leaves; 0.5 hold left; 0.8 releases left; 0.9 lands"

What it does not say about leaving and landing is read off the feet.
"""

import numpy as np
from scipy.spatial.transform import Rotation

from effort import efforts
from gltf import KitError
from limits import JointLimits
from own_motion import NOTICED, SIDES, Skeleton, locals_of, read_events
from roamed import (
    HEADING_SPREAD,
    LEVEL,
    PATH_SPREAD,
    Roamed,
    about_up,
    evened,
    headings,
    in_the_world,
    seen,
    travel_of,
)
from roaming_file import Hold, Landmarks, Part, read_roaming, write_roaming
from steps import RATE

AT_OBSTACLES = ("vault", "climb")
RISES = ("rise from the front", "rise from the back")
ACTIONS = ("leap", "leap and stop", "hop", "hop ahead", *AT_OBSTACLES, *RISES)
"""What the character does by an animation of its own: over something at a run, and run on or stop; up on the spot, or
ahead from standing; over a wall with a hand on it; onto an edge; and getting up from lying on the front or the back."""
SHORTEST = 1.5
"""How many seconds a motion that is searched has to last, for it to show where it goes."""
SHORTEST_LOOP = 0.4
OFF_THE_GROUND = 0.02
"""How high a sole is, in leg lengths, that no longer stands."""
SKIMS = 0.002
"""How high a sole is, in leg lengths, that has begun to rise."""
CARRIED = -0.2
"""How far under where they are at rest the hips of someone are who does not stand yet, in leg lengths."""
STOOD = 6
"""How many frames at its end someone who got up has stood."""
TRAVELS = 0.15
PALMS = {"left": "left-palm", "right": "right-palm"}


def eased(share):
    share = np.clip(share, 0.0, 1.0)
    return share * share * (3.0 - 2.0 * share)


class Palms:
    """Where the palms are from the wrists of the body whose arrays are `body` and `holds`."""

    def __init__(self, cage, holds, rest, names):
        points = bytes(holds["points"].ravel()).decode().strip("\0").split("\n")
        self.offsets = {}
        for side, point in PALMS.items():
            index = points.index(point)
            place = holds["pointShares"][index].astype(float) @ cage[holds["pointSkin"][index].astype(int)]
            self.offsets[side] = place - rest[names.index(f"wrist.{side[0].upper()}")]


class Travels:
    """What an animation shows, frame by frame, as `Skeleton.play` has it. `turns` and `places` are of the joints by
    their names."""

    def __init__(self, skeleton, animation, extras, loops):
        self.skeleton = skeleton
        seconds = skeleton.file.seconds(animation)
        self.count = int(round(seconds * RATE)) + (0 if loops else 1)
        times = np.minimum(np.arange(self.count + loops) / RATE, seconds)
        self.places, self.turns = skeleton.play(animation, times)
        gone = np.hypot(*(self.places["root"][-1] - self.places["root"][0])[LEVEL])
        speed = float(extras.get("metresPerSecond", 0.0))
        if speed and gone < TRAVELS * skeleton.leg:
            ahead = np.outer(times * speed, [0.0, 0.0, 1.0])
            self.places = {name: place + ahead for name, place in self.places.items()}
        self.soles = np.stack([skeleton.sole(side, self.places, self.turns) for side in SIDES], axis=1)

    def way(self, loops, rises):
        """Where the character is on the ground, along x and z, and which way it faces."""
        root = self.skeleton.rest_places["root"][LEVEL]
        heading = headings(self.turns["root"])
        if rises:
            heading = np.full(len(heading), heading[-STOOD:].mean())
        place = self.places["root"][:, LEVEL] - seen(about_up(heading), np.tile(root, (len(heading), 1)))
        if not loops:
            return evened(place, PATH_SPREAD), evened(heading, HEADING_SPREAD)
        turned = heading[-1] - heading[0]
        once = lambda places: seen(about_up(np.full(len(places), turned)), places)
        back = lambda places: seen(about_up(np.full(len(places), -turned)), places)
        moved = place[-1:] - once(place[:1])
        rounds = [back(place - moved)[:-1], place[:-1], once(place) + moved]
        headed = [heading[:-1] - turned, heading[:-1], heading + turned]
        own = slice(self.count, 2 * self.count + 1)
        return evened(np.concatenate(rounds), PATH_SPREAD)[own], evened(np.concatenate(headed), HEADING_SPREAD)[own]


def flight(soles):
    """The frame from which the feet rise into the longest time neither foot stands, and the first after it."""
    flies = (soles > OFF_THE_GROUND).all(axis=1)
    edges = np.flatnonzero(np.diff(np.concatenate([[0], flies.astype(int), [0]])))
    spans = list(zip(edges[::2], edges[1::2]))
    if not spans:
        return None
    first, last = max(spans, key=lambda span: span[1] - span[0])
    lowest = soles.min(axis=1)
    while first > 0 and SKIMS < lowest[first - 1] < lowest[first]:
        first -= 1
    return first, last


class Converter:
    """Turns the animations of `skeleton` into parts of a file for bodies with `muscles`."""

    def __init__(self, skeleton, muscles, palms):
        self.skeleton, self.muscles, self.palms = skeleton, muscles, palms
        self.limits = JointLimits(skeleton.names, skeleton.template)

    def held(self, name, turns, count):
        """The rotations of the joints, which are held to what people can do."""
        rotations, beyond = self.limits.held(locals_of(self.skeleton, turns, count))
        for joint, amount in sorted(beyond.items(), key=lambda entry: -entry[1]):
            if amount > NOTICED:
                print(f"  {name}: {joint} bends {amount:.0f} degrees further than a person's can. It is held back.")
        return rotations

    def motion(self, name, shown, loops, rises, lifted):
        """What is `shown` as its character sees it, and its way. The ground is `lifted` metres high in each frame."""
        skeleton, count = self.skeleton, len(shown.soles)
        path, heading = shown.way(loops, rises)
        back = about_up(-heading)
        rotations = self.held(name, shown.turns, count)
        rotations[:, 0] = (back * Rotation.from_quat(rotations[:, 0])).as_quat()

        def from_rest(joint, rests_at):
            place = shown.places[joint] - np.outer(lifted, [0.0, 1.0, 0.0])
            place[:, LEVEL] = seen(back, place[:, LEVEL] - path)
            return (place - skeleton.rest_places[rests_at]) / skeleton.leg

        pelvis = from_rest("root", "root")
        ankles = np.stack([from_rest(f"foot.{side}", f"upperleg01.{side}") for side in SIDES], axis=1)
        ankles[:, :, 1] = np.maximum(shown.soles - lifted[:, None], 0.0) / skeleton.leg
        way = path / skeleton.leg
        rig = skeleton.names, skeleton.parents, skeleton.template
        tense = efforts(in_the_world(rig, rotations, pelvis, ankles, way, heading), self.muscles)
        whole = Roamed(rotations, pelvis, ankles.reshape(count, 6), travel_of(back, way, heading), tense)
        return whole.cut(0, shown.count), path

    def part(self, name, extras, animation):
        """The part of the file that `animation` makes."""
        seconds = self.skeleton.file.seconds(animation)
        action, loops = extras.get("action"), bool(extras.get("loops", False))
        if action is None:
            return self.searched(name, extras, animation, seconds, loops)
        if action not in ACTIONS:
            raise KitError(f'{name}: "{action}" is no action. Use {", ".join(ACTIONS)}.')
        if loops:
            raise KitError(f"{name} is an action, which begins and ends. Leave out the property `loops`.")
        return self.performed(name, action, extras, animation)

    def searched(self, name, extras, animation, seconds, loops):
        shortest = SHORTEST_LOOP if loops else SHORTEST
        if seconds < shortest:
            raise KitError(f"{name} lasts {seconds:.2f} seconds. Make it at least {shortest} seconds.")
        shown = Travels(self.skeleton, animation, extras, loops)
        motion, _ = self.motion(name, shown, loops, False, np.zeros(len(shown.soles)))
        return Part(name, motion, tag="crouch" if extras.get("crouches", False) else "go", loops=loops)

    def performed(self, name, action, extras, animation):
        shown = Travels(self.skeleton, animation, extras, False)
        events = read_events(extras.get("events", []), name)
        frames = {what: int(round(time * RATE)) for time, what, _ in events if what in ("leaves", "lands", "stands")}
        last = shown.count - 2
        if any(frame > last for frame in frames.values()):
            raise KitError(f"{name}: an event is after the clip has ended.")
        if action in RISES:
            motion, _ = self.motion(name, shown, False, True, np.zeros(shown.count))
            low = np.flatnonzero(motion.pelvis[:, 1] < CARRIED)
            stands = frames.get("stands", int(low[-1]) + 1 if len(low) else 0)
            if stands == 0 or stands > last:
                raise KitError(f"{name} has to begin on the ground and to end standing.")
            return Part(name, motion, action=action, marks=Landmarks((stands, stands, stands, last), 0.0))
        found = flight(shown.soles / self.skeleton.leg)
        if found is None and not {"leaves", "lands"} <= frames.keys():
            raise KitError(f"{name}: both feet never leave the ground. Say when with events: 0.4 leaves; 0.9 lands")
        leaves, lands = (frames.get(what, int(frame)) for what, frame in zip(("leaves", "lands"), found or (0, 0)))
        stands = frames.get("stands", lands)
        if not 0 < leaves < lands <= stands <= last:
            raise KitError(f"{name} has to leave the ground, land and stand, in this order, before its last moment.")
        if action not in AT_OBSTACLES:
            motion, _ = self.motion(name, shown, False, False, np.zeros(shown.count))
            height = float(shown.soles[leaves:lands].min(axis=1).max()) / self.skeleton.leg
            return Part(name, motion, action=action, marks=Landmarks((leaves, lands, stands, last), height))
        return self.at_obstacle(name, action, extras, events, shown, (leaves, lands, stands, last))

    def at_obstacle(self, name, action, extras, events, shown, frames):
        leaves, lands, _, _ = frames
        try:
            height, front = float(extras["obstacleHeight"]), float(extras["obstacleFront"])
        except (KeyError, TypeError, ValueError) as failure:
            raise KitError(f"{name}: say where the obstacle is with obstacleHeight and obstacleFront") from failure
        share = eased((np.arange(shown.count) - leaves) / (lands - leaves))
        motion, path = self.motion(name, shown, False, False, share * (height if action == "climb" else 0.0))
        leg, start = self.skeleton.leg, path[leaves]
        if front <= start[1]:
            raise KitError(f"{name}: the obstacle has to be ahead, along +Z, when the character leaves the ground.")
        holds = tuple(self.hold(name, side, events, shown, (start[0], height, front)) for side in PALMS)
        marks = Landmarks(frames, height / leg, (front - start[1]) / leg, holds, height=height / leg)
        return Part(name, motion, action=action, marks=marks)

    def hold(self, name, side, events, shown, obstacle):
        """The `Hold` of the hand of `side`, or None for one that touches nothing."""
        times = {what: time for time, what, hand in events if hand in (side, "both") and what in ("hold", "releases")}
        if not times:
            return None
        if len(times) != 2 or times["releases"] <= times["hold"]:
            raise KitError(f"{name}: the {side} hand needs a `hold` and after it a `releases`.")
        first, last = (int(round(times[what] * RATE)) for what in ("hold", "releases"))
        if last >= shown.count:
            raise KitError(f"{name}: the {side} hand is released after the clip has ended.")
        wrist = f"wrist.{side[0].upper()}"
        place, turn = shown.places[wrist][first], shown.turns[wrist][first]
        palm = place + turn.apply(self.palms.offsets[side])
        line, height, front = obstacle
        lies = place - [palm[0], height, palm[2]]
        leg = self.skeleton.leg
        return Hold(first, last, (palm[0] - line) / leg, (palm[2] - front) / leg, lies / leg, turn.as_quat())


def add_roaming(file, body, palms, base, writer, wanted=None):
    """Writes the parts of `base`, the arrays of a `roaming.mdca`, and those made of the animations of `file`, or of
    those `wanted`, for bodies of `body`. One with the name of a part that is there takes its place. Returns the new
    parts."""
    skeleton = Skeleton(file, body)
    converter = Converter(skeleton, bytes(body["muscles"][:, 0]).decode().split("\n"), palms)
    parts, credits = read_roaming(base, skeleton.names) if base is not None else ([], [])
    chosen = [entry for entry in file.animations() if not wanted or entry[0] in wanted]
    names = [name for name, _, _ in chosen]
    absent = sorted(set(wanted or ()) - set(names))
    if absent or not chosen:
        raise KitError(f"{file.path.name} has no animation {absent[0] if absent else ''}".rstrip() + ".")
    if len(set(names)) < len(names):
        raise KitError("There are two animations of the same name. Give each a name of its own.")
    made = [converter.part(*entry) for entry in chosen]
    parts = [part for part in parts if part.name not in names] + made
    if not any(part.tag == "go" for part in parts):
        raise KitError("Nothing shows how the character stands and walks. Add to a file that does, with --to.")
    write_roaming(parts, credits, skeleton.names, writer)
    return made
