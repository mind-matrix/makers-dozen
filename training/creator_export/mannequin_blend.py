"""Writes `template/mannequin.blend`, in which developers model clothes and animate characters of the creator.

It holds the mannequin and its skeleton as `creator_kit.py template` writes them, the mannequin where it can be seen but
not picked, an empty collection for the garment, the scene set to metres and 30 frames a second, and what to know as a
text. Run with the `bpy` module of Blender 4.2, whose files later versions open too:
    python creator_kit.py template --out mannequin.glb
    python mannequin_blend.py mannequin.glb
"""

import sys
from pathlib import Path

import bpy

OUTPUT = Path(__file__).resolve().parent / "template" / "mannequin.blend"
FRAMES_PER_SECOND = 30
CLIP_SECONDS = 2
READ_ME = """\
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


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.name = "Fitting room"
    scene.unit_settings.system = "METRIC"
    scene.render.fps = FRAMES_PER_SECOND
    scene.frame_start, scene.frame_end = 0, CLIP_SECONDS * FRAMES_PER_SECOND
    bpy.ops.import_scene.gltf(filepath=sys.argv[-1], merge_vertices=True)
    root = scene.collection
    fixed, garment = collection("Mannequin", root), collection("Garment", root)

    mannequin = next(thing for thing in bpy.data.objects if thing.type == "MESH" and thing.name.startswith("Mannequin"))
    rig = next(thing for thing in bpy.data.objects if thing.type == "ARMATURE")
    for thing in list(bpy.data.objects):
        if thing not in (mannequin, rig):
            bpy.data.objects.remove(thing)
    bpy.context.view_layer.objects.active = mannequin
    mannequin.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.tris_convert_to_quads(uvs=True)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.shade_smooth()
    rounded = mannequin.modifiers.new("Skin", "SUBSURF")
    rounded.levels = rounded.render_levels = 1
    for thing in (mannequin, rig):
        thing.select_set(False)
        move(thing, fixed)
    mannequin.hide_select = True
    rig.show_in_front = True
    rig.data.display_type = "STICK"
    for spare in [held for held in bpy.data.collections if held not in (fixed, garment)]:
        bpy.data.collections.remove(spare)
    view = bpy.context.view_layer
    view.active_layer_collection = view.layer_collection.children[garment.name]

    bpy.data.texts.new("Read me").write(READ_ME)
    bpy.ops.outliner.orphans_purge(do_recursive=True)
    OUTPUT.parent.mkdir(exist_ok=True)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUTPUT), compress=True)
    print(f"{OUTPUT}: {OUTPUT.stat().st_size / 1e6:.1f} MB")
    print(f"{len(mannequin.data.polygons)} faces, {len(rig.data.bones)} bones")


main()
