"""Changes to the template body's face that a recipe scales from -1 to 1."""

import numpy as np

from landmarks import smoothstep


def _ball(points, centre, radius):
    """1 at `centre` falling to 0 at `radius` (one per axis, or one for all), mirrored across the body."""
    folded = points * np.array([1.0, 1.0, 1.0])
    folded[:, 0] = np.abs(folded[:, 0])
    distance = np.linalg.norm((folded - np.array(centre)) / np.asarray(radius), axis=1)
    return 1.0 - smoothstep(0.0, 1.0, distance)


def face_shapes(points, eyes):
    """The offsets of `points` for each shape, by the name its number has in a recipe."""
    x, y, z = points.T
    side = np.sign(x)
    zero = np.zeros(len(points))
    offsets = lambda dx, dy, dz: np.stack([dx + zero, dy + zero, dz + zero], axis=1)
    shapes = {}
    weight = _ball(points, (0.0, 0.691, 0.150), (0.030, 0.026, 0.040))
    shapes["noseWidth"] = offsets(x * 0.34 * weight, 0, 0)
    weight = _ball(points, (0.0, 0.692, 0.163), (0.030, 0.030, 0.034))
    shapes["noseLength"] = offsets(0, -0.0030 * weight, 0.0075 * weight)
    weight = _ball(points, (0.0, 0.719, 0.150), (0.018, 0.034, 0.030))
    shapes["noseBridge"] = offsets(0, 0, 0.0065 * weight)
    band = np.exp(-(((y - 0.652) / 0.026) ** 2)) * smoothstep(0.015, 0.055, np.abs(x))
    band *= smoothstep(-0.01, 0.05, z) * (1.0 - smoothstep(0.12, 0.16, z) * 0.5)
    shapes["jawWidth"] = offsets(side * 0.0085 * band, 0, 0)
    weight = _ball(points, (0.0, 0.628, 0.132), (0.050, 0.034, 0.055))
    shapes["chinLength"] = offsets(0, -0.0085 * weight, 0.0030 * weight)
    weight = _ball(points, (0.052, 0.700, 0.100), (0.032, 0.026, 0.045))
    shapes["cheekbones"] = offsets(side * 0.0045 * weight, 0.0008 * weight, 0.0040 * weight)
    weight = _ball(points, (0.0, 0.661, 0.147), (0.036, 0.017, 0.030))
    shapes["lipFullness"] = offsets(0, (y - 0.661) * 0.55 * weight, 0.0030 * weight)
    total = np.zeros_like(points)
    for eye in eyes:
        offset = points - eye
        weight = 1.0 - smoothstep(0.017, 0.034, np.linalg.norm(offset, axis=1))
        total += offset * 0.11 * weight[:, None]
    shapes["eyeSize"] = total
    total = np.zeros_like(points)
    for eye in eyes:
        offset = points - eye
        weight = 1.0 - smoothstep(0.015, 0.036, np.linalg.norm(offset, axis=1))
        total[:, 1] += offset[:, 0] * np.sign(eye[0]) * 0.13 * weight
    shapes["eyeTilt"] = total
    weight = _ball(points, (0.032, 0.752, 0.137), (0.036, 0.022, 0.040))
    shapes["browHeight"] = offsets(0, 0.0050 * weight, 0)
    ear = smoothstep(0.0705, 0.078, np.abs(x)) * smoothstep(0.672, 0.684, y) * (1.0 - smoothstep(0.752, 0.764, y))
    root = np.stack([side * 0.071, np.full(len(x), 0.715), np.full(len(x), 0.050)], axis=1)
    shapes["earSize"] = (points - root) * 0.24 * ear[:, None]
    return shapes
