# Motion made with MotionBricks

Makes the takes of `data/motion/generated.mdca`: strides, starts, stops and turns, and ways over and onto obstacles for
a character that a player steers. They are made with [MotionBricks](https://huggingface.co/nvidia/MotionBricks), a
network by NVIDIA Corporation that fills the gap between four poses and four later ones. It runs once, on a processor;
games play what it made.

| File | What it does |
|---|---|
| `make_takes.py` | The command: makes a take and puts it into a file of takes |
| `network.py` | Shows the network a gap as it wants to see one, and brings back what it makes |
| `strides.py` | Strides that repeat, by having the network go on from its own steps, and changes from one to another |
| `postures.py` | Poses at an obstacle from numbers: hips, trunk, and limbs that are planted or free |
| `ways.py` | The ways over and onto obstacles: which postures, where the search begins, and what counts as a flaw |
| `flaws.py` | What makes motion look wrong, such as jolts and legs that pass through each other |

## Getting the network

It is not in this repository. Its licence, the
[NVIDIA Open Model Agreement](https://www.nvidia.com/en-us/agreements/enterprise-software/nvidia-open-model-agreement/),
allows commercial use and claims no ownership of what the network makes. **Do not start from the motion clips that come
with it:** they are for evaluation only. Start from takes of the file instead.

```
git clone https://github.com/NVlabs/motionbricks && cd motionbricks
hf download nvidia/MotionBricks --local-dir checkpoints/MotionBricks
uv run --locked --project tools/onnx motionbricks-onnx --model soma --checkpoints checkpoints/MotionBricks/soma
```

`docs/soma_model.md` there describes the export. The shipped takes were made with the network in single precision. It
takes 2 GB of memory.

## Making takes

In `training`, with `numpy`, `scipy`, `onnxruntime` and `cma` installed:

```
export PYTHONPATH=creator_export
python -m motion_bricks.make_takes --network soma.onnx --takes ../data/motion/generated.mdca --out mine.mdca \
    way "two hands" --height 0.93 --depth 0.3 --begins "run stride 4.10 m/s" --seconds 300 --name "my vault"
python -m motion_bricks.make_takes --network soma.onnx --takes mine.mdca --out mine.mdca \
    change --begins stand --ends "walk stride 1.35 m/s" --turn 90
```

- **`way`** searches for `--seconds` and then tells each flaw that is left. Look at `deepest` first, how far the body is
  in the obstacle in metres, and give it more time while that is above 0.1. Another `--seed` finds another way.
- **`stride`** makes one at a `--speed` and with a `--turn`, **`change`** goes from one stride to another or to `stand`.
- `export_roaming.py` in `../creator_export` makes all takes of such a file into a part of `roaming.mdca`.

Lengths are those of the network's body, whose legs are 0.86 m long.
