"""Writes `data/creator/export/template.blend`, from which the character creator makes Blender files.

The template holds one of everything an exported character is made of: a rig with a bone, an action that ends and one
that loops, a mesh that hangs on the rig, two pictures, a material for each `Material::Kind`, hair with the lines that
it follows, a collection for a level of detail that shows and one for a level that does not, a text for the credits,
and a studio with lamps and a camera. `BlendFile` copies them as often as it needs, fills them in and leaves out the
originals.

Run with the `bpy` module of Blender 4.2, whose files later versions open too:
    python blend_template.py
"""

import tempfile
from pathlib import Path

import bpy
from mathutils import Euler

OUTPUT = Path(__file__).resolve().parents[2] / "data" / "creator" / "export" / "template.blend"
FRAMES_PER_SECOND = 30

# Per kind of material: which pictures it has, and what the inputs of its shader are set to.
MATERIALS = {
    "SKIN": (
        ("Colours", "Finish", "Normals"),
        {
            "Subsurface Weight": 0.12,
            "Subsurface Radius": (1.0, 0.35, 0.18),
            "Subsurface Scale": 0.01,
            "Specular IOR Level": 0.4,
        },
    ),
    "EYE": (("Colours",), {"Roughness": 0.06, "Specular IOR Level": 0.6}),
    "CLOTH": (
        ("Colours", "Finish", "Normals"),
        {"Specular IOR Level": 0.25, "Sheen Weight": 0.0, "Sheen Roughness": 0.5},
    ),
    "HAIR": (("Colours",), {"Roughness": 0.42, "Specular IOR Level": 0.5}),
    "TEETH": (("Colours",), {"Roughness": 0.25, "Subsurface Weight": 0.1, "Subsurface Scale": 0.002}),
    "ACCESSORY": (("Colours", "Finish"), {}),
    "GLASS": (("Colours",), {"Roughness": 0.05}),
}
# Name, place, power in watts, side in metres and colour of each lamp; all point at the chest.
LAMPS = (
    ("Key light", (-1.9, -2.3, 3.0), 140.0, 1.6, (1.0, 0.955, 0.90)),
    ("Cool rim light", (2.4, 2.0, 2.3), 110.0, 1.2, (0.80, 0.90, 1.0)),
    ("Warm rim light", (-2.2, 2.3, 2.6), 80.0, 1.2, (1.0, 0.93, 0.86)),
)
CHEST = (0.0, 0.0, 1.05)
# Into how many pieces hair is cut between two points of a line.
HAIR_PIECES = 3
# What the saturation and the value of a colour are raised to for strands that light passes through, and the share of
# the value that is left then.
SATURATION_POWER = 0.5
VALUE_POWER = 1.6
VALUE_SHARE = 0.33


def add_picture(folder, name, file_format, colour_space):
    """A packed picture of two by two texels."""
    drawn = bpy.data.images.new(name, 2, 2, alpha=file_format == "PNG")
    drawn.file_format = file_format
    drawn.filepath_raw = str(folder / f"{name}.{'png' if file_format == 'PNG' else 'jpg'}")
    drawn.save()
    path = drawn.filepath_raw
    bpy.data.images.remove(drawn)
    picture = bpy.data.images.load(path)
    picture.name = name
    picture.colorspace_settings.name = colour_space
    picture.pack()
    picture.filepath_raw = f"//{Path(path).name}"
    return picture


def add_material(kind, colours, data):
    """The material of `kind`, whose pictures are nodes named after what they hold."""
    pictures, inputs = MATERIALS[kind]
    material = bpy.data.materials.new(kind)
    material.use_nodes = True
    nodes, links = material.node_tree.nodes, material.node_tree.links
    surface = next(node for node in nodes if node.type == "BSDF_PRINCIPLED")
    surface.name = "Surface"
    for name, value in inputs.items():
        surface.inputs[name].default_value = value
    placed = {}
    for row, name in enumerate(pictures):
        placed[name] = nodes.new("ShaderNodeTexImage")
        placed[name].name = placed[name].label = name
        placed[name].image = colours if name == "Colours" else data
        placed[name].location = (-700, 300 - 300 * row)
    links.new(placed["Colours"].outputs["Color"], surface.inputs["Base Color"])
    if kind in ("HAIR", "GLASS"):
        links.new(placed["Colours"].outputs["Alpha"], surface.inputs["Alpha"])
    if kind == "GLASS":
        material.surface_render_method = "BLENDED"
    if "Finish" in placed:
        parts = nodes.new("ShaderNodeSeparateColor")
        parts.location = (-350, 0)
        links.new(placed["Finish"].outputs["Color"], parts.inputs["Color"])
        links.new(parts.outputs["Green"], surface.inputs["Roughness"])
        if kind == "ACCESSORY":
            links.new(parts.outputs["Blue"], surface.inputs["Metallic"])
    if "Normals" in placed:
        slopes = nodes.new("ShaderNodeNormalMap")
        slopes.location = (-350, -300)
        links.new(placed["Normals"].outputs["Color"], slopes.inputs["Color"])
        links.new(slopes.outputs["Normal"], surface.inputs["Normal"])
    return material


