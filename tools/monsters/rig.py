"""Fit a skeleton to a monster's mesh and key its sixteen-frame idle.

render.py calls animate inside Blender, with a mesh that faces south (-Y) and
stands on the ground:

    from rig import animate
    animate(model, "goblin", points)   # -> the rig, keyed on frames 1 to 16
    body_plan("goblin")                # -> "biped"
    body_plan("giant_rat")             # -> "rat"

PLANS holds how each body plan is fitted and posed. To add a plan, write its
fit and pose functions and give them an entry there.

Joints are placed by share of the mesh's own width, length and height, so one
plan fits every monster of that shape. Each vertex follows its bones by weights
from 0 to 1, and the Root bone takes whatever the others leave.
"""

from collections.abc import Callable
from functools import partial
from math import cos, sin, tau
from typing import Any, NamedTuple

import bpy
import numpy as np
import numpy.typing as npt
from mathutils import Matrix, Vector

from models import FRAMES, MONSTERS

type Array = npt.NDArray[np.floating[Any]]
type Point = tuple[float, float, float]

WEIGHT_LEVELS = 48
SIDES = [(-1, "R"), (1, "L")]
LEGS_PER_SIDE = 4
CENTIPEDE_SEGMENTS = 11
STILL = Vector()

# The body plans of the animals, which models.py does not list.
ANIMAL_PLANS = {
    "bat": "bat",
    "rat": "rat",
    "giant_rat": "rat",
    "spider_small": "spider",
    "spider_weaver": "spider",
    "spider_giant": "spider",
    "giant_centipede": "centipede",
}

# Where the rat's tail joints lie, as shares of width, length and height.
RAT_TAIL = [
    (-0.13, 0.25, 0.34),
    (-0.02, 0.405, 0.23),
    (0.18, 0.45, 0.08),
    (0.39, 0.29, 0.04),
    (0.47, 0.01, 0.04),
]
RAT_TAIL_BONES = 4


class Body(NamedTuple):
    """A mesh's size, and each vertex's place as a share of it.

    across runs right to left, along from the head to the tail, both from
    -0.5 to 0.5; up runs from the ground at 0 to the top at 1.
    """

    width: float
    length: float
    height: float
    across: Array
    along: Array
    up: Array

    def at(self, across: float, along: float, up: float) -> Point:
        """Return the point at these shares of the body.

        Example:
            body.at(0, 0, 1)   # -> (0, 0, height), the top of the middle

        """
        return across * self.width, along * self.length, up * self.height


def body_plan(name: str) -> str:
    """Return the name of a monster's body plan, a key of PLANS.

    Example:
        body_plan("goblin")      # -> "biped"
        body_plan("giant_rat")   # -> "rat"
        body_plan("nobody")      # raises KeyError

    """
    return MONSTERS[name].rig if name in MONSTERS else ANIMAL_PLANS[name]


def ramp(low: float, high: float, values: Array) -> Array:
    """Step smoothly from 0 at or below low to 1 at or above high.

    Example:
        ramp(0, 1, np.array([-1, 0.5, 2]))   # -> [0.0, 0.5, 1.0]

    """
    share: Array = np.clip((values - low) / (high - low), 0, 1)
    return share * share * (3 - 2 * share)


class Skeleton:
    """The bones being fitted, and how strongly each one pulls each vertex."""

    def __init__(self, armature: bpy.types.Armature) -> None:
        """Start with no bones; the armature must be in edit mode.

        Example:
            Skeleton(armature).weights   # -> {}

        """
        self.armature = armature
        self.weights: dict[str, Array] = {}

    def add(
        self,
        name: str,
        head: Point,
        tail: Point,
        parent: str,
        influence: Array,
    ) -> None:
        """Add a bone from head to tail, hung on parent, pulling by influence.

        Example:
            skeleton.add("Head", neck, crown, "Spine", influence)

        """
        joint = self.armature.edit_bones.new(name)
        joint.head = head
        joint.tail = tail
        joint.parent = self.armature.edit_bones[parent]
        self.weights[name] = influence

    def add_root(self, height: float) -> None:
        """Add the bone every other hangs on, from the ground up.

        Example:
            skeleton.add_root(1.0)   # Root, from (0, 0, 0) to (0, 0, 0.35)

        """
        joint = self.armature.edit_bones.new("Root")
        joint.head = (0, 0, 0)
        joint.tail = (0, 0, height * 0.35)


