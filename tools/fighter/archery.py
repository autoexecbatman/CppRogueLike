"""Build the back gear and the six-frame bow shot.

Usage, inside Blender on Armed-Fighter.blend:

    kit = build_archery(bpy.data.objects["Recruit"])
    kit.quiver.hide_render = False
    rig.animation_data.action = kit.action    # frames 1 to 6
    kit.bows[2].hide_render = False           # the bow at full draw

`build_archery` links the collection "Archery" into the scene and leaves
the rig on the action it had. Lengths are metres.
"""

from dataclasses import dataclass
from functools import partial
from math import cos, pi, sin

import bpy
from mathutils import Vector

from meshes import MeshBuilder, material
from poses import LEFT, RIGHT, UPRIGHT, ArmPoser, rotation

ACROSS = Vector((1, 0, 0))
BEHIND = Vector((0, 1, 0))
QUIVER_BOTTOM = Vector((0.115, 0.27, 0.93))
QUIVER_TOP = Vector((-0.18, 0.28, 1.521))
QUIVER_ARROWS = 7
STOWED_GRIP = Vector((0.014, 0.384, 1.17))
# How far the string stands from the grip of an undrawn bow.
STRING_GAP = 0.176
LIMB_STEPS = 24
AIM = Vector((0.32, -1, 0.025)).normalized()
ARROW_LENGTH = 0.72
# Each shot frame's bow arm lift and string draw, from none to full.
SHOT_FRAMES = ((0, 0), (0.61, 0.36), (1, 1), (1, 0), (0.85, 0), (0.26, 0))
# The string has left the hand from this frame on.
RELEASE_FRAME = 3


@dataclass(frozen=True)
class Surfaces:
    """The materials of the bows, arrows and quiver."""

    yew: bpy.types.Material
    linen: bpy.types.Material
    hide: bpy.types.Material
    feather: bpy.types.Material
    red: bpy.types.Material
    iron: bpy.types.Material
    brass: bpy.types.Material


@dataclass(frozen=True)
class ArcheryKit:
    """What build_archery made: the gear, a bow for each frame, the action."""

    collection: bpy.types.Collection
    quiver: bpy.types.Object
    stowed: bpy.types.Object
    bows: list[bpy.types.Object]
    action: bpy.types.Action
    surfaces: Surfaces


def make_surfaces() -> Surfaces:
    """Make the kit's materials; brass comes from the fighter's file.

    Example:
        make_surfaces().yew.name    # "Yew heartwood"

    """
    return Surfaces(
        yew=material("Yew heartwood", (0.25, 0.092, 0.023), 0.0, 0.49),
        linen=material("Waxed linen", (0.69, 0.54, 0.33), 0.0, 0.49),
        hide=material("Bridle leather", (0.091, 0.026, 0.008), 0.0, 0.49),
        feather=material("Goose feathers", (0.55, 0.49, 0.34), 0.0, 0.49),
        red=material("Fletching", (0.34, 0.032, 0.013), 0.0, 0.49),
        iron=material("Horn nocks", (0.039, 0.025, 0.018), 0.0, 0.49),
        brass=bpy.data.materials["Old brass"],
    )


def add_arrow(
    builder: MeshBuilder,
    surfaces: Surfaces,
    start: Vector,
    end: Vector,
    has_tip: bool,
) -> None:
    """Add an arrow from its nock at start to its point at end.

    Example:
        add_arrow(builder, surfaces, nock, nock + AIM * 0.72, True)

    """
    axis = (end - start).normalized()
    builder.rod(start, end, 0.008, surfaces.yew)
    if has_tip:
        builder.pipe(
            [end - axis * 0.042, end - axis * 0.037, end],
            [0.008, 0.021, 0.001],
            surfaces.iron,
            10,
        )
    for vane in range(3):
        outward = (
            rotation(axis, vane * 2 * pi / 3) @ axis.orthogonal().normalized()
        )
        # One vane is red, as on a real arrow, to show the nock's turn.
        colour = surfaces.feather if vane else surfaces.red
        for strip in range(3):
            base = start + outward * (0.005 + 0.006 * strip)
            builder.rod(
                base + axis * (0.018 + 0.011 * strip),
                base + axis * (0.125 - 0.013 * strip),
                0.0045,
                colour,
            )
    for along in (0.008, 0.132):
        builder.rod(
            start + axis * along,
            start + axis * (along + 0.012),
            0.009,
            surfaces.red,
        )


