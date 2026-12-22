"""Build one coloured mesh out of pipes, blades and blocks.

Usage, inside Blender:

    builder = MeshBuilder("Staff")
    builder.rod(Vector((0, 0, -0.7)), Vector((0, 0, 0.9)), 0.017, oak)
    staff = builder.build(collection)    # the finished object
    builder.vertices                     # its corners, 20 for one rod

Every length is in metres. `material` makes the flat colours to pass in.
"""

from collections.abc import Sequence
from itertools import pairwise
from math import cos, pi, sin

import bpy
from mathutils import Vector

ROD_SIDES = 10


def material(
    name: str,
    colour: tuple[float, float, float],
    metallic: float,
    roughness: float,
) -> bpy.types.Material:
    """Make a plain painted or metal surface.

    Example:
        material("Yew", (0.25, 0.09, 0.02), 0.0, 0.49).name    # "Yew"

    """
    made = bpy.data.materials.new(name)
    shader = made.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = (*colour, 1)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    return made


class MeshBuilder:
    """Collects shapes, then turns them into one object."""

    def __init__(self, name: str) -> None:
        """Start an empty mesh called name.

        Example:
            MeshBuilder("Staff").vertices    # []

        """
        self.name = name
        self.vertices: list[Vector] = []
        self.faces: list[list[int]] = []
        self.face_materials: list[int] = []
        self.materials: list[bpy.types.Material] = []

    def loft(
        self,
        rings: Sequence[Sequence[Vector]],
        surface: bpy.types.Material,
    ) -> None:
        """Join rings of equal length into a closed solid.

        Example:
            builder.loft([square_low, square_high], steel)
            # 8 corners and 6 faces

        """
        sides = len(rings[0])
        assert all(len(ring) == sides for ring in rings), self.name
        if surface not in self.materials:
            self.materials.append(surface)
        first = len(self.vertices)
        faces = [list(reversed(range(first, first + sides)))]
        starts = range(first, first + sides * len(rings), sides)
        for low, high in pairwise(starts):
            for side in range(sides):
                after = (side + 1) % sides
                faces.append(
                    [low + side, low + after, high + after, high + side]
                )
        faces.append(list(range(starts[-1], starts[-1] + sides)))
        for ring in rings:
            self.vertices.extend(ring)
        self.faces.extend(faces)
        index = self.materials.index(surface)
        self.face_materials.extend([index] * len(faces))

    def pipe(
        self,
        points: Sequence[Vector],
        radii: Sequence[float],
        surface: bpy.types.Material,
        sides: int,
    ) -> None:
        """Sweep a circle along points, one radius for each point.

        Example:
            builder.pipe([low, middle, high], [0.02, 0.03, 0.01], oak, 10)
            # 30 corners

        """
        assert len(points) == len(radii), self.name
        rings = []
        across = Vector()
        for index, (point, radius) in enumerate(
            zip(points, radii, strict=True)
        ):
            ahead = points[min(len(points) - 1, index + 1)]
            axis = (ahead - points[max(0, index - 1)]).normalized()
            # Carry one direction along the path so the pipe never twists.
            if index == 0:
                across = axis.orthogonal().normalized()
            other = axis.cross(across).normalized()
            across = other.cross(axis)
            rings.append(
                [
                    point
                    + radius
                    * (
                        cos(side * 2 * pi / sides) * across
                        + sin(side * 2 * pi / sides) * other
                    )
                    for side in range(sides)
                ]
            )
        self.loft(rings, surface)

    def rod(
        self,
        start: Vector,
        end: Vector,
        radius: float,
        surface: bpy.types.Material,
    ) -> None:
        """Add a straight pipe of one radius.

        Example:
            builder.rod(Vector((0, 0, 0)), Vector((0, 0, 1)), 0.02, oak)

        """
        self.pipe([start, end], [radius, radius], surface, ROD_SIDES)

    def slab(
        self,
        outline: Sequence[tuple[float, float]],
        thickness: float,
        surface: bpy.types.Material,
    ) -> None:
        """Cut a flat plate from an x, z outline, centred on y = 0.

        Example:
            builder.slab([(0, 0), (0.1, 0), (0.1, 0.2)], 0.03, steel)

        """
        self.loft(
            [
                [Vector((x, y, z)) for x, z in outline]
                for y in (-thickness / 2, thickness / 2)
            ],
            surface,
        )

    def build(self, collection: bpy.types.Collection) -> bpy.types.Object:
        """Make the object and link it into collection.

        Example:
            builder.build(group).name    # "Staff"

        """
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.vertices, [], self.faces)
        for surface in self.materials:
            mesh.materials.append(surface)
        for face, index in zip(
            mesh.polygons, self.face_materials, strict=True
        ):
            face.material_index = index
            face.use_smooth = len(face.vertices) == 4
        made = bpy.data.objects.new(self.name, mesh)
        collection.objects.link(made)
        return made