def add_rig(collection):
    """A rig of one bone, with a collection for the bones people move and a hidden one for the rest, and an action."""
    armature = bpy.data.armatures.new("Rig")
    armature.display_type = "STICK"
    rig = bpy.data.objects.new("Rig", armature)
    rig.show_in_front = True
    collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    bone = armature.edit_bones.new("Bone")
    bone.tail = (0.0, 0.0, 0.1)
    bpy.ops.object.mode_set(mode="OBJECT")
    armature.collections.new("Bones").assign(armature.bones["Bone"])
    armature.collections.new("Soft parts").is_visible = False
    posed = rig.pose.bones["Bone"]
    for frame in (1, 10):
        posed.keyframe_insert("rotation_quaternion", frame=frame)
    action = rig.animation_data.action
    action.name = "Clip"
    action.use_fake_user = True
    action.use_frame_range = True
    looping = action.copy()
    looping.name = "Loop"
    looping.use_cyclic = True
    return rig, {action, looping}


def add_mesh(collection, rig, materials):
    """A triangle that the rig moves."""
    mesh = bpy.data.meshes.new("Surface")
    mesh.from_pydata([(0.0, 0.0, 0.0), (0.1, 0.0, 0.0), (0.0, 0.0, 0.1)], [], [(0, 1, 2)])
    mesh.uv_layers.new(name="UVMap")
    mesh.shade_smooth()
    for material in materials:
        mesh.materials.append(material)
    surface = bpy.data.objects.new("Surface", mesh)
    collection.objects.link(surface)
    surface.vertex_groups.new(name="Bone").add([0, 1, 2], 1.0, "REPLACE")
    surface.modifiers.new("Rig", "ARMATURE").object = rig
    surface.parent = rig


def strand_colour(nodes, links, colour):
    """The colour of single strands which look like `colour` together: light passes on from strand to strand, so
    they are darker, the more so the darker the hair, and more saturated."""
    apart = nodes.new("ShaderNodeSeparateColor")
    joined = nodes.new("ShaderNodeCombineColor")
    apart.mode = joined.mode = "HSV"
    links.new(colour, apart.inputs["Color"])
    links.new(apart.outputs[0], joined.inputs[0])
    for output, power, share in ((1, SATURATION_POWER, 1.0), (2, VALUE_POWER, VALUE_SHARE)):
        value = apart.outputs[output]
        for operation, by in (("POWER", power), ("MULTIPLY", share)):
            change = nodes.new("ShaderNodeMath")
            change.operation = operation
            change.inputs[1].default_value = by
            links.new(value, change.inputs[0])
            value = change.outputs[0]
        links.new(value, joined.inputs[output])
    return joined.outputs["Color"]


def add_hair_material():
    """Hair coloured by the attribute `colour`: with a shader made for hair in Cycles, and a usual one in EEVEE."""
    material = bpy.data.materials.new("STRANDS")
    material.use_nodes = True
    nodes, links = material.node_tree.nodes, material.node_tree.links
    nodes.clear()
    colour = nodes.new("ShaderNodeAttribute")
    colour.attribute_name = "colour"
    colour.location = (-500, 0)
    hair = nodes.new("ShaderNodeBsdfHairPrincipled")
    hair.parametrization = "COLOR"
    hair.inputs["Roughness"].default_value = 0.35
    hair.inputs["Radial Roughness"].default_value = 0.4
    hair.inputs["Random Roughness"].default_value = 0.2
    hair.inputs["IOR"].default_value = 1.4
    plain = nodes.new("ShaderNodeBsdfPrincipled")
    plain.inputs["Roughness"].default_value = 0.42
    for row, (shader, engine) in enumerate(((hair, "CYCLES"), (plain, "EEVEE"))):
        shader.location = (-200, 300 - 500 * row)
        output = nodes.new("ShaderNodeOutputMaterial")
        output.target = engine
        output.location = (150, 300 - 500 * row)
        links.new(shader.outputs["BSDF"], output.inputs["Surface"])
    links.new(strand_colour(nodes, links, colour.outputs["Color"]), hair.inputs["Color"])
    links.new(colour.outputs["Color"], plain.inputs["Base Color"])
    return material


