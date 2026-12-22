"""Pose an open-handed spell release and its light, six frames.

Usage, inside Blender on Armed-Fighter.blend:

    for frame in cast_frames(rig, group, idle):
        render(frame)    # the figure is posed until the next turn

`idle` is the standing action; it is copied, never changed.
"""

from collections.abc import Iterator
from math import cos, sin

import bpy
from mathutils import Vector

from poses import RIGHT, STANDING_FRAME, UPRIGHT, ArmPoser, rotation

MOTES = 5
ELBOW = Vector((-1, 0.3, -1))
AHEAD = Vector((0, -1, 0))
# Gather above the palm, turn through the shoulder, extend and recover:
# the palm's x, y, z, the twist, the lift, the spark's radius and power.
CAST_FRAMES = (
    (-0.37, -0.34, 1.04, -0.08, 0.25, 0, 0),
    (-0.43, -0.31, 1.32, -0.22, 0.76, 0.049, 5),
    (-0.47, -0.24, 1.58, -0.31, 1, 0.086, 13),
    (-0.21, -0.69, 1.47, 0.32, 0.14, 0.116, 27),
    (-0.20, -0.67, 1.34, 0.28, 0, 0.044, 7),
    (-0.34, -0.42, 1.06, 0.04, 0.12, 0, 0),
)


def make_lamp(group: bpy.types.Collection) -> bpy.types.Object:
    """Make the blue light that the spell throws on the figure.

    Example:
        make_lamp(group).name    # "Palm light"

    """
    lamp = bpy.data.lights.new("Spell light", "POINT")
    lamp.color = (0.15, 0.62, 1.0)
    lamp.shadow_soft_size = 0.09
    light = bpy.data.objects.new("Palm light", lamp)
    group.objects.link(light)
    return light


def make_sparks(group: bpy.types.Collection) -> list[bpy.types.Object]:
    """Make the glowing core and its motes; the core is first.

    Example:
        len(make_sparks(group))    # 6: the core and five motes

    """
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=1)
    core = bpy.context.object
    core.users_collection[0].objects.unlink(core)
    group.objects.link(core)
    core.visible_shadow = False
    surface = bpy.data.materials.new("Spell core")
    nodes = surface.node_tree.nodes
    glow = nodes.new("ShaderNodeEmission")
    glow.inputs["Color"].default_value = (0.092, 0.42, 1, 1)
    glow.inputs["Strength"].default_value = 1.22
    surface.node_tree.links.new(
        glow.outputs[0], nodes["Material Output"].inputs["Surface"]
    )
    core.data.materials.append(surface)
    motes = [core.copy() for _ in range(MOTES)]
    for mote in motes:
        group.objects.link(mote)
    return [core, *motes]


def cast_frames(
    rig: bpy.types.Object,
    group: bpy.types.Collection,
    idle: bpy.types.Action,
) -> Iterator[int]:
    """Pose each frame of the cast in turn and yield its number.

    Example:
        list(cast_frames(rig, group, idle))    # [0, 1, 2, 3, 4, 5]

    """
    rig.animation_data.action = idle.copy()
    poser = ArmPoser(rig)
    light = make_lamp(group)
    core, *motes = make_sparks(group)
    for frame, (x, y, z, twist, lift, radius, power) in enumerate(CAST_FRAMES):
        # Start each pose on the same planted stance.
        bpy.context.scene.frame_set(STANDING_FRAME)
        poser.turn("Spine", rotation("Z", twist))
        poser.turn("Head", rotation("Z", 0))
        direction = (AHEAD * (1 - lift) + UPRIGHT * lift).normalized()
        palm = poser.reach(
            RIGHT,
            Vector((x, y, z)),
            ELBOW,
            direction,
            Vector((0, lift, 1 - lift)),
        )
        light.location = core.location = palm + direction * 0.17
        light.data.energy = power
        core.hide_render = radius == 0
        core.scale = (radius,) * 3
        for index, mote in enumerate(motes):
            angle = index * 2.4 + frame * 0.87
            orbit = Vector((cos(angle), sin(angle), (index - 2) * 0.55))
            mote.location = core.location + orbit * (radius + 0.083)
            mote.scale = (0.019 + index * 0.003,) * 3
            mote.hide_render = core.hide_render
        yield frame
