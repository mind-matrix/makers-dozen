"""Finds which muscle moves each vertex of the body, how much, and which way the skin slopes over it.

The muscles are those `anatomy.py` draws and that of the neck. Each lifts the skin like a dome over its outline. A muscle
that shortens bunches up towards the end it holds on to, so every vertex also knows how far along the muscle it is. The
application decides how much each contracts.
"""

import dataclasses

import numpy as np

from anatomy import CHEST, OTHERS, Belly, Charts, Skin, curve, inside, vertex_normals
from landmarks import smoothstep
from relief import slopes, tangent_frames

STEEPEST = 60.0
"""The steepest slope that is kept, in shares of a muscle a metre."""
STEEPEST_ALONG = 60.0
"""The same for how fast a vertex gets further along its muscle, whose ends are 2 apart."""
EVENED = 0.011
"""How far around skin and fat even the muscles out, in metres."""

FIBRES = {
    "biceps": (0.0, 1.0), "triceps": (0.0, 1.0), "deltoid": (0.0, 1.0), "brachioradialis": (0.0, 1.0),
    "extensors": (0.0, 1.0), "flexors": (0.0, 1.0), "chest": (1.0, 0.0), "abdomen": (0.0, -1.0),
    "oblique": (0.0, -1.0), "back": (0.0, 1.0), "trapezius": (1.0, 0.0), "shoulderBlade": (1.0, 0.3),
    "spine": (0.0, 1.0), "quadriceps": (0.0, 1.0), "hamstrings": (0.0, 1.0), "calf": (0.0, 1.0), "shin": (0.0, 1.0),
}
"""The muscles and the way each runs on its chart, from the end it holds on to to the one it pulls."""

NECK = (np.array([0.062, 0.655, 0.018]), np.array([0.018, 0.520, 0.062]))
"""The neck's muscle on the left, from behind the ear to the breastbone."""
NECK_WIDTH = 0.0115


def muscle_names():
    return [f"{name}.{side}" for side in "LR" for name in (*FIBRES, "neck")]


def swelling(share, span):
    """0 before a muscle starts and after it ends, 1 where it is thickest, and smooth between."""
    start, thickest, end = span
    return smoothstep(start, thickest, share) * (1.0 - smoothstep(thickest, end, share))


def neck_share(surface, side):
    start, end = (place * [1.0 if side == "L" else -1.0, 1.0, 1.0] for place in NECK)
    along = end - start
    share = (surface - start) @ along / (along @ along)
    away = np.linalg.norm(surface - start - np.clip(share, 0.0, 1.0)[:, None] * along, axis=1)
    return swelling(share, (0.0, 0.6, 1.08)) * np.exp(-((away / NECK_WIDTH) ** 2)), np.clip(share * 2.0 - 1.0, -1.0, 1.0)


def dome(chart, shape):
    """How far a contracting muscle of the outline `shape` lifts the skin, 1 where it does most."""
    places, usable = chart.places[shape.chart]
    outline = curve(np.array(shape.outline, dtype=float) * [chart.scales[shape.chart], 1.0], True)
    within = np.flatnonzero(usable & (places > outline.min(axis=0)).all(axis=1) & (places < outline.max(axis=0)).all(axis=1))
    within = within[inside(outline, places[within])]
    if len(within) == 0:
        return np.zeros(len(places))
    away = np.linalg.norm(places[within][:, None] - outline[None], axis=2).min(axis=1)
    lift = chart.lift(dataclasses.replace(shape, height=1.0, rise=float(away.max()), fades=(), uneven=0.0))
    return lift


def muscle_share(chart, name, skin):
    """How much the muscle `name` moves each point, and how far along it that is, from -1 to 1."""
    bellies = [shape for shape in (CHEST | OTHERS)[name] if isinstance(shape, Belly)]
    share = skin.even(np.max([dome(chart, shape) for shape in bellies], axis=0), EVENED)
    places, _ = chart.places[bellies[0].chart]
    way = np.array(FIBRES[name]) / np.linalg.norm(FIBRES[name])
    drawn = [np.array(shape.outline) * [chart.scales[shape.chart], 1.0] @ way for shape in bellies]
    first, last = min(ends.min() for ends in drawn), max(ends.max() for ends in drawn)
    return share / max(share.max(), 1e-6), np.clip((places @ way - first) / (last - first) * 2.0 - 1.0, -1.0, 1.0)


def render_muscles(surface, trained, faces, weights, names, places, sources, uvs, triangles):
    """The muscle of each render vertex; how much it follows it, from 0 to 1, how steeply that rises along the tangent and
    the bitangent, over `STEEPEST`, and how far along the muscle it is, from -1 to 1; and how steeply the latter rises,
    over `STEEPEST_ALONG`. `trained` is the surface the muscles are drawn on, whose joints are at `places` by name."""
    normals = vertex_normals(trained, faces)
    limbs = [weights[:, [k for k, name in enumerate(names) if name.startswith(starts)]].sum(axis=1)
             for starts in (("upperarm", "lowerarm", "wrist", "finger", "metacarpal"),
                            ("upperleg", "lowerleg", "foot"))]
    skin = Skin(trained, faces)
    found = []
    for side, sign in (("L", 1.0), ("R", -1.0)):
        chart = Charts(trained, normals, places, *limbs, sign)
        found += [muscle_share(chart, name, skin) for name in FIBRES] + [neck_share(surface, side)]
    shares, along = (np.stack(values, axis=1) for values in zip(*found))
    order = np.argsort(-shares, axis=1)
    most = np.take_along_axis(shares, order[:, :2], axis=1)
    share = most[:, 0] - most[:, 1]
    own = np.take_along_axis(along, order[:, :1], axis=1)[:, 0]
    tangent, bitangent = tangent_frames(trained, normals, sources, uvs, triangles)
    ways = lambda slope, steepest: [np.clip((slope[sources] * way).sum(axis=1) / steepest, -1.0, 1.0)
                                    for way in (tangent, bitangent)]
    slope = slopes(trained, normals, faces, share)
    further = np.zeros_like(slope)
    for muscle in range(shares.shape[1]):
        mine = order[:, 0] == muscle
        further[mine] = slopes(trained, normals, faces, along[:, muscle])[mine]
    print(f"muscles: {np.count_nonzero(share > 0.02)} vertices, steepest slope {np.linalg.norm(slope, axis=1).max():.0f}/m, "
          f"{np.linalg.norm(further[share > 0.02], axis=1).max():.0f}/m along")
    follows = np.stack([share[sources], *ways(slope, STEEPEST), own[sources]], axis=1)
    return order[sources, 0].astype(np.uint8), follows, np.stack(ways(further, STEEPEST_ALONG), axis=1)
