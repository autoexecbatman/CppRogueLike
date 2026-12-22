"""Pose the crossbow and sling shots, six frames each.

Usage, inside Blender:

    shot = build_shot("crossbow", rig, collection, surfaces)
    rig.animation_data.action = shot.action    # frames 1 to 6
    shot.weapons[0].hide_render = False        # the crossbow on frame 1

The bolt or stone leaves on the fourth frame, as the arrow does in
archery.py. Lengths are metres.
"""

from collections.abc import Callable
from dataclasses import dataclass
from math import cos, pi

import bpy
from mathutils import Vector

from archery import RELEASE_FRAME, Surfaces
from meshes import MeshBuilder
from poses import (
    ACTION_FRAMES,
    LEFT,
    RIGHT,
    UPRIGHT,
    ArmPoser,
    rotation,
)

RIGHT_ELBOW = Vector((-1, 0.4, -0.7))
LEFT_ELBOW = Vector((0.8, 0.1, -1))
# The throwing elbow stays low; raised, it tears at the sleeve.
SLING_ELBOW = Vector((-1, 0.3, -1))
# The left hand holds the crossbow this far ahead of the trigger.
STOCK_GAP = 0.24
PROD_REACH = 0.31
PROD_STEPS = 8
STONE_RADIUS = 0.055
# Each crossbow frame: the trigger hand and the aim.
CROSSBOW_FRAMES = (
    ((-0.12, -0.22, 1.19), (0.30, -0.90, -0.28)),
    ((-0.13, -0.22, 1.28), (0.25, -0.95, -0.12)),
    ((-0.12, -0.20, 1.38), (0.25, -0.97, 0.00)),
    ((-0.12, -0.18, 1.38), (0.25, -0.97, 0.05)),
    ((-0.12, -0.16, 1.37), (0.25, -0.95, 0.14)),
    ((-0.13, -0.23, 1.20), (0.25, -0.93, -0.25)),
)
# Each sling frame: the throwing hand, the pouch from it, and the twist.
SLING_FRAMES = (
    ((-0.30, -0.30, 1.12), (0.30, -0.14, 0.02), -0.10),
    ((-0.42, -0.28, 1.56), (-0.36, 0.20, 0.12), -0.30),
    ((-0.38, -0.26, 1.60), (0.06, 0.38, 0.16), -0.25),
    ((-0.20, -0.56, 1.42), (0.08, -0.42, 0.06), 0.15),
    ((-0.08, -0.48, 1.20), (0.16, -0.24, -0.32), 0.32),
    ((-0.30, -0.28, 1.02), (0.02, -0.06, -0.43), 0.10),
)


@dataclass(frozen=True)
class Shot:
    """A posed shot: its action and the weapon as it is on each frame."""

    action: bpy.types.Action
    weapons: list[bpy.types.Object]


def add_crossbow(
    builder: MeshBuilder,
    surfaces: Surfaces,
    trigger: Vector,
    aim: Vector,
    is_loaded: bool,
) -> None:
    """Add a crossbow held at trigger, spanned with a bolt when loaded.

    Example:
        add_crossbow(builder, surfaces, trigger, aim, False)
        # the string rests forward, with no bolt

    """
    across = aim.cross(UPRIGHT).normalized()
    above = across.cross(aim)
    top = trigger + above * 0.06
    builder.pipe(
        [top - aim * 0.24, top - aim * 0.08, top + aim * 0.42],
        [0.034, 0.024, 0.022],
        surfaces.yew,
        10,
    )
    builder.rod(trigger, top, 0.012, surfaces.iron)
    front = top + aim * 0.38
    bend = 0.13 if is_loaded else 0.08
    # The steel prod curves back towards the string at both tips.
    points = [
        front
        + across * (PROD_REACH * step / PROD_STEPS)
        - aim * (bend * (step / PROD_STEPS) ** 2)
        for step in range(-PROD_STEPS, PROD_STEPS + 1)
    ]
    radii = [
        0.009 + 0.009 * cos(step / PROD_STEPS * pi / 2)
        for step in range(-PROD_STEPS, PROD_STEPS + 1)
    ]
    builder.pipe(points, radii, bpy.data.materials["Forged iron"], 10)
    nut = top + aim * (0.08 if is_loaded else 0.29) + above * 0.026
    for tip in (points[0], points[-1]):
        builder.rod(tip, nut, 0.004, surfaces.linen)
    if is_loaded:
        builder.rod(nut, nut + aim * 0.36, 0.009, surfaces.yew)
        builder.pipe(
            [nut + aim * 0.36, nut + aim * 0.42],
            [0.017, 0.001],
            bpy.data.materials["Tempered steel"],
            10,
        )


