"""Model the one-handed axe and mace in a hand's socket.

Usage, inside Blender on Armed-Fighter.blend:

    parts = build_hafted("axe", bpy.data.objects["Long sword"], group)
    for part in parts:
        part.hide_render = True    # shown again for its own bank

The hand is at the origin, the haft runs along +Z and the edge leads
along +X. Lengths are metres.
"""

from dataclasses import dataclass
from math import pi

import bmesh
import bpy
from mathutils import Vector

BRASS = "Old brass"
IRON = "Forged iron"
STEEL = "Tempered steel"
BEVEL = "Honed bevel"
OAK = "Oiled oak"
SHAFT_BEVEL = 0.002
PLATE_BEVEL = 0.004
FLANGES = 7
# Outlines as x, z pairs.
FLANGE = (
    (0.03, 0.36),
    (0.087, 0.39),
    (0.118, 0.50),
    (0.096, 0.56),
    (0.03, 0.58),
)
AXE_HEAD = (
    (-0.10, 0.46),
    (-0.10, 0.55),
    (0.03, 0.55),
    (0.16, 0.59),
    (0.19, 0.49),
    (0.18, 0.38),
    (0.14, 0.30),
    (0.09, 0.28),
    (0.105, 0.38),
    (0.06, 0.44),
)
AXE_EDGE = (
    (0.16, 0.59),
    (0.21, 0.61),
    (0.24, 0.49),
    (0.23, 0.39),
    (0.18, 0.29),
    (0.09, 0.28),
    (0.14, 0.30),
    (0.18, 0.38),
    (0.19, 0.49),
)
# The haft's lengths as bottom, top and radius: butt, wrap and collar.
FITTINGS = (
    (-0.20, -0.16, 0.033, BRASS),
    (-0.13, 0.11, 0.024, IRON),
    (0.10, 0.13, 0.028, BRASS),
)


@dataclass(frozen=True)
class Assembly:
    """Collects a weapon's parts as they are put in the hand."""

    socket: bpy.types.Object
    collection: bpy.types.Collection
    parts: list[bpy.types.Object]

    def mount(
        self, part: bpy.types.Object, surface: str, bevel: float
    ) -> None:
        """Give part its material and worn corners, and put it in the hand.

        Example:
            assembly.mount(part, "Old brass", 0.002)
            # part.parent is now the socket

        """
        part.parent = self.socket
        part.users_collection[0].objects.unlink(part)
        self.collection.objects.link(part)
        part.data.materials.append(bpy.data.materials[surface])
        corners = part.modifiers.new("Worn corners", "BEVEL")
        corners.width = bevel
        corners.segments = 2
        self.parts.append(part)

    def shaft(
        self, bottom: float, top: float, radius: float, surface: str
    ) -> None:
        """Add a straight length of haft.

        Example:
            assembly.shaft(-0.19, 0.56, 0.023, "Oiled oak")

        """
        bpy.ops.mesh.primitive_cylinder_add(
            vertices=16,
            radius=radius,
            depth=top - bottom,
            location=(0, 0, (bottom + top) / 2),
        )
        self.mount(bpy.context.object, surface, SHAFT_BEVEL)

    def plate(
        self,
        outline: tuple[tuple[float, float], ...],
        thickness: float,
        surface: str,
    ) -> bpy.types.Object:
        """Add a forged plate across the haft and return it.

        Example:
            assembly.plate(FLANGE, 0.028, "Tempered steel")

        """
        corners = len(outline)
        mesh = bpy.data.meshes.new(surface)
        mesh.from_pydata(
            [
                Vector((x, y, z))
                for y in (-thickness / 2, thickness / 2)
                for x, z in outline
            ],
            [],
            [
                *(
                    (
                        corner,
                        (corner + 1) % corners,
                        (corner + 1) % corners + corners,
                        corner + corners,
                    )
                    for corner in range(corners)
                ),
                list(range(corners)),
                list(range(corners, 2 * corners)),
            ],
        )
        editable = bmesh.new()
        editable.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(editable, faces=list(editable.faces))
        editable.to_mesh(mesh)
        editable.free()
        made = bpy.data.objects.new(surface, mesh)
        bpy.context.scene.collection.objects.link(made)
        self.mount(made, surface, PLATE_BEVEL)
        return made


def build_hafted(
    kind: str,
    socket: bpy.types.Object,
    collection: bpy.types.Collection,
) -> list[bpy.types.Object]:
    """Model an "axe" or a "mace" and return its parts.

    Example:
        len(build_hafted("axe", socket, group))    # 8
        build_hafted("spoon", socket, group)       # raises ValueError

    """
    if kind not in ("axe", "mace"):
        raise ValueError(f"no hafted weapon is called {kind}")
    assembly = Assembly(socket, collection, [])
    assembly.shaft(-0.19, 0.56, 0.023, IRON if kind == "mace" else OAK)
    for fitting in FITTINGS:
        assembly.shaft(*fitting)
    if kind == "mace":
        assembly.shaft(0.34, 0.58, 0.048, BRASS)
        assembly.shaft(0.58, 0.62, 0.032, STEEL)
        for number in range(FLANGES):
            flange = assembly.plate(
                FLANGE, 0.028, BEVEL if number % 2 else STEEL
            )
            flange.rotation_euler.z = number * 2 * pi / FLANGES
    else:
        assembly.shaft(0.39, 0.58, 0.036, IRON)
        assembly.shaft(0.36, 0.39, 0.031, BRASS)
        assembly.plate(AXE_HEAD, 0.057, STEEL)
        assembly.plate(AXE_EDGE, 0.042, BEVEL)
    return assembly.parts