def fit_upright(plan: str, skeleton: Skeleton, body: Body) -> None:
    """Fit a spine from the hips, a head, and arms or wings.

    Example:
        fit_upright("biped", skeleton, body)    # Spine, Head, ArmR, ArmL
        fit_upright("winged", skeleton, body)   # Spine, Head, WingR, WingL
        fit_upright("spirit", skeleton, body)   # the biped's bones and Hem

    """
    across, up = body.across, body.up
    upper = ramp(0.38, 0.56, up)
    head = ramp(0.8, 0.88, up) * (1 - ramp(0.12, 0.2, abs(across)))
    skeleton.add(
        "Spine", body.at(0, 0, 0.47), body.at(0, 0, 0.75), "Root", upper
    )
    skeleton.add("Head", body.at(0, 0, 0.84), body.at(0, 0, 1), "Spine", head)
    claimed = head
    for sign, side in SIDES:
        if plan == "winged":
            limb = (
                ramp(0.15, 0.27, sign * across)
                * ramp(0.42, 0.62, up)
                * (1 - head)
            )
            shoulder = body.at(sign * 0.12, 0, 0.62)
            tip = body.at(sign * 0.45, 0, 0.85)
            skeleton.add("Wing" + side, shoulder, tip, "Spine", limb)
        else:
            limb = (
                ramp(0.12, 0.2, sign * across)
                * ramp(0.12, 0.34, up)
                * (1 - ramp(0.8, 0.87, up))
                * (1 - head)
            )
            shoulder = body.at(sign * 0.13, 0, 0.78)
            hand = body.at(sign * 0.25, 0, 0.45)
            skeleton.add("Arm" + side, shoulder, hand, "Spine", limb)
        claimed = claimed + limb
    # The spine keeps what the head and limbs do not claim.
    skeleton.weights["Spine"] = upper * np.clip(1 - claimed, 0, 1)
    if plan == "spirit":
        hem = 1 - ramp(0.1, 0.36, up)
        skeleton.add("Hem", body.at(0, 0, 0.4), (0, 0, 0), "Root", hem)
        skeleton.weights["Spine"] = skeleton.weights["Spine"] * (1 - hem)


def fit_wolf(skeleton: Skeleton, body: Body) -> None:
    """Fit a neck, a tail and a breathing chest; the legs stay planted.

    Example:
        fit_wolf(skeleton, body)   # Neck, Tail, Chest

    """
    along, up = body.along, body.up
    neck = ramp(0.17, 0.31, -along) * ramp(0.36, 0.56, up)
    tail = ramp(0.27, 0.4, along) * ramp(0.3, 0.46, up)
    chest = ramp(0.42, 0.62, up) * (1 - neck) * (1 - tail)
    skeleton.add(
        "Neck", body.at(0, -0.24, 0.6), body.at(0, -0.46, 0.75), "Root", neck
    )
    skeleton.add(
        "Tail", body.at(0, 0.3, 0.6), body.at(0, 0.5, 0.5), "Root", tail
    )
    skeleton.add(
        "Chest", body.at(0, -0.1, 0.4), body.at(0, 0.2, 0.55), "Root", chest
    )


