"""Writes the skins the character creator blends (`skins/tones.png`, `skins/detail.jpg`, `skins.mdca`) and the maps they
share (`skin_surface.png`, `skin_pores.png`).

    python export_skins.py --skins <makehuman data>/skins/textures --anny ../../data/anny --body ../../data/creator/body.mdca \
        --out ../../data/creator

The skins are MakeHuman's photographic skins for three ages, three ancestries and two sexes. Hair painted on the scalp
and the eyes painted between the lids are filled with the skin around them, because the application grows real strands
and draws real eyes.

A blend averages the logarithm of the light the skins reflect. So the skins are taken apart into what is cheap to blend:
each skin's colour at a low resolution, a tile of `tones.png`, and what is left at full resolution, which is brightness
only and is written as a sum of `DETAILS` images all skins share, the channels of `detail.jpg`. `skins.mdca` holds how
much of each every skin takes.

`skin_surface.png` holds the slopes of a scanned face's wrinkles (red, green), the lips and nails
(blue) and how matt the skin is (alpha); `skin_pores.png` a tile of pore slopes (red, green) and depth (blue).
"""

import argparse
import concurrent.futures
import pathlib

import cv2
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

from container import ArrayWriter, read_arrays
from follicles import scalp_mask

SIZE = 2048
QUALITY = 86
TONE_SIZE = 256
TONE_COLUMNS = 6
DETAILS = 3
BRIGHTNESS = np.array([0.35, 0.5, 0.15], dtype=np.float32)
DARKEST = 1e-3
SOURCES = {
    "young_african": "young_darkskinned_{sex}_diffuse",
    "young_asian": "young_lightskinned_{sex}_diffuse3",
    "young_caucasian": "young_lightskinned_{sex}_diffuse",
    "middle_african": "middleage_darkskinned_{sex}_diffuse",
    "middle_asian": "middleage_lightskinned_{sex}_diffuse2",
    "middle_caucasian": "middleage_lightskinned_{sex}_diffuse",
    "old_african": "old_darkskinned_{sex}_diffuse",
    "old_asian": "old_lightskinned_{sex}_diffuse2",
    "old_caucasian": "old_lightskinned_{sex}_diffuse",
}
COMPLEXIONS = {
    "african": {"male": (104, 70, 52), "female": (116, 79, 60)},
    "asian": {"male": (196, 150, 121), "female": (205, 161, 134)},
    "caucasian": {"male": (201, 151, 126), "female": (201, 152, 128)},
}
EVENED = 0.55
EVENED_HUE = 0.85
EYES = ((1711, 1129), (1711, 984))
EYE_SPAN = (11.0, 40.0)
GRAIN_FROM = (slice(260, 772), slice(420, 1132))
SCALP_REACH = 26
RELIEF_SLOPE = 0.0011


def push_pull(image, known):
    """`image` with the pixels where `known` is 0 filled smoothly from the ones around them."""
    if min(image.shape[:2]) <= 2:
        total = max(float(known.sum()), 1e-6)
        mean = (image * known[..., None]).sum(axis=(0, 1)) / total
        return np.where(known[..., None] > 0, image, mean)
    half = (image.shape[1] // 2, image.shape[0] // 2)
    weight = cv2.resize(known, half, interpolation=cv2.INTER_AREA)
    small = cv2.resize(image * known[..., None], half, interpolation=cv2.INTER_AREA)
    small = small / np.maximum(weight, 1e-6)[..., None]
    coarse = push_pull(small, np.minimum(weight * 4.0, 1.0) * (weight > 0))
    coarse = cv2.resize(coarse, (image.shape[1], image.shape[0]), interpolation=cv2.INTER_LINEAR)
    return image * known[..., None] + coarse * (1 - known[..., None])


def rasterize(uvs, triangles, values, size):
    """`values` of the vertices interpolated over their triangles in texture space, and where the triangles are."""
    image = np.zeros((size, size, values.shape[1]), dtype=np.float32)
    covered = np.zeros((size, size), dtype=np.uint8)
    points = uvs * size - 0.5
    for triangle in triangles:
        corners = points[triangle]
        low = np.maximum(np.floor(corners.min(axis=0)).astype(int), 0)
        high = np.minimum(np.ceil(corners.max(axis=0)).astype(int) + 1, size)
        x, y = np.meshgrid(np.arange(low[0], high[0]), np.arange(low[1], high[1]))
        (ax, ay), (bx, by), (cx, cy) = corners
        area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay)
        if abs(area) < 1e-9:
            continue
        second = ((x - ax) * (cy - ay) - (cx - ax) * (y - ay)) / area
        third = ((bx - ax) * (y - ay) - (x - ax) * (by - ay)) / area
        first = 1 - second - third
        inside = (first >= -0.02) & (second >= -0.02) & (third >= -0.02)
        blend = np.stack([first, second, third], axis=-1) @ values[triangle]
        image[y[inside], x[inside]] = blend[inside]
        covered[y[inside], x[inside]] = 1
    return image, covered


def to_light(image):
    value = np.clip(image, 0, 255) / 255.0
    return np.where(value <= 0.04045, value / 12.92, ((value + 0.055) / 1.055) ** 2.4).astype(np.float32)