def add_sling(
    builder: MeshBuilder,
    surfaces: Surfaces,
    palm: Vector,
    pouch: Vector,
    is_loaded: bool,
) -> None:
    """Add the sling's two cords from palm to its pouch, and its stone.

    Example:
        add_sling(builder, surfaces, palm, pouch, True)
        # two cords, and the stone in the pouch

    """
    side = (pouch - palm).cross(UPRIGHT).normalized() * STONE_RADIUS
    builder.rod(palm, pouch + side, 0.007, surfaces.linen)
    if is_loaded:
        builder.rod(palm, pouch - side, 0.007, surfaces.linen)
        builder.pipe(
            [
                pouch + UPRIGHT * STONE_RADIUS * cos(step * pi / 6)
                for step in range(7)
            ],
            [
                max(0.001, STONE_RADIUS * abs(cos((step - 3) * pi / 6)))
                for step in range(7)
            ],
            bpy.data.materials["Tempered steel"],
            10,
        )
    else:
        # The freed cord trails past the pouch.
        builder.rod(
            pouch + side, pouch * 1.3 - palm * 0.3, 0.007, surfaces.linen
        )
    builder.rod(pouch - side * 1.2, pouch + side * 1.2, 0.024, surfaces.hide)


def pose_crossbow(
    poser: ArmPoser, builder: MeshBuilder, surfaces: Surfaces, frame: int
) -> None:
    """Pose one crossbow frame and model the crossbow in its hands.

    Example:
        pose_crossbow(poser, builder, surfaces, 3)    # the bolt is gone
        pose_crossbow(poser, builder, surfaces, 6)    # IndexError

    """
    goal, direction = CROSSBOW_FRAMES[frame]
    aim = Vector(direction).normalized()
    poser.turn("Spine", rotation("Z", -0.25))
    poser.turn("Head", rotation("Z", 0.05))
    trigger = poser.reach(RIGHT, Vector(goal), RIGHT_ELBOW, aim, UPRIGHT)
    poser.reach(LEFT, trigger + aim * STOCK_GAP, LEFT_ELBOW, aim, UPRIGHT)
    add_crossbow(builder, surfaces, trigger, aim, frame < RELEASE_FRAME)


def pose_sling(
    poser: ArmPoser, builder: MeshBuilder, surfaces: Surfaces, frame: int
) -> None:
    """Pose one sling frame and model the sling in the hand.

    Example:
        pose_sling(poser, builder, surfaces, 3)    # the stone is gone
        pose_sling(poser, builder, surfaces, 6)    # IndexError

    """
    goal, trail, twist = SLING_FRAMES[frame]
    poser.turn("Spine", rotation("Z", twist))
    poser.turn("Head", rotation("Z", 0))
    outward = Vector(trail)
    palm = poser.reach(
        RIGHT, Vector(goal), SLING_ELBOW, Vector((0, -1, 0.2)), UPRIGHT
    )
    # The left hand seats the stone, then points at the target.
    left_goal = palm + outward if frame == 0 else Vector((0.22, -0.46, 1.22))
    poser.reach(LEFT, left_goal, LEFT_ELBOW, Vector((0, -1, 0)), UPRIGHT)
    add_sling(builder, surfaces, palm, palm + outward, frame < RELEASE_FRAME)


SHOTS: dict[str, Callable[[ArmPoser, MeshBuilder, Surfaces, int], None]] = {
    "crossbow": pose_crossbow,
    "sling": pose_sling,
}


def build_shot(
    kind: str,
    rig: bpy.types.Object,
    collection: bpy.types.Collection,
    surfaces: Surfaces,
) -> Shot:
    """Key a shot of SHOTS into a new action and model its weapons.

    The rig is left on the new action and every weapon starts hidden.

    Example:
        len(build_shot("sling", rig, collection, surfaces).weapons)    # 6
        build_shot("cannon", rig, collection, surfaces)    # KeyError

    """
    pose = SHOTS[kind]
    action = bpy.data.actions["Sword cut"].copy()
    action.name = kind
    rig.animation_data.action = action
    poser = ArmPoser(rig)
    weapons = []
    for frame in range(ACTION_FRAMES):
        bpy.context.scene.frame_set(frame + 1)
        builder = MeshBuilder(f"{kind} {frame + 1}")
        pose(poser, builder, surfaces, frame)
        weapon = builder.build(collection)
        weapon.hide_render = True
        weapons.append(weapon)
    return Shot(action, weapons)
