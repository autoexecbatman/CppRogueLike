"""Fit a suit of plate mail to the fighter and save it as a new file.

Usage:

    blender -b Armed-Fighter.blend -P tools/fighter/fit_plate.py

This writes Plate-Fighter.blend beside the file it was given, for
export_human.py to render. It flattens the padded coat under the metal,
hangs every plate on one bone, and stops with ValueError when a plate
would cut into the sword or the shield in any frame of the walk or cut.

The suit is modelled in millimetres. A ring is (x, y, z, half width, half
depth, drop, ridge): drop lowers its front and ridge creases it.
"""

import math
from collections.abc import Sequence
from dataclasses import dataclass
from itertools import pairwise
from math import cos, pi, sin, sqrt
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

Point = Sequence[float]

RING_CORNERS = 64
STUD_LATITUDES = (-1.46, -0.78, 0, 0.78, 1.46)
STUD_SIDES = 10
TUBE_SIDES = 8
METRES = 0.001
# The coat's middle, front to back, in metres.
BODY_CENTRE = 0.025
LEG_CENTRE = 0.174

CUIRASS = (
    (0, 24, 1520, 145, 139, 45, 2),
    (0, 30, 1485, 196, 175, 40, 4),
    (0, 29, 1430, 214, 181, 12, 8),
    (0, 21, 1350, 236, 197, 0, 10),
    (0, 7, 1280, 224, 202, 0, 11),
    (0, 4, 1200, 206, 198, 0, 10),
    (0, 3, 1135, 196, 190, 0, 6),
    (0, 3, 1080, 186, 180, 0, 3),
)
GORGET = (
    (0, 27, 1530, 116, 116, 26, 0),
    (0, 27, 1508, 133, 128, 38, 0),
    (0, 27, 1485, 169, 146, 40, 0),
)
BELT = ((0, 2, 1110, 201, 200, 0, 0), (0, 2, 1056, 205, 201, 0, 0))
BUCKLE = (
    (-33, -204, 1110),
    (33, -204, 1110),
    (36, -204, 1105),
    (36, -204, 1060),
    (33, -204, 1055),
    (-33, -204, 1055),
    (-36, -204, 1060),
    (-36, -204, 1105),
)
MAIL_SLEEVE = (
    (284, 55, 1375, 104, 131, 0, 0),
    (320, 53, 1280, 95, 114, 0, 0),
    (356, 42, 1155, 92, 101, 0, 0),
)
PAULDRON = (
    (200, 52, 1551, 40, 58, 0, 0),
    (209, 52, 1538, 82, 103, 0, 0),
    (223, 52, 1514, 106, 135, 0, 0),
    (246, 52, 1470, 122, 152, 0, 0),
    (257, 52, 1414, 121, 160, 51, 0),
)
SLEEVE_STRAP = (
    (328, 48, 1278, 100, 118, 0, 0),
    (339, 45, 1250, 101, 119, 0, 0),
)
COUTER = (
    (342, 38, 1230, 99, 114, 0, 0),
    (360, 38, 1178, 106, 118, 10, 0),
    (376, 34, 1133, 102, 111, 0, 0),
)
WRIST_MAIL = ((375, 29, 1160, 89, 94, 0, 0), (406, 0, 1066, 87, 90, 0, 0))
VAMBRACE = (
    (393, 17, 1127, 102, 105, 0, 0),
    (411, -2, 1083, 90, 94, 0, 0),
    (443, -37, 1001, 65, 70, 0, 0),
    (463, -56, 963, 56, 60, 0, 0),
)
LEATHER_TIE = (
    (426, -16, 1057, 84, 88, 0, 0),
    (435, -26, 1035, 79, 82, 0, 0),
)
CUISSES = (
    (155, 20, 654, 123, 145, 0, 0),
    (165, 19, 571, 119, 150, 0, 0),
    (179, 24, 489, 106, 122, 0, 0),
)
THIGH_TIE = ((161, 18, 607, 127, 153, 0, 0), (164, 18, 584, 126, 154, 0, 0))
POLEYN = (
    (174, 19, 549, 113, 129, 0, 0),
    (179, 19, 499, 124, 158, 0, 0),
    (184, 26, 453, 121, 145, 0, 0),
    (187, 34, 430, 113, 128, 29, 0),
)
LOWER_LAME = (
    (188, 33, 448, 112, 128, 0, 0),
    (191, 38, 396, 115, 122, 16, 0),
)