def from_light(light):
    value = np.clip(light, 0, 1)
    return np.where(value <= 0.0031308, value * 12.92, 1.055 * value ** (1 / 2.4) - 0.055) * 255.0


def around(light, islands, reach):
    """The mean of `light` over the islands within `reach` texels."""
    small = (SIZE // 8, SIZE // 8)
    blur = lambda image: cv2.GaussianBlur(cv2.resize(image, small, interpolation=cv2.INTER_AREA), (0, 0), reach / 8.0)
    mean = blur(light * islands[..., None]) / np.maximum(blur(islands), 1e-3)[..., None]
    return cv2.resize(mean, (SIZE, SIZE), interpolation=cv2.INTER_CUBIC)


def balance(image, islands, complexion):
    """`image` without the shading and blotches photographed into it, its skin of the colour `complexion`."""
    light = to_light(image)
    even = np.clip(around(light, islands, 170.0) / np.maximum(around(light, islands, 24.0), 1e-3), 0.4, 2.5)
    brightness = (even @ np.array([0.30, 0.59, 0.11], dtype=np.float32))[..., None]
    even = brightness**EVENED * (even / brightness) ** EVENED_HUE
    light = light * even
    skin = np.median(light[islands > 0], axis=0)
    return from_light(light * (to_light(np.array(complexion, dtype=np.float32)) / skin))


def clean(source, complexion, islands, scalp, slits):
    """The skin photographed in `source` without its hair and eyes: the logarithm of the light it reflects."""
    image = np.asarray(Image.open(source).convert("RGB").resize((SIZE, SIZE), Image.LANCZOS)).astype(np.float32)
    keep = islands * (1.0 - np.clip(scalp * 3.0, 0, 1)) * (1.0 - np.clip(slits * 2.0, 0, 1))
    filled = push_pull(image, keep.astype(np.float32))
    smooth = cv2.GaussianBlur(filled, (0, 0), 5.0)
    patch = image[GRAIN_FROM]
    grain = patch - cv2.GaussianBlur(patch, (0, 0), 6.0)
    grain = np.concatenate([grain, grain[:, ::-1]], axis=1)
    grain = np.concatenate([grain, grain[::-1]], axis=0)
    repeats = (SIZE // grain.shape[0] + 1, SIZE // grain.shape[1] + 1, 1)
    grain = np.tile(grain, repeats)[:SIZE, :SIZE]
    blend = np.clip(scalp, 0, 1)[..., None]
    result = image * (1 - blend) + (smooth + grain * 0.8) * blend
    lids = np.clip(slits, 0, 1)[..., None]
    result = result * (1 - lids) + (smooth * np.array([1.0, 0.92, 0.90], dtype=np.float32)) * lids
    result = balance(result, islands, complexion).astype(np.float32)
    result = np.where(islands[..., None] > 0, result, push_pull(result, islands))
    return np.log(np.maximum(to_light(result), DARKEST)).astype(np.float32)


def take_apart(logs, out):
    """Writes the skins whose light has the logarithms `logs` as tones, shared details and the share of each."""
    tones, details, gains = [], [], []
    for log in logs:
        tone = cv2.resize(log, (TONE_SIZE, TONE_SIZE), interpolation=cv2.INTER_AREA)
        left = log - cv2.resize(tone, (SIZE, SIZE), interpolation=cv2.INTER_LINEAR)
        detail = left @ BRIGHTNESS
        gains.append((left * detail[..., None]).sum(axis=(0, 1)) / (detail**2).sum())
        tones.append(tone)
        details.append(detail)
    details = np.stack(details).reshape(len(logs), -1)
    _, vectors = np.linalg.eigh(details @ details.T)
    shares = vectors[:, ::-1][:, :DETAILS]
    shared = shares.T @ details
    reach = np.percentile(np.abs(shared), 99.97, axis=1)
    folded = np.clip(shared / reach[:, None], -1, 1)
    folded = np.sign(folded) * np.sqrt(np.abs(folded))
    folder = out / "skins"
    folder.mkdir(parents=True, exist_ok=True)
    image = np.uint8(np.round(folded.T.reshape(SIZE, SIZE, DETAILS) * 127) + 128)
    Image.fromarray(image).save(folder / "detail.jpg", quality=QUALITY, subsampling=0, optimize=True)
    rows = [np.hstack(tones[first : first + TONE_COLUMNS]) for first in range(0, len(tones), TONE_COLUMNS)]
    atlas = np.uint8(np.round(from_light(np.exp(np.vstack(rows)))))
    Image.fromarray(atlas).save(folder / "tones.png", optimize=True)
    writer = ArrayWriter()
    writer.add("detailShares", (shares * reach).astype(np.float32))
    writer.add("detailColour", np.mean(gains, axis=0).astype(np.float32).reshape(1, 3))
    writer.write(out / "skins.mdca")


def slopes(height, scale, wrap):
    mode = "wrap" if wrap else "nearest"
    moved = lambda dy, dx: np.roll(height, (dy, dx), (0, 1)) if mode == "wrap" else np.pad(height, 1, mode="edge")[
        1 - dy : height.shape[0] + 1 - dy, 1 - dx : height.shape[1] + 1 - dx
    ]
    across = (moved(0, -1) - moved(0, 1)) * 0.5 * scale
    down = (moved(-1, 0) - moved(1, 0)) * 0.5 * scale
    return across, down


def encode(value):
    return np.uint8(np.clip(value * 127.5 + 127.5 + 0.5, 0, 255))


def shared_maps(anny, places, covered, out):
    relief = np.asarray(Image.open(anny / "face_relief.png")).astype(np.float64) - 32768.0
    relief = np.where(np.abs(relief) < 40, 0.0, relief)
    relief = gaussian_filter(relief, 1.7) - gaussian_filter(relief, 8.0)
    across, down = slopes(relief, RELIEF_SLOPE * 2.0, False)
    regions = np.asarray(Image.open(anny / "skin_regions.png").convert("RGBA").resize((SIZE, SIZE), Image.BICUBIC))
    lips = gaussian_filter(regions[..., 0].astype(np.float64), 2.0)
    nails = regions[..., 1].astype(np.float64)
    x, y, z = np.abs(places[..., 0]), places[..., 1], places[..., 2]
    blob = lambda cx, cy, cz, r: np.exp(-(((x - cx) ** 2 + (y - cy) ** 2 + (z - cz) ** 2) / (r * r)))
    oily = np.maximum.reduce(
        [
            0.85 * blob(0.0, 0.775, 0.142, 0.032),
            1.0 * blob(0.0, 0.700, 0.160, 0.020),
            0.75 * blob(0.0, 0.725, 0.150, 0.016),
            0.6 * blob(0.0, 0.632, 0.142, 0.016),
            0.5 * blob(0.045, 0.712, 0.118, 0.018),
        ]
    )
    matt = np.where(y > 0.58, 0.62, 0.78) - 0.30 * oily * (y > 0.58)
    matt = np.where(covered > 0, matt, 0.7)
    surface = np.stack(
        [
            encode(across),
            encode(down),
            np.uint8(np.clip(np.maximum(lips, nails * 0.5), 0, 255)),
            np.uint8(np.clip(matt * 255, 0, 255)),
        ],
        axis=-1,
    )
    Image.fromarray(surface[::2, ::2] // 2 + surface[1::2, 1::2] // 2, "RGBA").save(out / "skin_surface.png")
    pores = np.asarray(Image.open(anny / "skin_pores.png")).astype(np.float64) / 65535.0
    pores = pores - gaussian_filter(pores, 12.0, mode="wrap")
    across, down = slopes(pores, 2.6, True)
    tile = np.stack([encode(across), encode(down), np.uint8(np.clip(pores * 1.2 + 0.6, 0, 1) * 255)], axis=-1)
    Image.fromarray(tile, "RGB").save(out / "skin_pores.png")
    print("relief slopes", np.percentile(np.abs(across), 99), "maps written")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--skins", type=pathlib.Path, required=True)
    parser.add_argument("--anny", type=pathlib.Path, required=True)
    parser.add_argument("--body", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    options = parser.parse_args()

    body = read_arrays(options.body)
    surface = np.zeros((len(body["stencilRows"]) - 1, 3))
    rows = np.repeat(np.arange(len(surface)), np.diff(body["stencilRows"][:, 0].astype(np.int64)))
    cage = body["cageTemplate"].astype(np.float64)
    np.add.at(surface, rows, cage[body["stencilVertices"][:, 0]] * body["stencilWeights"])
    places, covered = rasterize(
        body["renderUvs"] / 65535.0, body["triangles"].astype(np.int64), surface[body["renderSources"][:, 0]], SIZE
    )
    shared_maps(options.anny, places, covered, options.out)

    painted = scalp_mask(options.skins)
    painted = cv2.dilate(np.float32(painted > 0.3), cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * SCALP_REACH + 1,) * 2))
    ears = np.zeros_like(painted)
    for centre in ((1742, 1343), (1742, 770)):
        cv2.ellipse(ears, centre, (46, 48), 0, 0, 360, 1.0, -1)
    scalp = cv2.GaussianBlur(painted * (1 - ears), (0, 0), 10.0)
    slits = np.zeros((SIZE, SIZE), dtype=np.float32)
    for centre in EYES:
        cv2.ellipse(slits, centre, (int(EYE_SPAN[0]), int(EYE_SPAN[1])), 0, 0, 360, 1.0, -1)
    slits = cv2.GaussianBlur(slits, (0, 0), 6.0)
    islands = covered.astype(np.float32)

    jobs = [
        (options.skins / f"{pattern.format(sex=sex)}.png", COMPLEXIONS[name.split("_")[1]][sex])
        for name, pattern in SOURCES.items()
        for sex in ("male", "female")
    ]
    with concurrent.futures.ProcessPoolExecutor(4) as pool:
        logs = list(pool.map(clean, *zip(*jobs), *([item] * len(jobs) for item in (islands, scalp, slits))))
    take_apart(logs, options.out)


if __name__ == "__main__":
    main()
