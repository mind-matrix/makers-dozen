"""Writes the files in `template` that developers begin with: `mannequin.blend`, in which they model clothes and animate
characters of the creator, and `item.blend`, in which they model what characters hold.

The first holds the mannequin and its skeleton as `creator_kit.py template` writes them, the mannequin where it can be
seen but not picked, and an empty collection for the garment. The second holds the hands on their empties. Both are set
to metres and 30 frames a second, and say what to know in a text. Run with the `bpy` module of Blender 4.2, whose files
later versions open too:
    python creator_kit.py template --out mannequin.glb
    python creator_kit.py template --hands --out hands.glb
    python template_blends.py mannequin.glb hands.glb
"""

import sys
from pathlib import Path

import bpy

FOLDER = Path(__file__).resolve().parent / "template"
FRAMES_PER_SECOND = 30
CLIP_SECONDS = 2
ARROWS = 0.05
"""How long the arrows of an empty are, in metres."""
MANNEQUIN_READ_ME = """\
CLOTHES
1. Model the garment around the mannequin, in the collection "Garment". Do not move or scale the mannequin.
   The mannequin looks along -Y, stands on the floor, and has its fingers spread.
2. Stay 1 mm or more outside of its skin. A Shrinkwrap modifier (Above Surface, onto the mannequin) helps.
   Around the fingers, stay below 6 mm.
3. Make a single layer of cloth. Only hems need an inside.
4. Unwrap it, and give it a Principled BSDF: base colour, roughness, metallic and normal map are read.
5. Select the garment. File > Export > glTF 2.0, with "Selected Objects" and "Apply Modifiers".
6. python creator_kit.py garment my_gloves.glb --out clothes/my_gloves.mdca

MOVES
1. Animate the "Rig". Every bone has the name of a joint of the characters.
2. File > Export > glTF 2.0, with "Animation".
3. python creator_kit.py motion my_move.glb --out my_move.mdca
4. With an item: append its collection from its file, and give it a Child Of constraint to an empty called "point.",
   such as point.right-palm. The empties go along with the bones and show where characters carry things. Tell the
   game when an item changes places with events, see the guide.

The whole guide is docs/guides/own-content.md.
"""


ITEM_READ_ME = """\
1. Model the item in the collection "Item". Its origin, the middle of the grid, is where a game sets it down.
2. Move the empty "grip.right.handle" until the hand lies on the item as it should hold it: the palm touches the
   surface, and the fingers point the way they go around it. The fingers close by themselves until they touch.
   Do the same with "grip.left.handle", or delete it when one hand is enough and hide its hand.
3. The last word says how the fingers hold it. Rename it to trigger, flat, pinch, fist, open or relaxed if need be.
4. To wear the item, add an empty called "on." and the place, such as on.back or on.left-hip, where it touches the
   body. In Blender's arrows, -Y points away from the body and Z up.
5. For a second shape, such as an open strap, add a shape key called "open". When the straps around the arms open one
   after the other, call them "open.left" and "open.right".
6. Any other empty is a place your game can ask for by its name, such as the muzzle of a rifle.
7. Select the item and its empties, not the hands. File > Export > glTF 2.0, with "Selected Objects", and with
   "Apply Modifiers" when it has no shape key.
8. python creator_kit.py item my_item.glb --out items/my_item.mdca

The whole guide is docs/guides/own-content.md.
"""


def collection(name, parent):
    made = bpy.data.collections.new(name)
    parent.children.link(made)
    return made


def move(thing, target):
    for held in list(thing.users_collection):
        held.objects.unlink(thing)
    target.objects.link(thing)


def begin(name, model):
    """Starts an empty file with one scene, brings in `model`, and returns the scene."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.name = name
    scene.unit_settings.system = "METRIC"
    scene.render.fps = FRAMES_PER_SECOND
    scene.frame_start, scene.frame_end = 0, CLIP_SECONDS * FRAMES_PER_SECOND
    bpy.ops.import_scene.gltf(filepath=model, merge_vertices=True)
    return scene


def smooth(mesh):
    """Gives `mesh` back its quads, and rounds it."""
    bpy.context.view_layer.objects.active = mesh
    mesh.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.tris_convert_to_quads(uvs=True)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.shade_smooth()
    rounded = mesh.modifiers.new("Skin", "SUBSURF")
    rounded.levels = rounded.render_levels = 1
    mesh.select_set(False)
    mesh.hide_select = True


def show(empty):
    empty.empty_display_type = "ARROWS"
    empty.empty_display_size = ARROWS
    empty.show_name = True


def finish(name, active, kept, read_me):
    """Saves the file `name` with the collections `kept`, of which `active` takes what is modelled."""
    for spare in [held for held in bpy.data.collections if held not in kept]:
        bpy.data.collections.remove(spare)
    view = bpy.context.view_layer
    view.active_layer_collection = view.layer_collection.children[active.name]
    bpy.data.texts.new("Read me").write(read_me)
    bpy.ops.outliner.orphans_purge(do_recursive=True)
    FOLDER.mkdir(exist_ok=True)
    bpy.context.preferences.filepaths.save_version = 0
    path = FOLDER / name
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True)
    print(f"{path}: {path.stat().st_size / 1e6:.1f} MB")


def write_mannequin(model):
    scene = begin("Fitting room", model)
    fixed, garment = collection("Mannequin", scene.collection), collection("Garment", scene.collection)
    mannequin = next(thing for thing in bpy.data.objects if thing.type == "MESH" and thing.name.startswith("Mannequin"))
    rig = next(thing for thing in bpy.data.objects if thing.type == "ARMATURE")
    points = [thing for thing in bpy.data.objects if thing.name.startswith("point.")]
    for thing in list(bpy.data.objects):
        if thing not in (mannequin, rig, *points):
            bpy.data.objects.remove(thing)
    smooth(mannequin)
    carried = collection("Points", fixed)
    for thing in (mannequin, rig):
        thing.select_set(False)
        move(thing, fixed)
    for point in points:
        show(point)
        point.select_set(False)
        point.hide_select = True
        move(point, carried)
    bpy.context.view_layer.layer_collection.children[fixed.name].children[carried.name].hide_viewport = True
    rig.show_in_front = True
    rig.data.display_type = "STICK"
    finish("mannequin.blend", garment, (fixed, carried, garment), MANNEQUIN_READ_ME)
    print(f"{len(mannequin.data.polygons)} faces, {len(rig.data.bones)} bones, {len(points)} points")


def write_item(model):
    scene = begin("Workbench", model)
    item, hands = collection("Item", scene.collection), collection("Hands", scene.collection)
    for thing in list(bpy.data.objects):
        thing.select_set(False)
        if thing.type == "MESH":
            smooth(thing)
            move(thing, hands)
        else:
            show(thing)
            move(thing, item)
    finish("item.blend", item, (item, hands), ITEM_READ_ME)


def main():
    mannequin, hands = sys.argv[-2:]
    write_mannequin(mannequin)
    write_item(hands)


main()