def metal_finish(
    name: str,
    colour: tuple[float, float, float],
    metallic: float,
    roughness: float,
) -> bpy.types.Material:
    """Make a mottled surface, scratched and worn when it is metal.

    Example:
        metal_finish("Dark mail", (0.063, 0.055, 0.049), 0.56, 0.6)

    """
    made = bpy.data.materials.new(name)
    tree = made.node_tree
    shader = tree.nodes.get("Principled BSDF")
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    mottle = tree.nodes.new("ShaderNodeTexNoise")
    mottle.inputs["Scale"].default_value = 9
    mottle.inputs["Detail"].default_value = 5
    ramp = tree.nodes.new("ShaderNodeValToRGB")
    for stop, shade in zip(
        ramp.color_ramp.elements, (0.59, 1.31), strict=True
    ):
        stop.color = (*(part * shade for part in colour), 1)
    tree.links.new(mottle.outputs["Fac"], ramp.inputs[0])
    tree.links.new(ramp.outputs[0], shader.inputs["Base Color"])
    if metallic <= 0.5:
        return made

    grain = tree.nodes.new("ShaderNodeTexNoise")
    grain.inputs["Scale"].default_value = 72
    grain.inputs["Detail"].default_value = 3
    bump = tree.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.22
    bump.inputs["Distance"].default_value = 0.0009
    tree.links.new(grain.outputs["Fac"], bump.inputs["Height"])
    tree.links.new(bump.outputs["Normal"], shader.inputs["Normal"])
    wear = tree.nodes.new("ShaderNodeValToRGB")
    for stop, shift in zip(
        wear.color_ramp.elements, (-0.13, 0.16), strict=True
    ):
        level = roughness + shift
        stop.color = (level, level, level, 1)
    tree.links.new(mottle.outputs["Fac"], wear.inputs[0])
    tree.links.new(wear.outputs[0], shader.inputs["Roughness"])
    return made


def ring(shape: Point) -> list[Point]:
    """Return a ring's corners, from its front round to its left.

    Example:
        ring((0, 0, 100, 50, 40, 10, 0))[0]    # (0.0, -40.0, 90.0)

    """
    x, y, z, width, depth, drop, ridge = shape
    corners: list[Point] = []
    for corner in range(RING_CORNERS):
        angle = corner * 2 * pi / RING_CORNERS
        front = max(0, cos(angle))
        crease = ridge * max(0, 1 - abs(sin(angle)) * 6) * front
        corners.append(
            (
                x + width * sin(angle),
                y - depth * cos(angle) - crease,
                z - drop * front**3,
            )
        )
    return corners


def chest_front(x: float, z: float) -> float:
    """Return how far forward the cuirass stands at x and z.

    Example:
        chest_front(0, 1350)    # -186.0, the ridge at the breast

    """
    upper, lower = next(
        (
            (above, below)
            for above, below in pairwise(CUIRASS)
            if z >= below[2]
        ),
        (CUIRASS[-2], CUIRASS[-1]),
    )
    share = (z - upper[2]) / (lower[2] - upper[2])
    _, y, _, width, depth, _, ridge = (
        above + share * (below - above)
        for above, below in zip(upper, lower, strict=True)
    )
    curve = sqrt(max(0, 1 - (x / width) ** 2))
    return y - depth * curve - ridge * max(0, 1 - abs(x / width) * 6)


@dataclass(frozen=True)
class Surfaces:
    """The suit's materials."""

    steel: bpy.types.Material
    edge: bpy.types.Material
    mail: bpy.types.Material
    strap: bpy.types.Material
    brass: bpy.types.Material


