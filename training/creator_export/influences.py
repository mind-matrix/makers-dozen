"""Turns shares of influence into the few whole numbers that shaders read."""

import numpy as np

INFLUENCES = 8
NODES = 4


def strongest(weights):
    """The strongest influences of each vertex as joint indices and weights that sum to 255. The four strongest are at
    the even places, where shaders read them first."""
    order = np.argsort(-weights, axis=1)[:, :INFLUENCES]
    kept = np.take_along_axis(weights, order, axis=1)
    kept /= kept.sum(axis=1, keepdims=True)
    whole = np.floor(kept * 255).astype(int)
    whole[:, 0] += 255 - whole.sum(axis=1)
    order = np.where(whole > 0, order, order[:, :1])
    places = np.argsort(np.concatenate([np.arange(0, INFLUENCES, 2), np.arange(1, INFLUENCES, 2)]))
    return order[:, places].astype(np.uint8 if weights.shape[1] <= 256 else np.uint16), whole[:, places].astype(
        np.uint8
    )


def strongest_nodes(shares):
    """The four strongest of `shares` for each vertex, as `strongest` gives joints but in order."""
    order = np.argsort(-shares, axis=1)[:, :NODES]
    kept = np.take_along_axis(shares, order, axis=1)
    whole = np.floor(kept / kept.sum(axis=1, keepdims=True) * 255).astype(int)
    whole[:, 0] += 255 - whole.sum(axis=1)
    return order.astype(np.uint8 if shares.shape[1] <= 256 else np.uint16), whole.astype(np.uint8)


def ahead_of_the_rest(shares, count=4):
    """The `count` largest shares of every row less the next one, so that they fade out before others take over."""
    order = np.argsort(-shares, axis=1)[:, : count + 1]
    most = np.take_along_axis(shares, order, axis=1)
    kept = np.zeros_like(shares)
    np.put_along_axis(kept, order[:, :count], most[:, :count] - most[:, count:] + 1e-6, axis=1)
    return kept / kept.sum(axis=1, keepdims=True)
