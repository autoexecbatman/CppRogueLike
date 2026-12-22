"""The weapons the fighter holds, modelled around the hand that grips them.

Usage, inside Blender:

    hammer = build_weapon("hammer", bpy.data.objects["Long sword"], group)
    hammer.hide_render = True    # shown again for its own bank

The hand is at the origin, the weapon runs along +Z and its edge leads
along +X. Lengths are metres.
"""

from collections.abc import Callable

import bpy
from mathutils import Vector

from meshes import MeshBuilder


def upright(height: float) -> Vector:
    """Return the point at height on the weapon's axis.

    Example:
        upright(0.5)    # Vector((0, 0, 0.5))

    """
    return Vector((0, 0, height))


def shaft(
    builder: MeshBuilder,
    bottom: float,
    top: float,
    radius: float,
    surface: str,
) -> None:
    """Add a straight length of the weapon, in a material by name.

    Example:
        shaft(builder, -0.2, 0.5, 0.02, "Oiled oak")

    """
    builder.rod(
        upright(bottom), upright(top), radius, bpy.data.materials[surface]
    )


def blade(
    builder: MeshBuilder,
    sections: list[tuple[float, float, float]],
) -> None:
    """Add a diamond-section blade from (height, half width, half depth).

    Example:
        blade(builder, [(0.05, 0.02, 0.005), (0.3, 0.001, 0.001)])

    """
    builder.loft(
        [
            [
                Vector((width, 0, height)),
                Vector((0, depth, height)),
                Vector((-width, 0, height)),
                Vector((0, -depth, height)),
            ]
            for height, width, depth in sections
        ],
        bpy.data.materials["Tempered steel"],
    )


def crossguard(builder: MeshBuilder, height: float, reach: float) -> None:
    """Add a bar across the hilt, reach metres to each side.

    Example:
        crossguard(builder, 0.062, 0.062)    # 12.4 cm wide

    """
    builder.rod(
        Vector((-reach, 0, height)),
        Vector((reach, 0, height)),
        0.013,
        bpy.data.materials["Forged iron"],
    )


def dagger(builder: MeshBuilder) -> None:
    """Model a dagger with a 25 cm blade.

    Example:
        dagger(builder)    # its point is 0.32 m above the hand

    """
    shaft(builder, -0.055, 0.055, 0.015, "Oxblood leather")
    shaft(builder, -0.08, -0.055, 0.023, "Old brass")
    crossguard(builder, 0.062, 0.062)
    blade(
        builder,
        [(0.07, 0.023, 0.007), (0.24, 0.018, 0.006), (0.32, 0.001, 0.001)],
    )


def short_sword(builder: MeshBuilder) -> None:
    """Model a short sword with a half-metre blade.

    Example:
        short_sword(builder)    # its point is 0.6 m above the hand

    """
    shaft(builder, -0.065, 0.065, 0.015, "Oxblood leather")
    shaft(builder, -0.1, -0.065, 0.027, "Old brass")
    crossguard(builder, 0.075, 0.09)
    blade(
        builder,
        [(0.085, 0.031, 0.008), (0.5, 0.026, 0.006), (0.6, 0.001, 0.001)],
    )


def hammer(builder: MeshBuilder) -> None:
    """Model a war hammer: a square striking face and a back spike.

    Example:
        hammer(builder)    # its top is 0.58 m above the hand

    """
    shaft(builder, -0.2, 0.55, 0.021, "Oiled oak")
    shaft(builder, -0.2, -0.16, 0.031, "Old brass")
    shaft(builder, -0.12, 0.11, 0.025, "Oxblood leather")
    shaft(builder, 0.4, 0.58, 0.033, "Forged iron")
    steel = bpy.data.materials["Tempered steel"]
    # The head runs along the swing, face first.
    head = [
        (-0.19, 0.003, 0.43),
        (-0.07, 0.036, 0.5),
        (0.07, 0.036, 0.5),
        (0.085, 0.056, 0.5),
        (0.15, 0.056, 0.5),
    ]
    builder.loft(
        [
            [
                Vector((x, y * half, height + z * half))
                for y, z in ((-1, -1), (1, -1), (1, 1), (-1, 1))
            ]
            for x, half, height in head
        ],
        steel,
    )


def staff(builder: MeshBuilder) -> None:
    """Model a quarterstaff, shod with iron at both ends.

    Example:
        staff(builder)    # its top is 0.97 m above the hand

    """
    shaft(builder, -0.72, 0.94, 0.019, "Oiled oak")
    shaft(builder, -0.11, 0.11, 0.023, "Oxblood leather")
    shaft(builder, 0.31, 0.53, 0.023, "Oxblood leather")
    for bottom in (-0.75, 0.88):
        shaft(builder, bottom, bottom + 0.09, 0.025, "Forged iron")


def great_sword(builder: MeshBuilder) -> None:
    """Model a two-handed sword: a long grip and a broad blade.

    Example:
        great_sword(builder)    # its point is 1.14 m above the hand

    """
    shaft(builder, -0.33, 0.07, 0.017, "Oxblood leather")
    shaft(builder, -0.38, -0.33, 0.034, "Forged iron")
    crossguard(builder, 0.08, 0.17)
    blade(
        builder,
        [
            (0.09, 0.027, 0.01),
            (0.2, 0.027, 0.01),
            (0.22, 0.044, 0.01),
            (1.0, 0.033, 0.007),
            (1.14, 0.001, 0.001),
        ],
    )


def great_axe(builder: MeshBuilder) -> None:
    """Model a long-hafted axe with a blade on each side.

    Example:
        great_axe(builder)    # its top is 0.9 m above the hand

    """
    shaft(builder, -0.4, 0.86, 0.022, "Oiled oak")
    shaft(builder, -0.4, -0.35, 0.031, "Old brass")
    shaft(builder, 0.52, 0.8, 0.034, "Forged iron")
    for side in (-1, 1):
        for outline, thickness, surface in (
            (
                [
                    (0.0, 0.6),
                    (0.12, 0.52),
                    (0.2, 0.45),
                    (0.23, 0.66),
                    (0.2, 0.87),
                    (0.12, 0.8),
                    (0.0, 0.72),
                ],
                0.05,
                "Tempered steel",
            ),
            (
                [
                    (0.2, 0.45),
                    (0.23, 0.42),
                    (0.275, 0.66),
                    (0.23, 0.9),
                    (0.2, 0.87),
                    (0.23, 0.66),
                ],
                0.03,
                "Honed bevel",
            ),
        ):
            builder.slab(
                [(side * x, z) for x, z in outline],
                thickness,
                bpy.data.materials[surface],
            )


MODELS: dict[str, Callable[[MeshBuilder], None]] = {
    "dagger": dagger,
    "short_sword": short_sword,
    "hammer": hammer,
    "staff": staff,
    "great_sword": great_sword,
    "great_axe": great_axe,
}


def build_weapon(
    kind: str,
    socket: bpy.types.Object,
    collection: bpy.types.Collection,
) -> bpy.types.Object:
    """Model one weapon of MODELS and put it in the hand at socket.

    Example:
        build_weapon("staff", socket, group).parent == socket    # True
        build_weapon("spoon", socket, group)    # raises KeyError

    """
    builder = MeshBuilder(kind)
    MODELS[kind](builder)
    made = builder.build(collection)
    made.parent = socket
    return made