class Armourer:
    """Builds plates and hangs each on the bone it was made for."""

    def __init__(
        self,
        rig: bpy.types.Object,
        parts: bpy.types.Collection,
        surfaces: Surfaces,
    ) -> None:
        """Work on rig, putting every part into parts.

        Example:
            Armourer(rig, parts, surfaces).bone    # "", set before use

        """
        self.rig = rig
        self.parts = parts
        self.surfaces = surfaces
        self.bone = ""

    def loft(
        self,
        name: str,
        rows: Sequence[Sequence[Point]],
        surface: bpy.types.Material,
        is_capped: bool,
    ) -> None:
        """Join rows of corners into one part that follows self.bone.

        is_capped closes both ends, which a loop of rows does not need.

        Example:
            armourer.loft("Belt", [ring(low), ring(high)], strap, True)

        """
        sides = len(rows[0])
        faces: list[Sequence[int]] = [
            (
                row * sides + side,
                row * sides + (side + 1) % sides,
                (row + 1) * sides + (side + 1) % sides,
                (row + 1) * sides + side,
            )
            for row in range(len(rows) - 1)
            for side in range(sides)
        ]
        if is_capped:
            last = sides * (len(rows) - 1)
            faces.extend([list(range(sides)), list(range(last, last + sides))])
        points = [point for row in rows for point in row]
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(
            [tuple(value * METRES for value in point) for point in points],
            [],
            faces,
        )
        editable = bmesh.new()
        editable.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(editable, faces=list(editable.faces))
        editable.to_mesh(mesh)
        editable.free()
        for face in mesh.polygons:
            face.use_smooth = len(face.vertices) <= 4
        made = bpy.data.objects.new(name, mesh)
        self.parts.objects.link(made)
        made.data.materials.append(surface)
        made.parent = self.rig
        made.vertex_groups.new(name=self.bone).add(
            list(range(len(points))), 1, "REPLACE"
        )
        made.modifiers.new("Articulation", "ARMATURE").object = self.rig

    def stud(self, centre: Point, radius: float) -> None:
        """Add a round brass rivet.

        Example:
            armourer.stud((0, -205, 1080), 5)    # 10 mm across

        """
        x, y, z = centre
        rows = []
        for latitude in STUD_LATITUDES:
            reach = radius * cos(latitude)
            angles = [side * 2 * pi / STUD_SIDES for side in range(STUD_SIDES)]
            rows.append(
                [
                    (
                        x + reach * cos(angle),
                        y + reach * sin(angle),
                        z + radius * sin(latitude),
                    )
                    for angle in angles
                ]
            )
        self.loft("Rivet", rows, self.surfaces.brass, True)

    def rolled_edge(
        self,
        path: Sequence[Point],
        radius: float,
        surface: bpy.types.Material,
    ) -> None:
        """Run a round bead along a closed path.

        Example:
            armourer.rolled_edge(BUCKLE, 6, surfaces.brass)

        """
        rows = []
        for index, point in enumerate(path):
            after = Vector(path[(index + 1) % len(path)])
            along = after - Vector(path[index - 1])
            along.normalize()
            across = along.cross(Vector((0, 0, 1))).normalized()
            other = along.cross(across)
            rows.append(
                [
                    Vector(point)
                    + radius
                    * (
                        cos(side * 2 * pi / TUBE_SIDES) * across
                        + sin(side * 2 * pi / TUBE_SIDES) * other
                    )
                    for side in range(TUBE_SIDES)
                ]
            )
        self.loft("Rolled edge", rows + rows[:1], surface, False)

    def shell(
        self,
        name: str,
        rings: Sequence[Point],
        surface: bpy.types.Material,
        rim: float,
    ) -> list[list[Point]]:
        """Add a plate of stacked rings and return their corners.

        rim is the radius of the bead round its last ring; 0 leaves it out.

        Example:
            len(armourer.shell("Belt", BELT, strap, 2))    # 2 rows

        """
        rows = [ring(shape) for shape in rings]
        self.loft(name, rows, surface, True)
        if rim:
            self.rolled_edge(rows[-1], rim, self.surfaces.edge)
        return rows


def ease(low: float, high: float, value: float) -> float:
    """Rise smoothly from 0 at low to 1 at high.

    Example:
        ease(0, 2, 1)    # 0.5
        ease(0, 2, 5)    # 1

    """
    share = max(0, min(1, (value - low) / (high - low)))
    return share * share * (3 - 2 * share)


def flatten_coat(hero: bpy.types.Object) -> None:
    """Press the padding flat where metal covers it.

    The skirt, boots, neck and hands show, so they keep their shape.

    Example:
        flatten_coat(bpy.data.objects["Pixal3D"])    # once only

    """
    for vertex in hero.data.vertices:
        x, y, z = vertex.co
        torso = (
            ease(0.943, 1.0, z)
            * (1 - ease(1.464, 1.53, z))
            * (1 - ease(0.21, 0.314, abs(x)))
        )
        leg = ease(0.38, 0.45, z) * (1 - ease(0.553, 0.61, z))
        vertex.co.y = (y - BODY_CENTRE) * (
            1 - 0.29 * torso - 0.39 * leg
        ) + BODY_CENTRE
        vertex.co.x = x * (1 - 0.12 * torso)
        if 0.39 < z < 0.63:
            vertex.co.x -= leg * 0.27 * (x - math.copysign(LEG_CENTRE, x))
    # Both hand shapes sit on the same body, so they follow it too.
    for vertex in hero.data.vertices:
        if abs(vertex.co.x) < 0.345 or vertex.co.z < 0.68:
            for key in hero.data.shape_keys.key_blocks:
                key.data[vertex.index].co = vertex.co


