import numpy as np
import pytest
import torch

from motion_model import layout
from motion_model.network import MotionNetwork, Sizes, local_path, parameter_count

SIZES = Sizes(root_layers=2, root_width=64, body_layers=1, body_width=128, styles=3, text_width=48)


def by_hand(network, noisy, time, words, targets, mask):
    """The network written out in NumPy from the layout of its weights, for one clip."""
    weights = {name: value.numpy().astype(np.float64) for name, value in network.state_dict().items()}
    silu = lambda x: x / (1.0 + np.exp(-x))
    linear = lambda name, x: x @ weights[f"{name}.weight"].T + weights.get(f"{name}.bias", 0.0)

    def norm(x):
        middle = x - x.mean(axis=-1, keepdims=True)
        return middle / np.sqrt((middle**2).mean(axis=-1, keepdims=True) + 1e-6)

    def turned(x):
        angles = np.arange(len(x))[:, None] * 10000.0 ** (-np.arange(32) / 32.0)
        pairs = (x[:, 0::2] + 1j * x[:, 1::2]) * np.exp(1j * angles)
        return np.stack([pairs.real, pairs.imag], axis=-1).reshape(x.shape)

    def attention(name, x, source, positions):
        found = []
        q, k, v = linear(f"{name}.q", x), linear(f"{name}.k", source), linear(f"{name}.v", source)
        for head in range(x.shape[1] // 64):
            part = slice(64 * head, 64 * head + 64)
            query, key = (turned(q[:, part]), turned(k[:, part])) if positions else (q[:, part], k[:, part])
            fit = np.exp(query @ key.T / 8.0)
            found.append(fit / fit.sum(axis=1, keepdims=True) @ v[:, part])
        return linear(f"{name}.o", np.concatenate(found, axis=1))

    def stage(name, x, layers):
        angles = 1000.0 * time * np.exp(-np.log(10000.0) * np.arange(128) / 128.0)
        embedded = linear(
            f"{name}.time.second", silu(linear(f"{name}.time.first", np.append(np.cos(angles), np.sin(angles))))
        )
        h = linear(f"{name}.enter", x)
        for index in range(layers):
            at = f"{name}.layers.{index}"
            mod = weights[f"{at}.mod"]
            scaled = lambda k: (
                norm(h) * (1 + mod[4 * k] * embedded + mod[4 * k + 1]) + mod[4 * k + 2] * embedded + mod[4 * k + 3]
            )
            h = h + attention(f"{at}.attn", scaled(0), scaled(0), True)
            h = h + attention(f"{at}.cross", scaled(1), words, False)
            h = h + linear(f"{at}.ff.second", silu(linear(f"{at}.ff.first", scaled(2))))
        return linear(f"{name}.leave", norm(h))

    given = mask * targets + (1 - mask) * noisy
    root = stage("root", np.concatenate([given, mask], axis=1), network.sizes.root_layers)
    root = mask[:, :5] * targets[:, :5] + (1 - mask[:, :5]) * root
    x, height, z, cos, sin = (root * weights["spread"][:5] + weights["mean"][:5]).T
    heading = np.arctan2(sin, cos)
    turn = (np.diff(heading) + np.pi) % (2 * np.pi) - np.pi
    sideways = np.diff(x) * np.cos(heading[:-1]) - np.diff(z) * np.sin(heading[:-1])
    forward = np.diff(x) * np.sin(heading[:-1]) + np.diff(z) * np.cos(heading[:-1])
    local = np.stack([*(np.append(rate, rate[-1]) * 30.0 for rate in (turn, sideways, forward)), height], axis=1)
    local = (local - weights["local_offset"]) * weights["local_scale"]
    body = stage("body", np.concatenate([given[:, 5:], mask[:, 5:], local], axis=1), network.sizes.body_layers)
    return np.concatenate([root, body], axis=1)


@pytest.fixture
def network():
    torch.manual_seed(1)
    made = MotionNetwork(SIZES).eval()
    with torch.no_grad():
        for name, weight in made.named_parameters():
            if name.endswith("mod"):
                weight.normal_(0.0, 0.2)
        made.spread.uniform_(0.1, 1.0)
        made.mean.normal_(0.0, 0.3)
        made.local_scale.copy_(torch.tensor([0.5, 2.0, 1.5, 3.0]))
        made.local_offset.copy_(torch.tensor([0.1, -0.2, 0.3, 0.8]))
    return made


def test_the_full_model_has_the_counted_number_of_weights():
    network = MotionNetwork(Sizes())
    root_layer = 4 * 384**2 + 2 * 384**2 + 2 * 768 * 384 + (8 * 384**2 + 5 * 384) + 12 * 384
    body_layer = 4 * 512**2 + 2 * 512**2 + 2 * 768 * 512 + (8 * 512**2 + 5 * 512) + 12 * 512
    time = lambda width: 257 * width + (width + 1) * width
    assert parameter_count(network.root) == 4 * root_layer + 505 * 384 + 385 * 5 + time(384) == 11_085_317
    assert parameter_count(network.body) == 8 * body_layer + 499 * 512 + 513 * 247 + time(512) == 36_497_655


def test_the_network_does_what_its_description_says(network):
    random = np.random.default_rng(3)
    noisy, targets = random.normal(size=(2, 9, 252))
    mask = (random.random((9, 252)) < 0.2).astype(float)
    words = torch.tensor(random.normal(size=(1, 4, 48)), dtype=torch.float32)
    single = lambda values: torch.tensor(values[None], dtype=torch.float32)
    sequence, _ = network.words(words, styles=torch.tensor([2]))
    with torch.no_grad():
        found = network(single(noisy), torch.tensor([0.4]), sequence, single(targets), single(mask))[0].numpy()
    expected = by_hand(network, noisy, 0.4, sequence[0].detach().numpy().astype(float), targets, mask)
    assert np.abs(expected).max() > 0.5
    np.testing.assert_allclose(found, expected, atol=2e-4)


def test_padding_words_and_frames_changes_nothing(network):
    random = np.random.default_rng(4)
    noisy = torch.tensor(random.normal(size=(1, 8, 252)), dtype=torch.float32)
    words = torch.tensor(random.normal(size=(1, 3, 48)), dtype=torch.float32)
    time = torch.tensor([0.7])
    padded_words = torch.cat([words, torch.full((1, 2, 48), 9.0)], dim=1)
    padded_noisy = torch.cat([noisy, torch.full((1, 4, 252), 9.0)], dim=1)
    with torch.no_grad():
        alone = network(noisy, time, network.words(words)[0])
        sequence, there = network.words(padded_words, torch.tensor([[True] * 3 + [False] * 2]), torch.tensor([-1]))
        frames = torch.tensor([[True] * 8 + [False] * 4])
        beside = network(padded_noisy, time, sequence, word_mask=there, frames=frames)[:, :8]
    np.testing.assert_allclose(beside.numpy(), alone.numpy(), atol=1e-5)


def test_the_path_is_felt_as_turning_and_moving_in_the_bodys_own_frame():
    quarter = np.pi / 2
    headings = [np.pi - 0.05, -np.pi + 0.05, -np.pi + 0.05]
    path = [[0.0, 0.9, 0.0, np.cos(h), np.sin(h)] for h in headings]
    path[1][2], path[2][0], path[2][2] = -0.1, 0.05, -0.1
    found = local_path(torch.tensor([path], dtype=torch.float64), 0.1)[0].numpy()
    ahead, aside = np.cos(0.05), np.sin(0.05)
    np.testing.assert_allclose(found[0], [1.0, aside, ahead, 0.9], atol=1e-9)
    np.testing.assert_allclose(found[1], [0.0, -0.5 * ahead, -0.5 * aside, 0.9], atol=1e-9)
    np.testing.assert_allclose(found[2], found[1], atol=1e-9)
    east = local_path(torch.tensor([[[0.0, 1.0, 0.0, np.cos(quarter), 1.0], [0.2, 1.0, 0.0, 0.0, 1.0]]]), 0.1)[0]
    np.testing.assert_allclose(east[0].numpy(), [0.0, 0.0, 2.0, 1.0], atol=1e-6)


def test_layout_places_every_number_once():
    parts = [slice(0, layout.ROOT), layout.positions(27), layout.rotations(27), layout.contacts(27)]
    assert [(part.start, part.stop) for part in parts] == [(0, 5), (5, 86), (86, 248), (248, 252)]
    assert layout.width(27) == 252 and layout.bones_of(252) == 27


def test_the_root_stage_does_not_learn_from_the_body():
    torch.manual_seed(0)
    network = MotionNetwork(SIZES)
    words, _ = network.words(torch.randn(1, 3, 48))
    found = network(torch.randn(1, 12, SIZES.features), torch.tensor([0.4]), words)
    found[..., layout.ROOT :].square().sum().backward()
    assert all(weight.grad is None or not weight.grad.any() for weight in network.root.parameters())
    assert network.body.enter.weight.grad.any()
