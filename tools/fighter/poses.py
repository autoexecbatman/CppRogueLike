"""Pose the fighter's arms by where the palms go.

Usage, inside Blender on Armed-Fighter.blend:

    poser = ArmPoser(bpy.data.objects["Recruit"])
    poser.turn("Spine", rotation("Z", -0.3))
    palm = poser.reach(RIGHT, goal, elbow, forward, upward)
    palm - goal    # zero, unless the goal is past the arm's reach

The figure faces -Y with its right hand at -X. Lengths are metres and
angles are radians. Every call keys the rig's action at the current frame.
"""

from math import sqrt

import bpy
from mathutils import Matrix, Vector

RIGHT = -1
LEFT = 1
SIDE_NAMES = {RIGHT: ".R", LEFT: ".L"}
UPRIGHT = Vector((0, 0, 1))
# The walk's frame that he stands on, feet together.
STANDING_FRAME = 7
# Every strike, shot and cast has this many poses.
ACTION_FRAMES = 6
# The palm's centre from the wrist, along the forearm and out of the palm.
PALM_ALONG = 0.094
PALM_OUT = 0.038
# The slant of the fingers across the palm, as a cosine and a sine.
GRIP_COSINE = 0.894427
GRIP_SINE = 0.447214
# The rest pose's wrists, one for each side.
WRISTS = {
    LEFT: (0.470, -0.068, 0.948),
    RIGHT: (-0.470, -0.074, 0.950),
}
# How far short of straight, or of folded shut, an arm must stop.
REACH_MARGIN = 0.001


def rotation(axis: str | Vector, angle: float) -> Matrix:
    """Return the 3 by 3 turn of angle about axis.

    Example:
        rotation("Z", pi / 2) @ Vector((1, 0, 0))    # Vector((0, 1, 0))

    """
    return Matrix.Rotation(angle, 3, axis)


def rest_palm(side: int) -> tuple[Vector, Vector, Vector, Vector]:
    """Return the resting palm's centre and its three grip directions.

    The directions are along the forearm, across the grip and out of the
    palm, measured from the clenched hand model.

    Example:
        rest_palm(LEFT)[0]    # Vector((0.503, -0.110, 0.897)), rounded

    """
    along = Vector((0.43 * side, -0.43, -0.80)).normalized()
    ahead = Vector((0, 1, 0))
    knuckles = (ahead - ahead.dot(along) * along).normalized()
    outward = side * along.cross(knuckles)
    grip = knuckles * GRIP_COSINE + outward * GRIP_SINE
    normal = outward * GRIP_COSINE - knuckles * GRIP_SINE
    palm = Vector(WRISTS[side]) + along * PALM_ALONG - normal * PALM_OUT
    return palm, along, grip, normal


def rest_turn(bone: bpy.types.PoseBone) -> Matrix:
    """Return how far bone's pose has turned it from its rest direction.

    Example:
        rest_turn(rig.pose.bones["Spine"])
        # the identity while the spine is at rest

    """
    return bone.matrix.to_3x3() @ bone.bone.matrix_local.to_3x3().inverted()


class ArmPoser:
    """Turns bones to world directions and reaches with a palm."""

    def __init__(self, rig: bpy.types.Object) -> None:
        """Pose rig, whose action must be one that may be changed.

        Example:
            ArmPoser(bpy.data.objects["Recruit"])

        """
        self.rig = rig

    def turn(self, name: str, world: Matrix) -> None:
        """Give a bone a turn from rest, whatever its parent is doing.

        Example:
            poser.turn("Head", rotation("Z", 0))    # looks ahead

        """
        bone = self.rig.pose.bones[name]
        basis = bone.bone.matrix_local.to_3x3()
        bone.rotation_quaternion = (
            basis.inverted()
            @ rest_turn(bone.parent).inverted()
            @ world
            @ basis
        ).to_quaternion()
        bone.keyframe_insert(data_path="rotation_quaternion")
        bpy.context.view_layer.update()

    def reach(
        self,
        side: int,
        goal: Vector,
        elbow: Vector,
        forward: Vector,
        upward: Vector,
    ) -> Vector:
        """Put a palm at goal and return where it ended up.

        The elbow bends towards elbow. A held shaft points along upward and
        its edge leads along forward. A goal out of reach stops the palm at
        the end of a straight arm.

        Example:
            poser.reach(RIGHT, Vector((-0.2, -0.4, 1.1)), down, ahead, up)
            # Vector((-0.2, -0.4, 1.1))

        """
        upper, lower, wrist = (
            self.rig.data.bones[part + SIDE_NAMES[side]]
            for part in ("UpperArm", "Forearm", "Hand")
        )
        shoulder = self.rig.pose.bones[upper.name].head.copy()
        palm, along, grip, normal = rest_palm(side)
        across = -upward
        lead = (forward - across * forward.dot(across)).normalized()
        held = Matrix([lead, across, side * lead.cross(across)]).transposed()
        orientation = held @ Matrix([along, grip, normal])
        offset = orientation @ (palm - wrist.head_local)

        # Solve the triangle of shoulder, elbow and wrist.
        span = goal - offset - shoulder
        axis = span.normalized()
        distance = min(
            upper.length + lower.length - REACH_MARGIN,
            max(abs(upper.length - lower.length) + REACH_MARGIN, span.length),
        )
        foot = (upper.length**2 + distance**2 - lower.length**2) / (
            2 * distance
        )
        height = sqrt(max(0, upper.length**2 - foot**2))
        bend = (elbow - axis * elbow.dot(axis)).normalized()
        joint = axis * foot + bend * height

        upper_rest = upper.tail_local - upper.head_local
        lower_rest = lower.tail_local - lower.head_local
        upper_turn = upper_rest.rotation_difference(joint).to_matrix()
        lower_turn = (
            (upper_turn @ lower_rest)
            .rotation_difference(axis * distance - joint)
            .to_matrix()
        ) @ upper_turn
        self.turn(upper.name, upper_turn)
        self.turn(lower.name, lower_turn)
        self.turn(wrist.name, orientation)
        return shoulder + axis * distance + offset