def fit_cobra(skeleton: Skeleton, body: Body) -> None:
    """Fit a raised neck and hood over coils that stay still.

    Example:
        fit_cobra(skeleton, body)   # Neck, Hood

    """
    hood = ramp(0.62, 0.76, body.up)
    neck = ramp(0.3, 0.5, body.up) * (1 - hood)
    skeleton.add(
        "Neck", body.at(0, 0, 0.35), body.at(0, 0, 0.65), "Root", neck
    )
    skeleton.add("Hood", body.at(0, 0, 0.65), body.at(0, 0, 1), "Neck", hood)


def fit_jaw(skeleton: Skeleton, body: Body) -> None:
    """Fit a lid hinged along the back edge of the chest.

    Example:
        fit_jaw(skeleton, body)   # Lid

    """
    lid = ramp(0.56, 0.66, body.up)
    hinge = body.at(0, 0.36, 0.56)
    skeleton.add("Lid", hinge, body.at(0, -0.2, 0.9), "Root", lid)


def fit_bat(skeleton: Skeleton, body: Body) -> None:
    """Fit two wings, each bending again at the wrist.

    Example:
        fit_bat(skeleton, body)   # WingR, TipR, WingL, TipL

    """
    for sign, side in SIDES:
        wing = ramp(0.055, 0.121, sign * body.across)
        tip = ramp(0.145, 0.26, sign * body.across)
        shoulder = body.at(sign * 0.07, 0, 0.52)
        wrist = body.at(sign * 0.20, 0, 0.78)
        end = body.at(sign * 0.48, 0, 0.79)
        skeleton.add("Wing" + side, shoulder, wrist, "Root", wing * (1 - tip))
        skeleton.add("Tip" + side, wrist, end, "Wing" + side, wing * tip)


def fit_rat(skeleton: Skeleton, body: Body) -> None:
    """Fit a neck, ears and a four-bone tail curling along the flank.

    Example:
        fit_rat(skeleton, body)   # Neck, Ears, Tail0 to Tail3

    """
    across, along, up = body.across, body.along, body.up
    neck = ramp(0.21, 0.36, -along) * ramp(0.04, 0.28, up)
    ears = ramp(0.63, 0.86, up) * ramp(0.15, 0.31, -along)
    skeleton.add(
        "Neck", body.at(0, -0.245, 0.46), body.at(0, -0.44, 0.35), "Root", neck
    )
    skeleton.add(
        "Ears", body.at(0, -0.32, 0.7), body.at(0, -0.32, 1), "Neck", ears
    )
    # Blend by distance along the bend, so the hindquarters and the planted
    # feet stay still.
    bend = np.arctan2(across + 0.06, along - 0.2)
    bend = np.clip((bend + 0.32) * 1.95, 0, 4)
    tail = np.maximum(
        ramp(0.21, 0.33, along),
        ramp(0.18, 0.32, across) * (1 - ramp(0.10, 0.32, up)),
    )
    for index in range(RAT_TAIL_BONES):
        band = ramp(index - 0.45, index + 0.45, bend)
        if index < RAT_TAIL_BONES - 1:
            band *= 1 - ramp(index + 0.55, index + 1.45, bend)
        parent = "Tail" + str(index - 1) if index else "Root"
        start = body.at(*RAT_TAIL[index])
        end = body.at(*RAT_TAIL[index + 1])
        skeleton.add("Tail" + str(index), start, end, parent, band * tail)


