"""Turns world features back into clips and reads clips as arrays."""

import json
import pathlib

import numpy as np
from scipy.spatial.transform import Rotation

from motion_model import layout

FORMAT = 1


def world_rotations(features):
    """The bones' world rotations (frames, bones, 3, 3) in `features` (frames by numbers, in metres), made true ones."""
    bones = layout.bones_of(features.shape[1])
    columns = np.asarray(features[:, layout.rotations(bones)], dtype=np.float64).reshape(len(features), bones, 2, 3)
    first = columns[:, :, 0] / np.linalg.norm(columns[:, :, 0], axis=-1, keepdims=True).clip(1e-9)
    second = columns[:, :, 1] - (first * columns[:, :, 1]).sum(-1, keepdims=True) * first
    second /= np.linalg.norm(second, axis=-1, keepdims=True).clip(1e-9)
    return np.stack([first, second, np.cross(first, second)], axis=-1)


def joint_places(features, skeleton):
    """Where the joints of the clip in `features` are (frames, bones, 3): the root where the features have it, the
    others where the bones' rotations put them."""
    turns = world_rotations(features)
    start = layout.positions(len(skeleton.names)).start
    places = np.zeros(turns.shape[:3])
    places[:, 0, [0, 2]] = features[:, [0, 2]] + features[:, [start, start + 2]]
    places[:, 0, 1] = features[:, 1]
    for bone, parent in enumerate(skeleton.parents[1:], 1):
        places[:, bone] = places[:, parent] + turns[:, parent] @ skeleton.rest_offsets[bone]
    return places


def clip_json(features, skeleton, name, provenance, seconds=layout.FRAME_SECONDS):
    """The `.clip.json` content of the clip in `features`, with `provenance` (source, take, licence, attribution,
    terms)."""
    turns = world_rotations(features)
    own = turns.copy()
    for bone, parent in enumerate(skeleton.parents):
        if parent >= 0:
            own[:, bone] = turns[:, parent].transpose(0, 2, 1) @ turns[:, bone]
    quaternions = Rotation.from_matrix(own.reshape(-1, 3, 3)).as_quat(canonical=True).reshape(len(features), -1)
    bones = [
        {
            "name": bone,
            "parent": parent,
            "restRotation": list(map(float, turn)),
            "restTranslation": list(map(float, offset)),
        }
        for bone, parent, turn, offset in zip(
            skeleton.names, skeleton.parents, skeleton.rest_rotations, skeleton.rest_offsets
        )
    ]
    return {
        "formatVersion": FORMAT,
        "name": name,
        "frameSeconds": seconds,
        "mirrored": False,
        "provenance": provenance,
        "bones": bones,
        "rootPositions": joint_places(features, skeleton)[:, 0].tolist(),
        "rotations": quaternions.tolist(),
        "contacts": (features[:, layout.contacts(len(bones))] > 0.5).tolist(),
    }


def write_dataset(directory, clips, skeleton, source):
    """Writes `clips` (name, features, captions) as a dataset of the one `source` (id, licence, attribution, terms)
    whose segments `md motion digest` reads."""
    directory = pathlib.Path(directory)
    segments = []
    for name, features, captions in clips:
        segment = f"{source['id']}/{name}"
        paths = {"clip": f"clips/{segment}.clip.json", "features": f"features/{segment}.npy"}
        for path in paths.values():
            (directory / path).parent.mkdir(parents=True, exist_ok=True)
        origin = {key: source[key] for key in ("licence", "attribution", "terms")} | {
            "source": source["id"],
            "take": name,
        }
        (directory / paths["clip"]).write_text(json.dumps(clip_json(features, skeleton, name, origin)))
        np.save(directory / paths["features"], np.asarray(features, dtype=np.float32))
        segments.append(
            {
                "segment": segment, "source": source["id"], "take": name, "licence": source["licence"],
                "attribution": source["attribution"], "split": "test", "frames": len(features),
                "captions": [{"text": text, "author": "model", "by": "prompt", "reviewed": False} for text in captions],
            } | paths
        )  # fmt: skip
    manifest = {
        "formatVersion": 2, "featureLayout": layout.VERSION, "featureWidth": layout.width(len(skeleton.names)),
        "frameSeconds": layout.FRAME_SECONDS, "bones": list(skeleton.names), "sources": [source], "takes": [],
        "segments": segments,
    }  # fmt: skip
    (directory / "manifest.json").write_text(json.dumps(manifest, indent=1))
