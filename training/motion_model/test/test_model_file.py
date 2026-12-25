import json

import numpy as np
import pytest
import torch

from motion_model import fixtures, layout
from motion_model.model_file import ModelReader, read_motion_model, read_text_model
from motion_model.sampling import Condition, Guidance, sample
from motion_model.scorer import faced_forward, turned
from motion_model.text_encoder import encode

BONES = ("root", "leg", "foot")


@pytest.fixture(scope="module")
def folder(tmp_path_factory):
    rest = {
        "bones": [
            {
                "name": name,
                "parent": index - 1,
                "restTranslation": [0.0, 0.5, 0.1],
                "restRotation": [0.0, 0.0, 0.0, 1.0],
            }
            for index, name in enumerate(BONES)
        ],
        "rootPositions": [[0.0, 0.9, 0.0]],
        "rotations": [[0.0, 0.0, 0.0, 1.0] * 3],
    }
    made = tmp_path_factory.mktemp("models")
    fixtures.write(rest, made)
    return made


def test_the_file_holds_what_the_generator_asks_for(folder):
    reader = ModelReader(folder / "tiny-motion.gguf")
    assert reader.value("md.motion.format") == 1
    assert reader.value("md.motion.feature_layout") == 2
    assert reader.value("md.motion.bones") == list(BONES)
    assert reader.value("md.motion.bone_parents") == [-1, 0, 1]
    assert reader.value("md.motion.body.heads") == 2
    assert reader.value("md.motion.is_pilot") is True
    assert reader.tensor("root.0.attn.q.weight").shape == (64, 64)
    assert reader.tensor("body.0.cross.k.weight").shape == (128, 64)
    assert reader.tensor("body.0.mod").shape == (12, 128)
    assert reader.tensor("style.embedding").shape == (3, 64)
    assert reader.tensor("captions.vectors").shape == (3, 256)
    np.testing.assert_allclose(reader.tensor("captions.vectors").norm(dim=1), 1.0, atol=1e-3)


def test_the_models_read_back_give_the_recorded_answers(folder):
    cases = json.loads((folder / "cases.json").read_text())
    load = lambda name: torch.from_numpy(np.load(folder / name))
    encoder, pieces = read_text_model(folder / "tiny-text.gguf")
    for case in cases["text"]:
        assert pieces.encode(case["prompt"]) == case["pieces"]
        np.testing.assert_allclose(encode(encoder, pieces, case["prompt"]), load(case["vectors"]), atol=1e-6)
    network, _, card = read_motion_model(folder / "tiny-motion.gguf")
    assert card.styles == ("happy", "old", "robot")
    asked = cases["sample"]
    condition = Condition(load(asked["words"]), asked["style"], load(asked["targets"]), load(asked["mask"]))
    guidance = Guidance(asked["textGuidance"], asked["targetGuidance"])
    found = sample(network, load(asked["noise"]), condition, guidance, asked["steps"], asked["noiseWidth"])
    np.testing.assert_allclose(found, load(asked["finished"]), atol=1e-4)
    held = load(asked["mask"]) > 0
    assert torch.equal(found[held], load(asked["targets"])[held])


def test_turning_features_turns_every_place_and_direction():
    random = np.random.default_rng(0)
    angle = 0.7
    turn = np.array([[np.cos(angle), 0, np.sin(angle)], [0, 1, 0], [-np.sin(angle), 0, np.cos(angle)]])
    features = random.normal(size=(1, 4, layout.width(3)))
    features[0, :, 3:5] = [np.cos(0.2), np.sin(0.2)]
    one = lambda value: torch.tensor([value], dtype=torch.float64)
    found = turned(torch.tensor(features), one(np.cos(angle)), one(np.sin(angle)))[0].numpy()
    np.testing.assert_allclose(found[:, :3], features[0, :, :3] @ turn.T)
    np.testing.assert_allclose(found[:, 3:5], [[np.cos(0.9), np.sin(0.9)]] * 4)
    np.testing.assert_allclose(found[:, 5:32].reshape(4, 9, 3), features[0, :, 5:32].reshape(4, 9, 3) @ turn.T)
    np.testing.assert_array_equal(found[:, 32:], features[0, :, 32:])
    faced = faced_forward(torch.tensor(features))[0].numpy()
    np.testing.assert_allclose(faced[:, 3:5], [[1.0, 0.0]] * 4, atol=1e-12)
