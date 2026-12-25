import json
import stat

import numpy as np
import pytest

from motion_model import layout
from motion_model.evaluate import Asked, judged, obeyed

SKELETON = layout.Skeleton(("root", "head"), (-1, 0), np.tile([0.0, 0.0, 0.0, 1.0], (2, 1)), np.zeros((2, 3)))
SOURCE = {"id": "made", "licence": "MIT", "attribution": "someone", "terms": "pending"}
DIGEST = """#!/usr/bin/env python3
import json, pathlib, sys
directory = pathlib.Path(sys.argv[sys.argv.index("--dataset") + 1])
found = {}
for entry in json.loads((directory / "manifest.json").read_text())["segments"]:
    clip = json.loads((directory / entry["clip"]).read_text())
    runs = clip["rootPositions"][-1][2] > 1.0
    texts = [each["text"] for each in entry["captions"] if "waves" not in each["text"]]
    wrong = [text for text in texts if ("runs" in text) != runs]
    found[entry["segment"]] = {"disagreements": {text: ["the body does otherwise"] for text in wrong}}
(directory / "digest.json").write_text(json.dumps({"segments": found}))
"""


def clip(far):
    rows = np.zeros((10, layout.width(2)), dtype=np.float32)
    rows[:, 2] = np.linspace(0.0, far, 10)
    rows[:, 3] = 1.0
    rows[:, layout.rotations(2)] = np.tile([1.0, 0.0, 0.0, 0.0, 1.0, 0.0], 2)
    return rows


@pytest.fixture
def md(tmp_path):
    path = tmp_path / "md"
    path.write_text(DIGEST)
    path.chmod(path.stat().st_mode | stat.S_IXUSR)
    return path


def test_only_prompts_the_check_has_a_view_on_count(md, tmp_path):
    texts = ["a man runs", "a man stands", "a man waves"]
    can_judge = judged(md, tmp_path / "varied", texts, [clip(0.0), clip(3.0)], SKELETON, SOURCE)
    assert can_judge == {"a man runs", "a man stands"}
    asked = [Asked(str(row), text, 10, text) for row, text in enumerate(texts)]
    found = obeyed(md, tmp_path / "made", [clip(3.0), clip(3.0), clip(3.0)], asked, can_judge, SKELETON, SOURCE)
    assert found["judged"] == 2
    assert found["obeyed"] == 0.5
    assert found["wrong"] == {"1": ["a man stands", "the body does otherwise"]}
    assert (
        json.loads((tmp_path / "made" / "manifest.json").read_text())["segments"][0]["captions"][0]["reviewed"] is False
    )
