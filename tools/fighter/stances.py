"""Hold a two-handed weapon while standing, walking and striking.

Usage, inside Blender, with the rig on an action that may be changed:

    poser = ArmPoser(rig)
    scene.frame_set(10)
    carry_two_handed(poser, "staff")           # both palms on the shaft
    strike_two_handed(poser, "staff", 3)       # the fourth strike frame

The weapon hangs from the right hand, so only the palms are placed here.
"""

from dataclasses import dataclass

from mathutils import Vector

from poses import LEFT, RIGHT, ArmPoser, rest_turn, rotation

SHOULDER_HEIGHT = 1.42
SHOULDER_REACH = 0.21
SHOULDER_DEPTH = 0.06
RIGHT_ELBOW = Vector((-1, 0.3, -1))
LEFT_ELBOW = Vector((1, 0.3, -1))
# Further than this from the shaft, the left hand visibly holds nothing.
LARGEST_GAP = 0.04


@dataclass(frozen=True)
class Grip:
    """One pose: the right palm, the weapon's direction and the twist."""

    palm: tuple[float, float, float]
    shaft: tuple[float, float, float]
    twist: float


@dataclass(frozen=True)
class Stance:
    """How a weapon is carried and swung.

    left_along is the left palm's place on the shaft, up from the right.
    """

    left_along: float
    carry: Grip
    strike: tuple[Grip, Grip, Grip, Grip, Grip, Grip]


# The sword and the axe share one swing: over the shoulder, down, across.
OVERHEAD = (
    Grip((-0.12, -0.36, 1.18), (-0.24, -0.35, 0.90), 0.0),
    Grip((-0.24, -0.26, 1.42), (-0.25, 0.45, 0.85), -0.35),
    Grip((-0.10, -0.40, 1.60), (0.0, 0.20, 0.98), -0.2),
    Grip((-0.04, -0.50, 1.26), (0.08, -0.93, 0.35), 0.1),
    Grip((-0.02, -0.42, 1.08), (0.30, -0.80, -0.50), 0.3),
    Grip((-0.08, -0.36, 1.12), (-0.10, -0.70, 0.70), 0.12),
)

STANCES = {
    "great_sword": Stance(-0.2, OVERHEAD[0], OVERHEAD),
    "great_axe": Stance(-0.24, OVERHEAD[0], OVERHEAD),
    "staff": Stance(
        0.42,
        Grip((-0.22, -0.34, 0.96), (0.66, -0.12, 0.72), 0.0),
        (
            Grip((-0.24, -0.28, 1.05), (0.62, -0.25, 0.74), -0.15),
            Grip((-0.30, -0.16, 1.24), (0.50, -0.45, 0.74), -0.35),
            Grip((-0.26, -0.14, 1.28), (0.38, -0.74, 0.55), -0.2),
            Grip((-0.24, -0.06, 1.20), (0.34, -0.93, 0.12), -0.2),
            Grip((-0.20, -0.10, 1.18), (0.50, -0.85, -0.10), -0.05),
            Grip((-0.22, -0.28, 1.0), (0.60, -0.45, 0.55), 0.1),
        ),
    ),
}


def hold(
    poser: ArmPoser, left_along: float, palm: Vector, shaft: Vector
) -> None:
    """Close both hands on a shaft through palm, or refuse a loose grip.

    Example:
        hold(poser, 0.42, palm, shaft)    # the left hand 42 cm higher
        hold(poser, 2.0, palm, shaft)    # ValueError: it cannot reach

    """
    shoulder = Vector((SHOULDER_REACH, SHOULDER_DEPTH, SHOULDER_HEIGHT))
    reached = poser.reach(
        RIGHT,
        palm,
        RIGHT_ELBOW,
        palm - Vector((-shoulder.x, shoulder.y, shoulder.z)),
        shaft,
    )
    left_goal = reached + shaft * left_along
    left = poser.reach(
        LEFT, left_goal, LEFT_ELBOW, left_goal - shoulder, shaft
    )
    gap = (left - left_goal).length
    if gap > LARGEST_GAP:
        raise ValueError(f"the left hand misses the shaft by {gap:.3f} m")


def carry_two_handed(poser: ArmPoser, kind: str) -> None:
    """Hold a weapon of STANCES ready, moving with the body's step.

    Example:
        carry_two_handed(poser, "great_axe")

    """
    stance = STANCES[kind]
    spine = poser.rig.pose.bones["Spine"]
    step = spine.matrix @ spine.bone.matrix_local.inverted()
    hold(
        poser,
        stance.left_along,
        step @ Vector(stance.carry.palm),
        (rest_turn(spine) @ Vector(stance.carry.shaft)).normalized(),
    )


def strike_two_handed(poser: ArmPoser, kind: str, frame: int) -> None:
    """Pose one of the six strike frames of a weapon of STANCES.

    Example:
        strike_two_handed(poser, "great_sword", 2)    # the blade overhead

    """
    stance = STANCES[kind]
    grip = stance.strike[frame]
    poser.turn("Spine", rotation("Z", grip.twist))
    poser.turn("Head", rotation("Z", 0))
    hold(
        poser,
        stance.left_along,
        Vector(grip.palm),
        Vector(grip.shaft).normalized(),
    )