def limb_point(
    grip: Vector, tip: Vector, back: Vector, draw: float, along: float
) -> Vector:
    """Return a place on a bow's limb, along from 0 at grip to 1 at its end.

    The limb runs towards tip and curves towards back, more with the draw.

    Example:
        limb_point(Vector(), UPRIGHT, BEHIND, 0, 1)
        # Vector((0, 0.176, 0.865))

    """
    return (
        grip
        + tip * (along * (0.865 - 0.065 * draw))
        + back * (STRING_GAP + 0.127 * draw) * (along**2.45)
    )


def add_bow(
    builder: MeshBuilder,
    surfaces: Surfaces,
    grip: Vector,
    up: Vector,
    back: Vector,
    draw: float,
    nock: Vector,
) -> None:
    """Add a longbow held at grip, bent by draw from 0 to 1.

    The limbs run along up and bend towards back; the string meets at nock.

    Example:
        add_bow(builder, surfaces, grip, UPRIGHT, BEHIND, 0, nock)
        # an undrawn bow, 1.73 m from end to end

    """
    builder.rod(grip - 0.105 * up, grip + 0.105 * up, 0.015, surfaces.hide)
    for wrap in range(-5, 6):
        point = grip + wrap * 0.016 * up
        builder.rod(point, point + 0.004 * up, 0.016, surfaces.iron)
    for side in (-1, 1):
        limb = partial(limb_point, grip, side * up, back, draw)
        steps = range(2, LIMB_STEPS + 1)
        builder.pipe(
            [limb(step / LIMB_STEPS) for step in steps],
            [0.022 - 0.012 * step / LIMB_STEPS for step in steps],
            surfaces.yew,
            14,
        )
        for along in (0.122, 0.155, 0.86, 0.91):
            builder.rod(
                limb(along),
                limb(along + 0.016),
                0.023 - 0.011 * along,
                surfaces.brass if along < 0.2 else surfaces.iron,
            )
        builder.rod(limb(0.974), limb(1.01), 0.013, surfaces.iron)
        builder.rod(limb(1), nock, 0.0028, surfaces.linen)


def carry_on_spine(rig: bpy.types.Object, gear: bpy.types.Object) -> None:
    """Make gear follow the rig's spine, as if strapped to the back.

    Example:
        carry_on_spine(rig, quiver)    # quiver.parent is now rig

    """
    gear.parent = rig
    corners = list(range(len(gear.data.vertices)))
    gear.vertex_groups.new(name="Spine").add(corners, 1, "REPLACE")
    gear.modifiers.new("Carry", "ARMATURE").object = rig


def build_quiver(
    surfaces: Surfaces, collection: bpy.types.Collection
) -> bpy.types.Object:
    """Model the quiver and its arrows where they hang on the back.

    Example:
        build_quiver(surfaces, collection).name    # "Quiver"

    """
    builder = MeshBuilder("Quiver")
    axis = (QUIVER_TOP - QUIVER_BOTTOM).normalized()
    builder.pipe(
        [
            QUIVER_BOTTOM,
            QUIVER_BOTTOM + 0.04 * axis,
            QUIVER_TOP - 0.02 * axis,
            QUIVER_TOP,
        ],
        [0.063, 0.071, 0.09, 0.089],
        surfaces.hide,
        32,
    )
    for along, radius in (
        (0.02, 0.073),
        (0.1, 0.077),
        (0.54, 0.09),
        (0.634, 0.094),
    ):
        band = QUIVER_BOTTOM + along * axis
        builder.rod(band, band + 0.022 * axis, radius, surfaces.iron)
        builder.rod(band, band + 0.006 * axis, radius + 0.002, surfaces.brass)
    builder.rod(QUIVER_TOP, QUIVER_TOP + axis * 0.003, 0.08, surfaces.iron)
    for number in range(QUIVER_ARROWS):
        angle = number * 2 * pi / QUIVER_ARROWS
        spread = Vector((cos(angle), sin(angle), 0.5 * cos(angle)))
        height = 0.19 + 0.032 * sin(number * QUIVER_ARROWS)
        add_arrow(
            builder,
            surfaces,
            QUIVER_TOP + axis * height + 0.085 * spread,
            QUIVER_TOP - 0.064 * axis + 0.04 * spread,
            False,
        )
    return builder.build(collection)