def fit_spider(skeleton: Skeleton, body: Body) -> None:
    """Fit eight two-bone legs and an abdomen; the mouth stays still.

    Example:
        fit_spider(skeleton, body)   # FemurR0, TibiaR0 to TibiaL3, Abdomen

    """
    across, along = body.across, body.along
    # Each side is cut into four sectors by angle, one a leg.
    angle = np.arctan2(along, abs(across) + 0.001)
    for sign, side in SIDES:
        for index in range(LEGS_PER_SIDE):
            start = -1.5 + 0.75 * index
            sector = ramp(start - 0.12, start + 0.12, angle) * (
                1 - ramp(start + 0.63, start + 0.87, angle)
            )
            leg = sector * ramp(0.072, 0.18, sign * across)
            outer = ramp(0.22, 0.33, np.hypot(across, along))
            hip = body.at(sign * 0.075, 0, 0.42)
            knee = body.at(sign * 0.26, (index - 1.5) * 0.165, 0.69)
            foot = body.at(sign * 0.39, (index - 1.5) * 0.28, 0)
            limb = side + str(index)
            skeleton.add("Femur" + limb, hip, knee, "Root", leg * (1 - outer))
            skeleton.add(
                "Tibia" + limb, knee, foot, "Femur" + limb, leg * outer
            )
    abdomen = ramp(0.04, 0.28, along) * (1 - ramp(0.09, 0.18, abs(across)))
    skeleton.add(
        "Abdomen",
        body.at(0, 0.04, 0.5),
        body.at(0, 0.34, 0.6),
        "Root",
        abdomen,
    )


