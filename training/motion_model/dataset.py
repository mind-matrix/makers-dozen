"""A prepared dataset as training reads it: its manifest, features and captions, and batches cut from them."""

import dataclasses
import hashlib
import json
import pathlib

import numpy as np

from motion_model import layout

FORMAT = 2
TRAINING, VALIDATION, TEST = "training", "validation", "test"
RELEASE, PENDING, DEMO = "release", "pending", "demo"
LEAST_SPREAD = 0.05
MOST_SHARES = {"100style": 0.5, "sam": 0.25}
"""The largest part of a batch a source may take, for the sources with one."""


class DatasetError(ValueError):
    """A dataset that must not be trained on, and why."""


@dataclasses.dataclass(frozen=True)
class Segment:
    """One clip of a dataset and the captions that describe it."""

    name: str
    source: str
    take: str
    split: str
    frames: int
    captions: tuple
    features: pathlib.Path
    clip: pathlib.Path
    performer: str | None = None
    mirror_of: str | None = None
    style: str | None = None


def _is_approved(caption, captions):
    base = caption.get("rewrites")
    if base is None:
        return caption["reviewed"]
    return any(other["text"] == base and other.get("rewrites") is None and other["reviewed"] for other in captions)


@dataclasses.dataclass(frozen=True)
class Dataset:
    """The segments of a manifest with the sources they come from."""

    segments: tuple
    sources: tuple
    skeleton: layout.Skeleton
    manifest_sha256: str
    has_drafts: bool

    @classmethod
    def read(cls, directory, drafts=False):
        """Reads the manifest in `directory`. Refuses one of another version or feature layout, with a source for
        demonstrations only, with a take or a performer in two sets, or, unless `drafts` are welcome, with captions no
        person has approved."""
        directory = pathlib.Path(directory)
        data = (directory / "manifest.json").read_bytes()
        manifest = json.loads(data)
        if manifest.get("formatVersion") != FORMAT:
            raise DatasetError(f"{directory}: the manifest is not of version {FORMAT}")
        if manifest["featureLayout"] != layout.VERSION:
            raise DatasetError(f"{directory}: the features are of layout {manifest['featureLayout']}")
        for source in manifest["sources"]:
            if source["terms"] not in (RELEASE, PENDING):
                raise DatasetError(f"source {source['id']} is for demonstrations only and must not be trained on")
        listed = {source["id"] for source in manifest["sources"]}
        segments, unapproved = [], []
        for entry in manifest["segments"]:
            if entry["source"] not in listed:
                raise DatasetError(f"{entry['segment']} comes from {entry['source']}, which the manifest does not list")
            if not entry["captions"]:
                continue
            if not all(_is_approved(caption, entry["captions"]) for caption in entry["captions"]):
                unapproved.append(entry["segment"])
            segments.append(
                Segment(
                    name=entry["segment"],
                    source=entry["source"],
                    take=f"{entry['source']}/{entry['take']}",
                    split=entry["split"],
                    frames=entry["frames"],
                    captions=tuple(caption["text"] for caption in entry["captions"]),
                    features=directory / entry["features"],
                    clip=directory / entry["clip"],
                    performer=f"{entry['source']}/{entry['performer']}" if "performer" in entry else None,
                    mirror_of=entry.get("mirrorOf"),
                    style=entry.get("style"),
                )
            )
        if unapproved and not drafts:
            raise DatasetError(
                f"no person has approved the captions of {len(unapproved)} segments, {unapproved[0]} among them"
            )
        if not segments:
            raise DatasetError(f"{directory}: no segment has captions")
        check_sets(segments)
        skeleton = layout.Skeleton.of_clip(json.loads(segments[0].clip.read_text()))
        if list(skeleton.names) != manifest["bones"]:
            raise DatasetError(f"{directory}: the clips have other bones than the manifest")
        sources = tuple(manifest["sources"])
        return cls(tuple(segments), sources, skeleton, hashlib.sha256(data).hexdigest(), bool(unapproved))

    def of(self, split):
        """The segments of one set."""
        return tuple(segment for segment in self.segments if segment.split == split)

    @property
    def terms(self):
        """What the terms of each source allow, in the order of `sources`."""
        return tuple(source["terms"] for source in self.sources)

    @property
    def styles(self):
        """The names of the styles, sorted."""
        return tuple(sorted({segment.style for segment in self.segments if segment.style}))