def add_hair_nodes(lines, material):
    """Nodes that make hair of the edges of `lines`, as thick as the attribute `radius`."""
    group = bpy.data.node_groups.new("Hair along lines", "GeometryNodeTree")
    group.is_modifier = True
    for direction in ("INPUT", "OUTPUT"):
        group.interface.new_socket("Geometry", in_out=direction, socket_type="NodeSocketGeometry")
    nodes, links = group.nodes, group.links
    kinds = (
        "GeometryNodeObjectInfo",
        "GeometryNodeMeshToCurve",
        "GeometryNodeCurveSplineType",
        "GeometryNodeSetSplineResolution",
        "GeometryNodeSetCurveRadius",
        "GeometryNodeSetMaterial",
        "NodeGroupOutput",
    )
    source, curves, smooth, pieces, thick, painted, output = (nodes.new(kind) for kind in kinds)
    for column, node in enumerate((source, curves, smooth, pieces, thick, painted, output)):
        node.location = (200 * column, 0)
    source.transform_space = "RELATIVE"
    source.inputs["Object"].default_value = lines
    smooth.spline_type = "CATMULL_ROM"
    pieces.inputs["Resolution"].default_value = HAIR_PIECES
    painted.inputs["Material"].default_value = material
    radius = nodes.new("GeometryNodeInputNamedAttribute")
    radius.data_type = "FLOAT"
    radius.inputs["Name"].default_value = "radius"
    radius.location = (600, -250)
    links.new(radius.outputs["Attribute"], thick.inputs["Radius"])
    links.new(source.outputs["Geometry"], curves.inputs["Mesh"])
    for before, after in ((curves, smooth), (smooth, pieces), (pieces, thick), (thick, painted), (painted, output)):
        links.new(before.outputs[0], after.inputs[0])
    return group


def add_hair(collection, rig):
    """Hair that follows a line, which the rig moves and which is not shown itself."""
    mesh = bpy.data.meshes.new("Hair lines")
    mesh.from_pydata([(0.0, 0.0, 0.0), (0.0, 0.0, 0.1)], [(0, 1)], [])
    mesh.attributes.new("radius", "FLOAT", "POINT")
    mesh.attributes.new("colour", "BYTE_COLOR", "POINT")
    lines = bpy.data.objects.new("Hair lines", mesh)
    lines.vertex_groups.new(name="Bone").add([0, 1], 1.0, "REPLACE")
    lines.modifiers.new("Rig", "ARMATURE").object = rig
    lines.hide_render = lines.hide_viewport = True
    hair = bpy.data.objects.new("Hair", bpy.data.hair_curves.new("Hair"))
    material = add_hair_material()
    hair.data.materials.append(material)
    hair.modifiers.new("Hair", "NODES").node_group = add_hair_nodes(lines, material)
    for thing in (lines, hair):
        collection.objects.link(thing)
        thing.parent = rig


def add_levels(collection):
    """A collection for the level of detail that is shown, and one that is left out of the view until it is ticked."""
    for name in ("Shown level", "Other level"):
        collection.children.link(bpy.data.collections.new(name))
    inside = bpy.context.view_layer.layer_collection.children[collection.name].children
    inside["Other level"].exclude = True


def add_studio(scene):
    """Lamps, a camera and a dim surrounding."""
    from mathutils import Vector

    def aimed(name, data, place):
        thing = bpy.data.objects.new(name, data)
        thing.location = place
        thing.rotation_euler = (Vector(CHEST) - Vector(place)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(thing)
        return thing

    for name, place, power, side, colour in LAMPS:
        lamp = bpy.data.lights.new(name, "AREA")
        lamp.energy, lamp.size, lamp.color = power, side, colour
        aimed(name, lamp, place)
    camera = bpy.data.cameras.new("Camera")
    camera.lens = 70.0
    scene.camera = aimed("Camera", camera, (-0.9, -5.0, 1.35))
    world = bpy.data.worlds.new("Studio")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.05, 0.052, 0.058, 1.0)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 1.0
    scene.world = world


def face_character():
    """Makes every view of the scene show the character from the front, with its materials."""
    for screen in bpy.data.screens:
        for area in screen.areas:
            for space in area.spaces:
                if space.type == "VIEW_3D":
                    space.shading.type = "MATERIAL"
                    space.region_3d.view_perspective = "PERSP"
                    space.region_3d.view_location = CHEST
                    space.region_3d.view_rotation = Euler((1.5, 0.0, 0.3)).to_quaternion()
                    space.region_3d.view_distance = 4.0


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = FRAMES_PER_SECOND
    scene.render.resolution_x, scene.render.resolution_y = 1080, 1920
    scene.frame_start, scene.frame_current = 0, 0
    collection = bpy.data.collections.new("Character")
    scene.collection.children.link(collection)
    scene.render.hair_type = "STRIP"
    with tempfile.TemporaryDirectory() as folder:
        colours = add_picture(Path(folder), "Colours", "PNG", "sRGB")
        data = add_picture(Path(folder), "Data", "JPEG", "Non-Color")
        materials = [add_material(kind, colours, data) for kind in MATERIALS]
        rig, actions = add_rig(collection)
        add_mesh(collection, rig, materials)
        add_hair(collection, rig)
        add_levels(collection)
        add_studio(scene)
        bpy.data.texts.new("Credits")
        for action in actions:
            action.use_fake_user = True
        face_character()
        saved = Path(folder) / "template.blend"
        bpy.ops.wm.save_as_mainfile(filepath=str(saved), compress=False)
        OUTPUT.parent.mkdir(parents=True, exist_ok=True)
        OUTPUT.write_bytes(saved.read_bytes().replace(str(saved).encode(), bytes(len(str(saved)))))


if __name__ == "__main__":
    main()
