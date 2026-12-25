# Text to Motion — Technical Design

| Status | Author | Last Updated | Related |
|---|---|---|---|
| Generator implemented; no model has been published | MakersDozen maintainers | 2026-12-25 | `motion-data.md` (clips, features, datasets); `ragdoll.md` (`checkTracking`) |

`md motion generate` makes motion clips from words. A person writes a request, a network makes takes of it on this
machine, a clean-up makes each of them exact, and the best comes out as an ordinary `.clip.json` that a character spec
lists under `clips`. The runtime plays it like a captured clip and never sees the network.

### 1. Overview

```mermaid
flowchart LR
    request[("walk.motion.json")] --> parse["parseMotionRequest"] --> generator["MotionGenerator"]
    text[("text model")] --> encoder["GgmlTextEncoder"] --> generator
    motion[("motion model")] --> network["GgmlMotionNetwork"] --> sampler["sampleClip: guidance, UniPC"]
    generator --> maker["TakeMaker: windows, loops"] --> sampler
    sampler --> repair["repairTake: contacts, targets, joints"] --> maker
    generator --> rank["rank takes"] --> clip[("walk.clip.json + walk.report.json")]
    clip --> build["md build"]
```

| Part | Where | What it does |
|---|---|---|
| `MotionRequest` | `tools/Motion` | Reads, checks and hashes requests; `md validate` works without the model |
| `ClipTargets`, `ClipLimits`, `ClipLoop`, `TakeRepair`, `HandPoses` | `tools/Motion` | The clean-up, which works on any clip |
| `GgmlTextEncoder`, `GgmlMotionNetwork`, `WordPieces` | `tools/MotionModel` | The networks, on the processor or, with `MD_MOTION_VULKAN`, on the graphics card |
| `sampleClip` | `tools/MotionModel` | Turns noise into a clip in a few steps |
| `MotionGenerator` | `tools/MotionModel` | Requests to ranked takes |
| `ModelStore` | `tools/MotionModel` | The table of published models and the folder they are kept in |

`tools/MotionModel` is the only code that links ggml. Everything in it depends on `MotionNetworkInterface` and
`TextEncoderInterface`, so the generator's tests run on small stand-ins.

### 2. Using It

```
md motion fetch-model <name>
md motion generate --anny <model.mdanny> [--model <motion.gguf> --text-model <text.gguf>] [--threads <n>]
                   <request.motion.json>...
md motion generate --anny <model.mdanny> ... --prompt "a person waves with the right hand" --output wave.clip.json
                   [--seconds <s>] [--seed <n>] [--takes <n>] [--loop]
md validate <request.motion.json>...
```

`data/motion/models.json` lists the published models with their addresses and SHA-256 hashes. It is empty: until a
model is published, `fetch-model` says so and `generate` needs `--model` and `--text-model`. Models are kept in
`MD_MOTION_CACHE`, or in the user's cache folder when that option is empty.

A request (`schema/motion-request.schema.json`) names the clip and says what it shows, and may ask for more:

```json
{
    "formatVersion": 1,
    "name": "to_the_door",
    "prompt": "a person walks forward and stops",
    "seconds": 4.0,
    "takes": 3,
    "poses": [{"clip": "idle.clip.json", "frame": 0, "at": 0.0}],
    "path": [{"at": 4.0, "x": 1.0, "z": 4.0, "heading": 30}],
    "reaches": [{"limb": "right hand", "at": 3.5, "x": 1.2, "y": 1.0, "z": 4.3}]
}
```

| Field | Effect |
|---|---|
| `seconds` | 0.3 to 60 s; as long as such clips usually are when absent |
| `seed`, `takes` | The first take's seed and up to 16 takes, best first |
| `loop` | A clip that plays over and over, one pass about `seconds` long |
| `style`, `hands` | A style the model knows; the fingers relaxed, open or closed |
| `poses`, `path`, `reaches` | Poses of other clips, points on the ground and places for a hand or foot, each held exactly at its time |
| `edit` | A stretch of a clip to make anew, everything around it left as it is |
| `textGuidance`, `targetGuidance` | How hard the clip is pushed towards its words and its targets |

The clip starts at 0, 0, looks along +Z, and a heading grows towards +X, the body's left. Beside `<name>.clip.json` go
further takes (`<name>.2.clip.json`) and `<name>.report.json`: the model and its hashes, the nearest captions the model
learned, whether the prompt is far from all of them, and per take its seed, how far the network was from the targets
before and after the clean-up, the joints that were turned back, the foot skate, the seam of a loop, how well it
matches the prompt, and what the prompt says that the body does not do. `md validate` warns when a request has changed
since its clip was made.

### 3. How a Take Is Made

1. **Words.** The prompt becomes word pieces and DistilBERT turns them into one vector each. Its weights are in memory
   only for that moment. A prompt longer than 62 pieces is cut, and the report names what was not read.
2. **Sampling.** `sampleClip` starts from noise of `std::mt19937_64` and Box-Muller, so a seed gives the same noise
   everywhere, and takes the model's steps (16 unless its file says otherwise) with UniPC of order 2. Each step asks the
   network two or three times: with nothing, with the words, and with the targets. The two differences are scaled by
   their guidances and added. The targets are written into the clip before every further step. What comes out is the
   network's own last clip without them, also in the numbers of the path, which the network holds by itself, so that a
   clip that misses a target goes past it smoothly.