def check_sets(segments):
    """Refuses segments of which a take, with its mirror images, or a performer is in two sets."""
    sets = {}
    for segment in segments:
        for whole in filter(None, (f"take {segment.take}", segment.performer and f"performer {segment.performer}")):
            if sets.setdefault(whole, segment.split) != segment.split:
                raise DatasetError(f"{whole} is in two sets, {sets[whole]} and {segment.split}")


def faces_a_way(bones):
    """Which numbers of a frame change with the direction a clip faces."""
    faces = np.zeros(layout.width(bones), dtype=bool)
    faces[[0, 2, 3, 4]] = True
    first, last = layout.ROOT, layout.contacts(bones).start
    faces[first:last:3] = faces[first + 2 : last : 3] = True
    return faces


def _moments(clips):
    """The mean and the mean square of the rows of `clips`, a clip at a time."""
    count = sum(len(clip) for clip in clips)
    total, square = 0.0, 0.0
    for clip in clips:
        clip = np.asarray(clip, dtype=np.float64)
        total, square = total + clip.sum(0), square + (clip**2).sum(0)
    return total / count, square / count


@dataclasses.dataclass(frozen=True)
class Statistics:
    """What normalises features, `mean` and `spread`, and the body stage's view of the path, `local_offset` and
    `local_scale`."""

    mean: np.ndarray
    spread: np.ndarray
    local_offset: np.ndarray
    local_scale: np.ndarray

    @classmethod
    def of(cls, clips, local_path):
        """The statistics of `clips` (each frames by numbers) as training sees them, facing every way as often: what
        turns with a clip has mean 0, and x and z share a spread. `local_path` gives a clip's path as its body feels
        it."""
        bones = layout.bones_of(clips[0].shape[1])
        mean, square = _moments(clips)
        faces = faces_a_way(bones)
        pairs = [(0, 2), (3, 4), *((x, x + 2) for x in range(layout.ROOT, layout.contacts(bones).start, 3))]
        for x, z in pairs:
            square[[x, z]] = square[[x, z]].mean()
        mean = np.where(faces, 0.0, mean)
        spread = np.sqrt(np.maximum(square - mean**2, 0.0)).clip(LEAST_SPREAD)
        middle, local_square = _moments([local_path(np.array(clip)) for clip in clips])
        scale = 1.0 / np.sqrt(np.maximum(local_square - middle**2, 0.0)).clip(LEAST_SPREAD)
        return cls(*(np.asarray(value, dtype=np.float32) for value in (mean, spread, middle, scale)))

    def write(self, path):
        text = json.dumps({key: value.tolist() for key, value in dataclasses.asdict(self).items()}, indent=1)
        pathlib.Path(path).write_text(text + "\n")

    @classmethod
    def read(cls, path):
        values = json.loads(pathlib.Path(path).read_text())
        return cls(**{key: np.array(value, dtype=np.float32) for key, value in values.items()})


def source_weights(segments, shares=None):
    """How likely each segment is to be drawn: all alike, but no source beyond its part of `shares`."""
    shares = MOST_SHARES if shares is None else shares
    counts = {}
    for segment in segments:
        counts[segment.source] = counts.get(segment.source, 0) + 1
    parts = {source: count / len(segments) for source, count in counts.items()}
    held = {}
    while True:
        free = [source for source in parts if source not in held]
        left = 1.0 - sum(held.values())
        total = sum(counts[source] for source in free)
        parts = held | {source: left * counts[source] / total for source in free}
        over = [source for source in free if parts[source] > shares.get(source, 1.0) + 1e-12]
        if not over or len(over) == len(free):
            break
        held |= {source: shares[source] for source in over}
    return np.array([parts[segment.source] / counts[segment.source] for segment in segments])
