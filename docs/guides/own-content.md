# Your own clothes, items and motions for characters

How to dress the characters of `MakersDozen::Creator` in clothes you made, hand them items to use, and move them with
animations of yours. You model and animate in Blender or any other program that writes glTF. One command turns the
result into a file that the library loads by name.

You need Python 3.10 or newer with NumPy, SciPy, Pillow and trimesh, and a copy of this repository. The commands below
are run from its root.

- [Clothes](#clothes)
- [Items](#items)
- [Motions](#motion)
- [In your game](#in-your-game)
- [What you may do with the result](#what-you-may-do-with-the-result)

## Clothes

### 1. Model around the mannequin

Open `training/creator_export/template/mannequin.blend` in Blender 4.2 or newer. It holds a mannequin of average build
that stands with its fingers spread, its bones, and an empty collection named *Garment*. For another program,
`python training/creator_export/creator_kit.py template --out mannequin.glb` writes the same as glTF.

Put your garment into the collection *Garment*, around the mannequin. Do not move, scale or pose the mannequin.

- **No weights are needed.** The command works out which joints move the cloth, and how it fits other builds.
- **Work in metres, and apply scale and rotation** (Ctrl+A, All Transforms).
- **Keep cloth 1 to 2 mm off the skin at least.** A Shrinkwrap modifier set to *Above Surface* on the mannequin does
  that.
- **Faces point outwards.** Edit Mode, Mesh, Normals, Recalculate Outside.
- **One picture may repeat 8 times** across a garment at most. Bake a fabric that repeats more often into one picture.
- **5,000 to 20,000 triangles** suit a garment. 60,000 are the most.
- **Gloves stay thinner than 6 mm around the fingers.** Thicker ones cut into themselves in a fist.
- **Leave out a lining** that nobody sees. The command drops those it finds.

Materials are read as glTF has them: a colour or a picture, a normal map, roughness and metalness. All materials of a
garment end up in one set of pictures.

Export the garment alone: select it, then File, Export, glTF 2.0, with *Selected Objects* on.

### 2. Turn it into a garment file

```
python training/creator_export/creator_kit.py garment gloves.glb --out <data>/clothes/gloves.mdca
```

`<data>` is the folder your game reads `data/creator` from. The command says what it found: the parts of the body the
garment covers, its layer, how much skin it hides and how far it swings. When a model cannot be used it says what is
wrong and how to put it right.

| Option | What for |
|---|---|
| `--layer NAME` | What the garment is worn over, see below. Left out, the command takes what is usual for the parts it covers. |
| `--covers PART …` | The parts of the body it is for, when the command finds others: `head`, `neck`, `chest`, `waist`, `hips`, `upper-arms`, `forearms`, `hands`, `thighs`, `shins`, `feet`. |
| `--stiff OBJECT` | An object that keeps its shape, such as a buckle or a knee pad. May be given several times; `all` stands for the whole garment. |
| `--tucks-in` | What is worn under the garment is tucked into it, as trousers into boots. |
| `--swing METRES` | How far it swings. `0` keeps it still. |
| `--picture-size` | 256, 512, 1024 (as it is when left out) or 2048 texels. |

**Layers.** Clothes lie over each other in the order of their layers, on every part of the body:

| Layer | Number | Examples |
|---|---|---|
| `skin` | 10 | Socks, tights, gloves that sleeves go over |
| `shoes` | 20 | Shoes, boots |
| `bottom` | 30 | Trousers, skirts |
| `top` | 40 | Shirts, dresses, scarves under a jacket |
| `outer` | 50 | Jackets, coats |
| `over` | 60 | A vest over a jacket, gauntlets, a belt over a coat |

A number in between works as well: `--layer 45` lies over a shirt and under a jacket. The cuff of a glove goes under a
sleeve with `skin` and over it with `over`.

A character wears up to eight garments of yours together with the built-in clothes. One of yours takes the place of a
built-in one when both are for the same part of the body in the same layer: your boots replace the shoes, your gloves
replace nothing.

### 3. See it on people

Open the [Character Creator](https://mind-matrix.github.io/makers-dozen/CharacterCreator/), then Clothes, *From a file*,
and choose the `.mdca` file. Try a slim and a heavy build, a run and a punch. The file stays on your device.

`training/creator_export/examples/gloves.py` models the leather gloves of the Character Creator from the template. It
shows every step in code.

## Items

An item is anything stiff that characters hold, wear or put down: a weapon, a tool, a crate, a backpack. It says where
hands go and where it is worn, and the library sees to the rest: arms reach so that the hands land on it, fingers close
around it, and it sits on the body and over the clothes of whoever wears it, whatever their size.

What picking it up means, damage, sounds, flashes and physics belong to your game.

### 1. Model it with its grips

Open `training/creator_export/template/item.blend`. It holds an empty collection named *Item* and two hands. For
another program, `python training/creator_export/creator_kit.py template --hands --out hands.glb` writes the hands as
glTF.

Model the item in the collection *Item*, in metres. The middle of the grid is where your game sets it down. Empties
tell the rest by their names:

| Empty | What it tells |
|---|---|
| `grip.right.handle`, `grip.left.flat`, … | Where a hand holds it, and how. The hand of the template hangs on it: move the empty until the palm touches the item. |
| `on.back`, `on.left-hip`, … | Where it touches the body when it is worn there. In Blender's arrows, -Y points away from the body and Z up. |
| Any other name | A place your game can ask for, such as `muzzle`, with `items().whereIs("rifle", "muzzle")`. |

A mesh called `around.left` or `around.right` is not part of the item. That hand closes around it as well: around the
fingers of the other hand on the grip of a pistol, for example.

- **Ways to hold:** `handle`, `trigger`, `flat`, `pinch`, `fist`, `open` and `relaxed`. The fingers close by themselves
  until they touch, so a thick handle needs nothing else than a thin one.
- **Places on the body:** `back`, `lower-back`, `chest`, `belly` and `head`, and with `left-` or `right-` before it
  `palm`, `wrist`, `forearm`, `hip`, `thigh`, `shoulder` (where a strap lies) and `shoulder-top`.
- **A second shape**, such as an open strap, is a shape key named `open`. When the straps around the arms open one
  after the other, name them `open.left` and `open.right`.

Export the item with its empties, without the hands.

### 2. Turn it into an item file

```
python training/creator_export/creator_kit.py item torch.glb --out <data>/items/torch.mdca
```

The command says which grips and places it found, and how far a grip is off the item. `--picture-size` works as it does
for clothes.

### 3. Tell when it changes hands

Items change places at the moments your motions say, as events. A motion that draws a sword from the left hip and holds
on to it:

`0.0 free; 0.15 reach right sword 0.35; 0.55 take right sword 0.1`

| Event | What happens |
|---|---|
| `reach right` | The hand goes to its grip on the item, wherever that is. |
| `take right` | The item is held in that hand from now on. `take both` holds it between two hands, as a crate. |
| `put left-hip` | The item goes to that place on the body. `put spot` sets it down where your game said. |
| `release right` | The hand lets go. |
| `open`, `close` | The item changes to its second shape and back. `open left` moves the left strap only. |
| `look ahead`, `look around` | The character looks where the motion does, or around as it does when idle. |

`left`, `right` and `both` say which hand. The name of the item and the seconds a change takes may follow; without a
name it is the item that was brought first. Nothing jumps: an item glides from where it is to its new place, and the
hand that holds it stays on it.

Turn the hands loose with `free` before they touch the body, as [Motions](#motion) says. The mannequin of the clothes
template carries the places as empties named `point.`, so that you can animate with the item in place.

A motion for the arms alone goes over walking and running: give the animation the custom property `part` with the value
`upper body`, `arms`, `left arm` or `right arm`.

### 4. Use it

```cpp
kit->addMotions("items/moves.mdca");
guard->carry("sword", Creator::ItemPlace::wornAt(Creator::AttachPoint::LEFT_HIP));
guard->play("walk");
guard->playOnceOver("swordDraw", "swordHold");
```

`playOnceOver` plays a motion over what `play` plays, and goes on with the second one until `stopOver`.
`guard->items().setGuides(true)` shows the places on the body, the grips, and the moment an item changes hands; the
Character Creator has the same switch in its Items tab.

### Three to copy

The files are in `data/creator/items`, and the motions in its `moves.mdca`. `training/creator_export/examples/items.py`
models the items, `export_moves.py` the motions, and `ItemStage` of the Character Creator plays them.

**Lift a crate.** It stands 0.45 metres ahead of the guard, whose hands go under it. `spot` is where `crateDown` puts
it.

```cpp
const Junk::Core::Transform ahead{.translation = {0.0f, 0.0f, 0.45f}};
guard->carry("crate", Creator::ItemPlace::standing(ahead));
guard->items().carrier().setSpot(ahead);
guard->playOnceOver("crateLift", "crateCarry");
```

**Take off a watch.** Watches and the backpack of the Character Creator are accessories, which are drawn as part of the
character. `unfasten` turns one into an item, and `fasten` turns it back when it is worn again.

```cpp
guard->unfasten("watch", Creator::AccessoryKind::ROUND_WATCH);
guard->items().carrier().setSpot(standTop);
guard->playOnceOver("watchOff");
```

**Put down a backpack.** One strap opens after the other, and the pack hangs from the forearm in between.

```cpp
guard->unfasten("pack", Creator::AccessoryKind::BACKPACK);
guard->items().carrier().setSpot(stoolTop);
guard->playOnceOver("packOff");
```

Play `watchOn` or `packOn` for the way back, and call `fasten` when it has ended. Unfasten while your game loads, or a
moment before the motion: it makes a mesh.

Soft clothes, such as a jacket that slides off the arms, need more than this. Swap them with `show` behind a cut or a
fade.

<a id="motion"></a>

## Motions

### Clips to play

Animate a character that the Character Creator exported, or the skeleton of the template, and export it as glTF with
its animations.

```
python training/creator_export/creator_kit.py motion salute.glb --out <data>/salute.mdca --loop stand_guard
```

- Names of clips are those of the animations. `--clip NAME` takes only some of them.
- `--loop NAME` marks one that goes on and on. A custom property `loops` with the value `1` on the animation does the
  same.
- A custom property `events` says when something happens in it, in seconds: `0.4 hit; 0.9 land`. Your game gets the
  events from `guard->animator().player()`.
- Hands and what they hold are kept out of the body. `0.3 free right; 1.1 guard right` lets the right one touch it in
  between; `left` and `both` do the same for the others. Keep that time short: arms and items go through the body when
  the motion takes them there.
- A custom property `part` keeps a motion to a part of the body: `upper body`, `arms`, `left arm` or `right arm`. The
  rest goes on with what it does. Without it a motion moves the whole body.
- Joints are held to what people can do. The command says which joint went too far, and when.

### Walking under control

`Roaming::Roamer` moves a character where a player or your game wants. It picks the next moment out of recorded motion,
up to ten times a second, keeps the feet on the ground, and jumps, vaults and climbs over what stands in the way.
`roaming.mdca` holds the motion: walking, running, going sideways and backwards, crouching, stopping, turning, getting
over obstacles, sitting and getting up.

`examples/CharacterGame/src/Player.cpp` is all it takes: about 80 lines that read the file, make the `Roamer` and hand
it to the character. Obstacles are the bodies in your `Junk::Physics::PhysicsWorld`.

Add strides, jumps and the like of your own to that file:

```
python training/creator_export/creator_kit.py roaming strides.glb --to data/creator/roaming.mdca \
    --out <data>/roaming.mdca
```

- `--clip NAME` takes only some of the animations. One with the name of a part that is there takes its place.
- **The character travels** in these animations, as it would in the world. For one that walks on the spot, the custom
  property `metresPerSecond` says how fast it goes.
- **Without further properties an animation is gone about with:** any moment of it may follow any other that fits. Give
  each at least 1.5 seconds. Straight lines, curves, starts and stops at several speeds serve best.
- `loops` marks a stride that repeats, or a way of standing. `crouches` marks one that is bent low.
- `action` says what an animation is for that is played from its beginning to its end:

| `action` | When the character does it |
|---|---|
| `leap` | Over something low at a run, and it runs on |
| `leap and stop` | The same, and it stops |
| `hop` | Up on the spot |
| `hop ahead` | Ahead from standing, or onto something |
| `vault` | Over a wall, with a hand on it |
| `climb` | Onto an edge it can reach with its hands |
| `rise from the front`, `rise from the back` | Gets up from lying on its front or its back |

- A vault or a climb needs `obstacleHeight` and `obstacleFront`: how high its obstacle is, in metres, and how far along
  +Z its front. The character bends the motion so that hands and feet meet the real one.
- `events` says when a foot leaves the ground for the last time, lands and stands again, and when a hand holds on:
  `0.4 leaves; 0.5 hold left; 0.8 releases left; 0.9 lands; 1.2 stands`. Without the first three, the command reads them
  off the feet.

**See which clip plays.** With **Show guides** in the *Show* tab of the Character Creator, its test ground names the
clip and marks the feet and hands that hold on to something. In your game, `RoamingMotion::nameOf` and
`Animator::contacts` tell the same.

**Falling over.** `Tumbling::Tumbler` lets a character fall by physics, brace itself and go limp. `Roamer::rise` gets it
up again. `FallPlay` of the Character Creator puts the two together.

## In your game

```cpp
auto kit = Creator::CharacterKit::create(renderer, scene, Creator::readerOf("data/creator"), tier);
kit->addMotions("salute.mdca");

Creator::CharacterRecipe look{.m_heightCentimetres = 186.0f};
look.m_garments[0] = {.m_name = "gloves", .m_tint = 0x4B2F1E};
auto guard = kit->character(look);
guard->playOnce("salute");
```

`addMotions` may come at any time. `m_tint` multiplies the colours of the garment, so a garment painted in
light greys can be dyed. A garment whose file is missing or damaged makes `character` return `nullptr`; the log says
which. `examples/CharacterGame` is a small game to copy from.

## What you may do with the result

What you make is yours. The mannequin and the skeleton come from Anny (Apache-2.0); the files the commands write hold
only your work and how it is bound to the body. The built-in clothes, skins and motions have licences of their own,
which `NOTICE` lists. The built-in motions may be used in products you sell, but not sold as motion data.