3. **Clean-up.** `repairTake` finds the contacts and brings the clip onto its targets. Changes of poses fade out beside
   them; what is missing on the ground lengthens the steps the body takes, so that a standing body is not pushed, and is
   spread evenly where the body would have to go more than twice as far. Then it turns joints that are outside
   `data/motion/joint_ranges.json` back to their edge.
4. **Ranking.** Takes that do what the prompt says (`captionDisagreements`) come before others, then those whose feet
   slide less, then those that match the prompt better by the model's scorer.

Clips longer than 10 s are made in windows that each start with the last second of the one before. Clips shorter than
2 s are the liveliest part of a 2 s clip, or its start when they have targets. A loop is made longer than asked,
`findLoop` cuts it where it repeats, and the network makes the frames around the seam once more with both sides held. A
pose at the start or the end brings up to a second of its own clip with it as context, so that the new clip goes on at
that speed.

A clip's provenance names the generator (`md-motion/<version>`), the hash of its request with its seed, the licences and
credits of the model and of every clip it was made from, and the strictest of their terms: `md build --release` refuses
a clip from a model that learned from `pending` or `demo` data.

### 4. The Model Files

Both files are GGUF. A file's hash is checked before anything in it is read, then every size against what the network
needs. `training/motion_model/model_file.py` writes them.

**Features**, 252 numbers a frame at 30 frames a second (`WorldFeatureLayout`): the smoothed root's x, height and z; the
cosine and sine of the heading; each bone's place beside the smoothed root; each bone's world rotation as its first two
columns; four contacts. They are normalised by the `mean` and `spread` in the file.

**Network.** A root stage (4 layers, 384 wide) finds the path and the heading, and a body stage (8 layers, 512 wide)
finds the rest from it. Each layer attends to the frames, with rotary positions, and to the words. The full size has
47.8 million weights. The sizes come from the file.

**Beside the weights** the motion model holds the skeleton, the default steps and guidances, the text model's hash, the
hash of the dataset's manifest, the code commit, licences, credits, terms and evaluation, a scorer that puts clips and
words into one space, and the captions it learned with their vectors.

### 5. Build Options

| Option | Default | Effect |
|---|---|---|
| `MD_BUILD_MOTION_MODEL` | On for this project by itself, off inside another | Fetches ggml and builds `tools/MotionModel`. The host tools `md_add_characters` builds have it off, so an application never fetches ggml or a model |
| `MD_MOTION_VULKAN` | Off | Runs the networks on the graphics card |
| `MD_MOTION_CACHE` | Empty | Where models are kept |

An `md` without the model still checks requests and builds characters from generated clips; `generate` and `fetch-model`
say that this build cannot.

### 6. Failures

| Case | Behaviour |
|---|---|
| A model file that is damaged, cut short, of another format or for other features | Refused before anything is made; for a published model with the command that fetches it again |
| Too little memory | Stops before loading, naming what is needed and what is free |
| No network while fetching | The address is named and what was kept stays |
| A request with an unknown field, a time outside the clip, or a path faster than 8 m/s | Refused, naming the field |
| Nothing the network makes repeats | The loop's take is dropped, naming the nearest length that does |
| A take with numbers that are not finite | Dropped and named in the report; other takes go on |
| A prompt unlike all captions | A warning with the nearest captions |
| A pose and a point of the path at one time | The pose counts |
| A pose bends a joint further than it goes | The pose stays as it is, with a warning |

### 7. Cost

Measured with random weights of the full size, on four cores of a 2.3 GHz Xeon with AVX-512, shared with a training
run on two threads:

| Clip | Network runs | Threads | Network | Whole command | Peak memory |
|---|---|---|---|---|---|
| 3 s | 32 | 1 | 3.1 s | 4.3 s | 249 MB |
| 3 s | 32 | 2 | 2.5 s | 3.8 s | 249 MB |
| 3 s, with a pose and a path | 48 | 1 | 5.0 s | 6.3 s | 250 MB |
| 10 s | 32 | 1 | 10.2 s | 11.4 s | 249 MB |
| 10 s | 32 | 2 | 8.0 s | 9.2 s | 249 MB |

ggml's threads wait for each other by spinning. With more threads than free cores each wait can last until the system
runs the missing thread: with three threads beside a busy program that left two cores free, the 3 s clip took 59 s.
`md` therefore uses as many threads as the load of the last minute leaves cores free, unless `--threads` says otherwise.
The clip is the same with any number of threads.

A Raspberry Pi 5 and a phone have not been measured.

### 8. Tests

`tools/MotionModel` compares the text encoder, the network, the scorer and the sampler with what PyTorch gives for a
tiny model with made-up weights (`test/data/tiny`), and the tokenizer with the published one. The generator's tests
use a network that returns a chosen clip, so that what they expect follows from the request alone.
`GenerateCommandsTest` runs `md motion generate` on the tiny model, and `GeneratedClipTest` builds and cooks a character
with such a clip and plays it: its path comes out as root motion and its footsteps as events.

### 9. What Is Missing

| Missing | Needs |
|---|---|
| A trained model | A graphics card with 24 GB for the full size. A network of 7.6 million weights trains on a processor at 1.3 s a step, which is enough to try the whole chain but not for motion worth showing |
| Captions a model may be released with | A person who approves them; all of them are drafts (`motion-data.md`, §15.2) |
| Get-up, fall and hit clips for `ReactionController` | A trained model |
| Clips from words in the character creator | A trained model. `training/creator_export` already takes `.clip.json` files beside captures |
| Teaching a finished model new moves | A trained model |
| Time and memory on a Raspberry Pi 5 and a phone | The devices |
