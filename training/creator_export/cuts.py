"""Lets textures meet without an edge where they are cut into patches."""

import cv2
import numpy as np
from scipy.ndimage import label

from landmarks import smoothstep

CUT_SIZE = 512
CUT_REACH = (6.0, 52.0)


def resized(image, size, how):
    """`image`, of any number of channels, at `size`."""
    return cv2.resize(image, size, interpolation=how).reshape(size[1], size[0], *image.shape[2:])


def push_pull(image, known):
    """`image` with the pixels where `known` is 0 filled smoothly from the ones around them."""
    if min(image.shape[:2]) <= 2:
        total = max(float(known.sum()), 1e-6)
        mean = (image * known[..., None]).sum(axis=(0, 1)) / total
        return np.where(known[..., None] > 0, image, mean)
    half = (image.shape[1] // 2, image.shape[0] // 2)
    weight = resized(known, half, cv2.INTER_AREA)
    small = resized(image * known[..., None], half, cv2.INTER_AREA)
    small = small / np.maximum(weight, 1e-6)[..., None]
    coarse = push_pull(small, np.minimum(weight * 4.0, 1.0) * (weight > 0))
    coarse = resized(coarse, (image.shape[1], image.shape[0]), cv2.INTER_LINEAR)
    return image * known[..., None] + coarse * (1 - known[..., None])


def cuts_of(sources, uvs, shown):
    """Where the part `shown` of a texture is cut: the texels of the vertices drawn more than once, at `CUT_SIZE`, which
    vertex of the surface each is and which patch of the texture it lies on."""
    patches, _ = label(cv2.resize(shown, (CUT_SIZE, CUT_SIZE), interpolation=cv2.INTER_NEAREST))
    texels = np.clip((uvs * CUT_SIZE).astype(int), 0, CUT_SIZE - 1)
    around = [np.roll(patches, (dy, dx), (0, 1)) for dy in (-2, 0, 2) for dx in (-2, 0, 2)]
    patch = np.max([image[texels[:, 1], texels[:, 0]] for image in around], axis=0)
    drawn = np.bincount(sources, weights=patch > 0, minlength=sources.max() + 1)
    cut = (patch > 0) & (drawn[sources] > 1)
    return patches, texels[cut], sources[cut], patch[cut]


def meeting_at_cuts(log, cuts):
    """The logarithm `log` of a texture with both sides of every cut equally light, evened out over `CUT_REACH` texels."""
    patches, texels, sources, patch_of = cuts
    small = cv2.resize(log, (CUT_SIZE, CUT_SIZE), interpolation=cv2.INTER_AREA)
    change = np.zeros_like(small)
    tones = np.zeros((len(texels), 3), dtype=np.float32)
    numbers = np.unique(patch_of)
    for number in numbers:
        own = patch_of == number
        here = (patches == number).astype(np.float32)
        light = cv2.GaussianBlur(small * here[..., None], (0, 0), 3.0)
        light /= np.maximum(cv2.GaussianBlur(here, (0, 0), 3.0), 1e-3)[..., None]
        tones[own] = light[texels[own, 1], texels[own, 0]]
    count = np.bincount(sources).astype(np.float32)
    mean = np.stack([np.bincount(sources, weights=tones[:, k]) for k in range(3)], axis=1) / np.maximum(count, 1)[:, None]
    for number in numbers:
        own = patch_of == number
        wanted = np.zeros((CUT_SIZE, CUT_SIZE, 3), dtype=np.float32)
        there = np.zeros((CUT_SIZE, CUT_SIZE), dtype=np.float32)
        np.add.at(wanted, (texels[own, 1], texels[own, 0]), mean[sources[own]] - tones[own])
        np.add.at(there, (texels[own, 1], texels[own, 0]), 1.0)
        far = cv2.distanceTransform(np.uint8(there == 0), cv2.DIST_L2, 5)
        weight = np.maximum(cv2.GaussianBlur(there, (0, 0), 7.0), 1e-9)[..., None]
        spread = cv2.GaussianBlur(wanted, (0, 0), 7.0) / weight
        fade = 1.0 - smoothstep(*CUT_REACH, far)
        change += spread * (fade * (patches == number))[..., None]
    known = (patches > 0).astype(np.float32)
    return log + cv2.resize(push_pull(change, known), log.shape[1::-1], interpolation=cv2.INTER_LINEAR).astype(np.float32)