def build_stowed_bow(
    surfaces: Surfaces, collection: bpy.types.Collection
) -> bpy.types.Object:
    """Model the longbow slung across the back.

    Example:
        build_stowed_bow(surfaces, collection).name
        # "Stowed longbow"

    """
    builder = MeshBuilder("Stowed longbow")
    add_bow(
        builder,
        surfaces,
        STOWED_GRIP,
        Vector((0.68, 0, 0.733)).normalized(),
        Vector((-0.733, 0, 0.68)).normalized(),
        0,
        STOWED_GRIP + Vector((-0.733, 0, 0.68)) * STRING_GAP,
    )
    return builder.build(collection)


def draw_hand_goal(
    frame: int, lift: float, draw: float, nock: float
) -> Vector:
    """Return where the string hand goes: to the string, then away from it.

    nock is the height of the arrow's rest on the bow.

    Example:
        draw_hand_goal(3, 1, 0, 1.4)    # Vector((-0.132, -0.249, 1.416))

    """
    if frame < RELEASE_FRAME:
        return Vector(
            (0.12 - 0.133 * lift, -0.29 + 0.023 * lift, nock + 0.035 * draw)
        )
    if frame == RELEASE_FRAME:
        return Vector((-0.132, -0.249, 1.416))
    return Vector((-0.27, -0.27, 1.13 - 0.21 * (frame - RELEASE_FRAME - 1)))


def pose_shot(
    poser: ArmPoser,
    surfaces: Surfaces,
    collection: bpy.types.Collection,
    frame: int,
) -> bpy.types.Object:
    """Pose one frame of the shot and return the bow drawn to match it.

    Example:
        pose_shot(poser, surfaces, collection, 2).name    # "Shot 3"
        pose_shot(poser, surfaces, collection, 6)    # IndexError

    """
    lift, draw = SHOT_FRAMES[frame]
    poser.turn("Spine", rotation("Z", -0.27 - 0.32 * lift))
    poser.turn("Head", rotation("Z", -0.03))
    up = rotation("Y", 0.37 - 0.22 * lift) @ UPRIGHT
    grip = poser.reach(
        LEFT,
        Vector(
            (0.34 - 0.184 * lift, -0.46 - 0.165 * lift, 0.96 + 0.365 * lift)
        ),
        Vector((0.8, 0, -1)),
        -BEHIND,
        up,
    )
    rest = grip + up * 0.052 - ACROSS * 0.024
    string_hand = poser.reach(
        RIGHT,
        draw_hand_goal(frame, lift, draw, rest.z),
        Vector((-1, 0.48, -0.48 + 0.63 * lift)),
        Vector((0.54, -0.84, 0)),
        UPRIGHT,
    )
    is_nocked = frame < RELEASE_FRAME
    builder = MeshBuilder(f"Shot {frame + 1}")
    nock = string_hand if is_nocked else rest - 0.18 * AIM
    add_bow(builder, surfaces, grip, up, -AIM, draw, nock)
    if is_nocked:
        flight = (rest - string_hand).normalized() * ARROW_LENGTH
        add_arrow(builder, surfaces, string_hand, flight + string_hand, True)
    return builder.build(collection)


def build_archery(rig: bpy.types.Object) -> ArcheryKit:
    """Model the kit and key the shot into a new action, frames 1 to 6.

    Example:
        len(build_archery(rig).bows)    # 6

    """
    scene = bpy.context.scene
    surfaces = make_surfaces()
    collection = bpy.data.collections.new("Archery")
    scene.collection.children.link(collection)
    quiver = build_quiver(surfaces, collection)
    carry_on_spine(rig, quiver)
    stowed = build_stowed_bow(surfaces, collection)
    carry_on_spine(rig, stowed)

    original = rig.animation_data.action
    original.use_fake_user = True
    action = bpy.data.actions["Sword cut"].copy()
    action.name = "Longbow"
    action.use_fake_user = True
    rig.animation_data.action = action
    poser = ArmPoser(rig)
    bows = []
    for frame in range(len(SHOT_FRAMES)):
        scene.frame_set(frame + 1)
        bows.append(pose_shot(poser, surfaces, collection, frame))
    rig.animation_data.action = original
    return ArcheryKit(collection, quiver, stowed, bows, action, surfaces)