def fit_torso(armourer: Armourer) -> None:
    """Add the cuirass, gorget and the baldric across them.

    Example:
        fit_torso(armourer)    # leaves armourer.bone on "Spine"

    """
    surfaces = armourer.surfaces
    armourer.bone = "Spine"
    chest = armourer.shell("Ridged cuirass", CUIRASS, surfaces.steel, 3)
    armourer.rolled_edge(chest[0], 5, surfaces.edge)
    for across in (-142, -90, -48, 48, 90, 142):
        front = 3 - 192 * sqrt(1 - (across / 196) ** 2)
        armourer.stud((across, front, 1134), 4.6)
    armourer.shell("Gorget", GORGET, surfaces.steel, 5)

    rows = []
    for step in range(53):
        share = step / 52
        x = -164 + 329 * share
        z = 1110 + share * 351
        rows.append(
            [
                (x + side, chest_front(x + side, z) + lift, z)
                for side, lift in ((-17, 2), (-17, -9), (17, -9), (17, 2))
            ]
        )
        if step in (8, 31, 34, 46):
            armourer.stud((x, chest_front(x, z) - 10, z), 5)
    armourer.loft("Baldric", rows, surfaces.strap, True)


def fit_hips(armourer: Armourer) -> None:
    """Add the three fauld lames and the buckled belt.

    Example:
        fit_hips(armourer)    # leaves armourer.bone on "Hips"

    """
    surfaces = armourer.surfaces
    armourer.bone = "Hips"
    for lame in range(3):
        z = 1070 - 34 * lame
        armourer.shell(
            "Fauld",
            (
                (0, 3, z, 196 + lame * 10, 182 + lame * 5, 6, 0),
                (0, 3, z - 45, 215 + lame * 10, 198 + lame * 6, 10, 0),
            ),
            surfaces.steel,
            3,
        )
    armourer.shell("Belt", BELT, surfaces.strap, 2)
    armourer.rolled_edge(BUCKLE, 6, surfaces.brass)
    for angle in (-0.78, -0.52, 0.52, 0.78):
        armourer.stud((205 * sin(angle), 2 - 202 * cos(angle), 1081), 5)


def on_side(side: int, rings: Sequence[Point]) -> list[Point]:
    """Move rings modelled for the left limb to a side, 1 or -1.

    Example:
        on_side(-1, [(155, 20, 654)])    # [(-155, 20, 654)]

    """
    return [(side * x, *rest) for x, *rest in rings]


def fit_upper_arm(armourer: Armourer, side: int) -> None:
    """Add the mail sleeve, shoulder lames, pauldron and elbow cop.

    Example:
        armourer.bone = "UpperArm.R"
        fit_upper_arm(armourer, -1)

    """
    surfaces = armourer.surfaces
    armourer.shell("Mail sleeve", on_side(side, MAIL_SLEEVE), surfaces.mail, 0)
    for lame in (2, 1, 0):
        x = 272 + lame * 19
        z = 1445 - lame * 42
        rings = (
            (x, 56, z, 96 - lame * 4, 145 - lame * 7, 0, 0),
            (x + 21, 55, z - 71, 104 - lame * 5, 155 - lame * 8, 8, 0),
        )
        armourer.shell(
            "Shoulder lame", on_side(side, rings), surfaces.steel, 4
        )
    cap = armourer.shell(
        "Pauldron", on_side(side, PAULDRON), surfaces.steel, 5
    )
    for corner in (-5, 0, 5, 11, 20, 30):
        armourer.stud(cap[-1][corner], 5.8)
    for corner in (-6, 0, 6, 11):
        angle = corner * 2 * pi / RING_CORNERS
        armourer.stud(
            (
                side * 254 + 124 * sin(angle),
                52 - 163 * cos(angle),
                1431 - 51 * cos(angle) ** 3,
            ),
            6.3,
        )
    armourer.shell(
        "Sleeve strap", on_side(side, SLEEVE_STRAP), surfaces.strap, 2
    )
    armourer.stud((335 * side, -75, 1264), 5)
    armourer.shell("Couter", on_side(side, COUTER), surfaces.steel, 4)


def fit_forearm(armourer: Armourer, side: int) -> None:
    """Add the wrist mail and the tied vambrace.

    Example:
        armourer.bone = "Forearm.L"
        fit_forearm(armourer, 1)

    """
    surfaces = armourer.surfaces
    armourer.shell("Wrist mail", on_side(side, WRIST_MAIL), surfaces.mail, 0)
    arm = armourer.shell(
        "Vambrace", on_side(side, VAMBRACE), surfaces.steel, 4
    )
    armourer.rolled_edge(arm[0], 4, surfaces.edge)
    for end in (arm[-1], arm[0]):
        for corner in (-6, 6):
            armourer.stud(end[corner], 5)
    armourer.shell(
        "Leather tie", on_side(side, LEATHER_TIE), surfaces.strap, 2
    )
    armourer.stud((429 * side, -106, 1046), 5)