def fit_centipede(skeleton: Skeleton, body: Body) -> None:
    """Fit a row of segments, head to tail, each blending into the next.

    Example:
        fit_centipede(skeleton, body)   # Segment0 to Segment10

    """
    last = CENTIPEDE_SEGMENTS - 1
    for index in range(CENTIPEDE_SEGMENTS):
        middle = (index - last // 2) * 0.09
        influence = np.clip(1 - abs(body.along - middle) / 0.09, 0, 1)
        # The end segments also carry everything beyond them.
        if index == 0:
            influence[body.along < middle] = 1
        if index == last:
            influence[body.along > middle] = 1
        start = body.at(0, middle, 0.45)
        end = body.at(0, middle + 0.08, 0.45)
        skeleton.add("Segment" + str(index), start, end, "Root", influence)


def bind(model: bpy.types.Object, skeleton: Skeleton) -> None:
    """Write each bone's influence into the mesh as a vertex group.

    Example:
        bind(model, skeleton)   # adds one group a bone, in 48 weight steps

    """
    weights = skeleton.weights
    weights["Root"] = np.maximum(0, 1 - sum(weights.values()))
    for name, influence in weights.items():
        group = model.vertex_groups.new(name=name)
        levels = np.rint(influence * WEIGHT_LEVELS)
        for level in range(1, WEIGHT_LEVELS + 1):
            indices = np.flatnonzero(levels == level)
            if indices.size:
                group.add(indices.tolist(), level / WEIGHT_LEVELS, "REPLACE")


class Poser:
    """Keys a rig's bones on the current frame, in the mesh's own axes."""

    def __init__(self, rig: bpy.types.Object) -> None:
        """Key the bones of this rig, which must be in object mode.

        Example:
            Poser(rig).rig.name   # -> "goblin rig"

        """
        self.rig = rig

    def key(self, name: str, turn: Point, shift: Vector) -> None:
        """Turn a bone by radians about X, Y and Z, and move it by shift.

        Example:
            poser.key("Head", (0.03, 0, 0.07), STILL)

        """
        joint = self.rig.pose.bones[name]
        basis = joint.bone.matrix_local.to_3x3()
        about_x, about_y, about_z = turn
        rotation = (
            Matrix.Rotation(about_z, 3, "Z")
            @ Matrix.Rotation(about_y, 3, "Y")
            @ Matrix.Rotation(about_x, 3, "X")
        )
        local = basis.inverted() @ rotation @ basis
        joint.rotation_quaternion = local.to_quaternion()
        joint.location = basis.inverted() @ shift
        joint.keyframe_insert(data_path="rotation_quaternion")
        joint.keyframe_insert(data_path="location")


def pose_upright(plan: str, poser: Poser, cycle: float) -> None:
    """Sway slowly; wings beat, arms swing, and a spirit bobs.

    Example:
        pose_upright("biped", poser, 0)    # keys Spine, Head, ArmR, ArmL
        pose_upright("spirit", poser, 0)   # keys those, Root and Hem

    """
    if plan == "spirit":
        poser.key("Root", (0, 0, 0), Vector((0, 0, 0.03 * sin(cycle))))
        poser.key("Hem", (0.09 * cos(cycle), 0.12 * sin(cycle - 1), 0), STILL)
    sway = (0.025 * sin(cycle), 0.02 * sin(cycle + 0.5), 0.035 * sin(cycle))
    poser.key("Spine", sway, STILL)
    poser.key(
        "Head", (0.03 * sin(2 * cycle), 0, 0.07 * sin(cycle - 0.6)), STILL
    )
    for sign, side in SIDES:
        if plan == "winged":
            beat = (0, -sign * 0.16 * sin(cycle), sign * 0.05 * cos(cycle))
            poser.key("Wing" + side, beat, STILL)
        else:
            swing = 0.07 * sin(cycle + sign * 0.4)
            lift = sign * 0.045 * (1 + sin(cycle))
            poser.key("Arm" + side, (swing, lift, 0), STILL)


def pose_wolf(poser: Poser, cycle: float) -> None:
    """Look about, wag the tail and breathe.

    Example:
        pose_wolf(poser, 0)   # keys Neck, Tail, Chest

    """
    poser.key(
        "Neck", (0.05 * sin(2 * cycle), 0, 0.09 * sin(cycle - 0.5)), STILL
    )
    poser.key("Tail", (0, 0, 0.28 * sin(2 * cycle + 0.7)), STILL)
    poser.key("Chest", (0, 0, 0), Vector((0, 0, 0.008 * sin(cycle))))


def pose_cobra(poser: Poser, cycle: float) -> None:
    """Sway the neck, with the hood following late.

    Example:
        pose_cobra(poser, 0)   # keys Neck, Hood

    """
    neck = (0.04 * sin(cycle), 0.07 * sin(cycle), 0.06 * sin(cycle + 0.4))
    hood = (
        0.03 * sin(2 * cycle),
        -0.06 * sin(cycle - 0.7),
        0.05 * sin(cycle - 0.9),
    )
    poser.key("Neck", neck, STILL)
    poser.key("Hood", hood, STILL)


def pose_jaw(poser: Poser, cycle: float) -> None:
    """Open and close the lid once.

    Example:
        pose_jaw(poser, 0)   # keys Lid

    """
    poser.key(
        "Lid", (-0.12 * (1 - cos(cycle)) - 0.04 * sin(cycle), 0, 0), STILL
    )


def pose_bat(poser: Poser, cycle: float) -> None:
    """Beat the wings once, tips trailing, the body rising against it.

    Example:
        pose_bat(poser, 0)   # keys Root, WingR, TipR, WingL, TipL

    """
    rise = Vector((0, 0, 0.042 * sin(cycle - 0.74)))
    poser.key("Root", (0.08 * cos(cycle), 0, 0), rise)
    for sign, side in SIDES:
        wing = (0, -sign * 0.66 * sin(cycle), sign * 0.18 * cos(cycle))
        tip = (0, -sign * 0.4 * sin(cycle - 0.93), sign * 0.12 * sin(cycle))
        poser.key("Wing" + side, wing, STILL)
        poser.key("Tip" + side, tip, STILL)


def pose_rat(poser: Poser, cycle: float) -> None:
    """Sniff, flick the ears and send a wave down the tail.

    Example:
        pose_rat(poser, 0)   # keys Neck, Ears, Tail0 to Tail3

    """
    poser.key("Neck", (0.104 * sin(2 * cycle), 0, 0.13 * sin(cycle)), STILL)
    poser.key("Ears", (0.16 * max(0, cos(3 * cycle)) ** 5, 0, 0), STILL)
    for index in range(RAT_TAIL_BONES):
        phase = cycle - index * 0.72
        poser.key(
            "Tail" + str(index),
            (0.028 * cos(phase), 0, 0.19 * sin(phase)),
            STILL,
        )


def pose_spider(poser: Poser, cycle: float) -> None:
    """Lift the legs in turn and dip the abdomen.

    Example:
        pose_spider(poser, 0)   # keys Abdomen and all 16 leg bones

    """
    poser.key("Abdomen", (0.09 * sin(cycle), 0, 0), STILL)
    for sign, side in SIDES:
        for index in range(LEGS_PER_SIDE):
            phase = cycle + index * tau / LEGS_PER_SIDE + sign * 0.76
            lift = max(0, sin(phase)) ** 3
            limb = side + str(index)
            femur = (0, -sign * 0.13 * lift, sign * 0.055 * cos(phase))
            poser.key("Femur" + limb, femur, STILL)
            poser.key("Tibia" + limb, (0, sign * 0.075 * lift, 0), STILL)


def pose_centipede(poser: Poser, cycle: float) -> None:
    """Send a wave down the body from the head.

    Example:
        pose_centipede(poser, 0)   # keys Segment0 to Segment10

    """
    for index in range(CENTIPEDE_SEGMENTS):
        phase = cycle - index * 0.72
        shift = Vector((0.031 * sin(phase), 0, 0.004 * sin(phase * 2)))
        poser.key("Segment" + str(index), (0, 0, -0.22 * cos(phase)), shift)


class BodyPlan(NamedTuple):
    """How one shape of monster gets its bones, and how they move.

    fit adds the bones to a skeleton. pose keys them on the current frame, at
    a point of the idle's cycle from 0 to tau.

    Example:
        PLANS["wolf"].pose(poser, 0)   # keys Neck, Tail, Chest

    """

    fit: Callable[[Skeleton, Body], None]
    pose: Callable[[Poser, float], None]


PLANS = {
    "biped": BodyPlan(
        partial(fit_upright, "biped"), partial(pose_upright, "biped")
    ),
    "spirit": BodyPlan(
        partial(fit_upright, "spirit"), partial(pose_upright, "spirit")
    ),
    "winged": BodyPlan(
        partial(fit_upright, "winged"), partial(pose_upright, "winged")
    ),
    "wolf": BodyPlan(fit_wolf, pose_wolf),
    "cobra": BodyPlan(fit_cobra, pose_cobra),
    "jaw": BodyPlan(fit_jaw, pose_jaw),
    "bat": BodyPlan(fit_bat, pose_bat),
    "rat": BodyPlan(fit_rat, pose_rat),
    "spider": BodyPlan(fit_spider, pose_spider),
    "centipede": BodyPlan(fit_centipede, pose_centipede),
}


def animate(
    model: bpy.types.Object, name: str, points: Array
) -> bpy.types.Object:
    """Rig the mesh and key its idle; returns the rig.

    points are the mesh's own vertices, facing south and standing at height 0.

    Example:
        animate(model, "goblin", points).name   # -> "goblin rig"

    """
    plan = PLANS[body_plan(name)]
    armature = bpy.data.armatures.new(name)
    rig = bpy.data.objects.new(name + " rig", armature)
    bpy.context.scene.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    rig.show_in_front = True
    armature.display_type = "STICK"

    # Bones can only be added in edit mode.
    bpy.ops.object.mode_set(mode="EDIT")
    width, length, height = np.ptp(points, axis=0)
    across, along, up = points.T
    body = Body(
        width, length, height, across / width, along / length, up / height
    )
    skeleton = Skeleton(armature)
    skeleton.add_root(height)
    plan.fit(skeleton, body)
    bpy.ops.object.mode_set(mode="OBJECT")

    model.parent = rig
    modifier = model.modifiers.new("Skeleton", "ARMATURE")
    modifier.object = rig
    modifier.use_deform_preserve_volume = True
    bind(model, skeleton)

    poser = Poser(rig)
    for frame in range(FRAMES):
        bpy.context.scene.frame_set(frame + 1)
        plan.pose(poser, tau * frame / FRAMES)
    rig.animation_data.action.name = name + " idle"
    return rig