def fit_leg(armourer: Armourer, side: int, suffix: str) -> None:
    """Add the thigh plate, knee cop and the lame below it.

    Example:
        fit_leg(armourer, 1, ".L")    # the left thigh and shin

    """
    surfaces = armourer.surfaces
    armourer.bone = "Thigh" + suffix
    armourer.shell("Cuisses", on_side(side, CUISSES), surfaces.steel, 4)
    armourer.shell("Thigh tie", on_side(side, THIGH_TIE), surfaces.strap, 2)
    armourer.stud((side * 166, -136, 596), 5)
    armourer.bone = "Shin" + suffix
    knee = armourer.shell("Poleyn", on_side(side, POLEYN), surfaces.steel, 4)
    armourer.rolled_edge(knee[0], 4, surfaces.edge)
    for corner in (-10, 10):
        armourer.stud(knee[1][corner], 6)
    armourer.shell("Lower lame", on_side(side, LOWER_LAME), surfaces.steel, 3)


def held_parts() -> list[bpy.types.Object]:
    """Return every mesh of the sword and the shield.

    Example:
        len(held_parts())    # 58

    """
    return [
        child
        for name in ("Long sword", "Medium shield")
        for child in bpy.data.objects[name].children
        if child.type == "MESH"
    ]


def check_clearance(
    rig: bpy.types.Object, parts: bpy.types.Collection
) -> None:
    """Raise ValueError when a plate cuts into the sword or shield.

    Example:
        check_clearance(rig, parts)
        # ValueError names the frame and both parts when one cuts in

    """
    scene = bpy.context.scene
    original = rig.animation_data.action
    original_frame = scene.frame_current
    for action in ("Armed walk", "Sword cut"):
        rig.animation_data.action = bpy.data.actions[action]
        for frame in range(scene.frame_start, scene.frame_end + 1):
            scene.frame_set(frame)
            posed_scene = bpy.context.evaluated_depsgraph_get()
            held = []
            for item in held_parts():
                posed = item.evaluated_get(posed_scene)
                tree = BVHTree.FromPolygons(
                    [
                        posed.matrix_world @ vertex.co
                        for vertex in posed.data.vertices
                    ],
                    [list(face.vertices) for face in posed.data.polygons],
                )
                held.append((item.name, tree))
            for part in parts.objects:
                # The rig stands at the origin, so these are world places.
                plate = BVHTree.FromObject(part, posed_scene)
                for name, tree in held:
                    if tree.overlap(plate):
                        raise ValueError(
                            f"{action} frame {frame}: {name} cuts {part.name}"
                        )
    rig.animation_data.action = original
    scene.frame_set(original_frame)


def main() -> None:
    """Fit the suit to the open file and save Plate-Fighter.blend.

    Example:
        main()    # Plate-Fighter.blend appears beside the open file

    """
    scene = bpy.context.scene
    rig = bpy.data.objects["Recruit"]
    parts = bpy.data.collections.new("Plate mail")
    scene.collection.children.link(parts)
    surfaces = Surfaces(
        steel=metal_finish(
            "Smoke tempered plate", (0.085, 0.095, 0.111), 0.64, 0.43
        ),
        edge=metal_finish("Burnished edges", (0.26, 0.245, 0.225), 0.62, 0.35),
        mail=metal_finish("Dark mail", (0.063, 0.055, 0.049), 0.56, 0.6),
        strap=metal_finish("Chestnut hide", (0.103, 0.039, 0.022), 0.03, 0.59),
        brass=bpy.data.materials["Old brass"],
    )
    flatten_coat(bpy.data.objects["Pixal3D"])
    armourer = Armourer(rig, parts, surfaces)
    fit_torso(armourer)
    fit_hips(armourer)
    for side, suffix in ((-1, ".R"), (1, ".L")):
        armourer.bone = "UpperArm" + suffix
        fit_upper_arm(armourer, side)
        armourer.bone = "Forearm" + suffix
        fit_forearm(armourer, side)
        fit_leg(armourer, side, suffix)
    check_clearance(rig, parts)

    bpy.context.preferences.filepaths.save_version = 0
    target = Path(bpy.data.filepath).parent / "Plate-Fighter.blend"
    bpy.ops.wm.save_as_mainfile(filepath=str(target), compress=True)


if __name__ == "__main__":
    main()
