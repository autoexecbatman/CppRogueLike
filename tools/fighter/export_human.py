"""Render the 3D fighter into the sprite sheets the game draws.

Usage, from the repository root:

    blender -b Armed-Fighter.blend -P tools/fighter/export_human.py
    blender -b Plate-Fighter.blend -P tools/fighter/export_human.py
    blender -b Armed-Fighter.blend -P tools/fighter/export_human.py -- Cast

The first draws every sheet of the padded coat, the second of plate mail,
and the third only HumanFighterCast.png. An unknown name lists the known
ones and exits. The sheets go to DawnLike/Characters, their strips to
build/human-fighter.

A sheet is made of banks, one for each set of held gear. A bank is eight
rows, one for each facing. src/FighterSheet.cpp holds the same layout:

    sheet      cell  banks
    Swords      128  empty, sword, shield, both; the bow shot in 30, 31
    Cast        128  open hand, with a shield
    Hafted       96  axe, mace, then both with a shield
    SideArms     96  hammer, dagger, then both with a shield
    TwoHanded   128  staff, great sword, great axe, then the crossbow
                     shot in columns 0 to 5 and the sling's in 6 to 11
    OffHand      96  sword, axe, mace, dagger: the left hand's weapon
                     alone, cut out where the body hides it

The Swords sheet is saved without its suffix, as HumanFighter.png. Except
in Cast, the columns are standing, eight walking and six striking poses.
Every sheet but OffHand repeats them with a bow on the back.
"""

import sys
from collections.abc import Callable, Iterator, Sequence
from math import cos, pi
from pathlib import Path
from typing import Any

import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[2]
# Blender does not look beside a script for its modules.
sys.path.insert(0, str(Path(__file__).resolve().parent))
from archery import ArcheryKit, build_archery  # noqa: E402
from casting import cast_frames  # noqa: E402
from hafted import build_hafted  # noqa: E402
from poses import (  # noqa: E402
    ACTION_FRAMES,
    LEFT,
    RIGHT,
    SIDE_NAMES,
    STANDING_FRAME,
    ArmPoser,
    rest_palm,
)
from shots import build_shot  # noqa: E402
from stances import carry_two_handed, strike_two_handed  # noqa: E402
from weapons import build_weapon  # noqa: E402

FACINGS = 8
WIDE_CELL = 128
NARROW_CELL = 96
# Both cells show the figure at 32 pixels a metre.
PIXELS_PER_METRE = 32
WALK_FRAMES = (1, 4, 7, 10, 13, 16, 19, 22)
SWORD_STRIKE = (2, 8, 11, 13, 16, 21)
AXE_STRIKE = (3, 9, 11, 14, 17, 22)
MACE_STRIKE = (2, 7, 10, 13, 18, 23)
# Standing and the walk come first, then the strike.
FIRST_STRIKE_COLUMN = 1 + len(WALK_FRAMES)
POSES = FIRST_STRIKE_COLUMN + ACTION_FRAMES
BOW_SHOT_COLUMN = 2 * POSES
SLING_COLUMN = ACTION_FRAMES
SHIELD_BANKS = 2
RIGHT_GRIP = 1
LEFT_GRIP = 2
# Where the left hand's weapon points while the arm hangs.
LEFT_AIM = Vector((0.12, -0.94, 0.32)).normalized()


class Sheet:
    """Renders one sheet's cells, a strip of eight facings at a time."""

    def __init__(
        self, name: str, folder: Path, cell: int, columns: int, banks: int
    ) -> None:
        """Start an empty sheet and frame the eight figures for its cell.

        Example:
            Sheet("HumanFighterCast", folder, 128, 12, 2)
            # 1536 by 2048 pixels when saved

        """
        self.name = name
        self.folder = folder
        self.cell = cell
        self.atlas = np.zeros(
            (banks * FACINGS, cell, columns, cell, 4), dtype="f"
        )
        scene = bpy.context.scene
        metres = cell / PIXELS_PER_METRE
        for facing in range(FACINGS):
            figure = bpy.data.objects[f"Facing {facing}"]
            figure.location.x = metres * (facing - (FACINGS - 1) / 2)
        scene.camera.data.ortho_scale = metres * FACINGS
        scene.render.resolution_x = cell * FACINGS
        scene.render.resolution_y = cell

    def render(self, bank: int, column: int, may_be_hidden: bool) -> None:
        """Render the current pose into one column of a bank.

        may_be_hidden allows a cell with nothing in it, which only a
        weapon behind the body has. A figure touching its cell's border
        raises ValueError, since the sheet would cut it off.

        Example:
            sheet.render(1, 3, False)    # bank 1, column 3, all 8 rows

        """
        scene = bpy.context.scene
        path = self.folder / f"{self.name}-{bank}-{column}.png"
        scene.render.filepath = str(path)
        bpy.ops.render.render(write_still=True)
        strip = bpy.data.images.load(str(path), check_existing=False)
        pixels = np.empty(self.cell * self.cell * FACINGS * 4, dtype="f")
        strip.pixels.foreach_get(pixels)
        bpy.data.images.remove(strip)
        cells = pixels.reshape(self.cell, FACINGS, self.cell, 4)
        for facing, sprite in enumerate(cells.transpose(1, 0, 2, 3)):
            alpha = sprite[:, :, 3]
            where = f"{self.name} bank {bank} column {column} facing {facing}"
            if alpha[[0, -1], :].any() or alpha[:, [0, -1]].any():
                raise ValueError(f"{where} touches its border")
            if not may_be_hidden and alpha.max() <= 0.99:
                raise ValueError(f"{where} is empty")
            # Blender counts rows from the bottom.
            self.atlas[-1 - bank * FACINGS - facing, :, column] = sprite

    def save(self) -> None:
        """Write the sheet to DawnLike/Characters.

        Example:
            sheet.save()    # DawnLike/Characters/HumanFighterCast.png

        """
        rows, _, columns, _, _ = self.atlas.shape
        image = bpy.data.images.new(
            self.name,
            width=columns * self.cell,
            height=rows * self.cell,
            alpha=True,
        )
        image.alpha_mode = "STRAIGHT"
        image.pixels.foreach_set(self.atlas.ravel())
        image.file_format = "PNG"
        image.filepath_raw = str(
            ROOT / "DawnLike/Characters" / f"{self.name}.png"
        )
        image.save()


class Studio:
    """The figure, its gear and the eight copies the camera sees."""

    def __init__(self) -> None:
        """Set up the open file's figure for rendering.

        Example:
            Studio().name    # "HumanPlate" when the file holds the mail

        """
        self.scene = bpy.context.scene
        self.rig = bpy.data.objects["Recruit"]
        self.hero = bpy.data.objects["Pixal3D"]
        self.sword = bpy.data.objects["Long sword"]
        self.shield = bpy.data.objects["Medium shield"]
        self.plate = self.scene.collection.children.get("Plate mail")
        self.name = "HumanPlate" if self.plate else "HumanFighter"
        self.folder = (
            ROOT
            / "build/human-fighter"
            / ("plate-strips" if self.plate else "strips")
        )
        self.folder.mkdir(parents=True, exist_ok=True)
        self.set_render_options()
        self.kit: ArcheryKit = build_archery(self.rig)
        self.group = bpy.data.collections.new("Fighter")
        self.gather_figure()
        self.place_facings()
        self.idle = self.make_idle()
        self.show([*self.kit.bows], False)

    def set_render_options(self) -> None:
        """Set transparent, undenoised rendering under three suns.

        Example:
            studio.set_render_options()
            studio.scene.cycles.samples    # 36

        """
        scene = self.scene
        scene.render.film_transparent = True
        scene.render.image_settings.file_format = "PNG"
        scene.render.image_settings.color_mode = "RGBA"
        scene.render.resolution_percentage = 100
        scene.cycles.samples = 36
        scene.cycles.use_denoising = False
        scene.cycles.max_bounces = 1
        scene.view_settings.exposure = 0.82
        # Suns light all eight copies alike, whatever their distance.
        for lamp in [item for item in scene.objects if item.type == "LIGHT"]:
            power = lamp.data.energy
            lamp.data.type = "SUN"
            lamp.data.energy = power / 145
            lamp.data.angle = 0.4

    def gather_figure(self) -> None:
        """Move the figure and all its gear into one collection.

        Example:
            studio.gather_figure()
            studio.rig.name in studio.group.objects    # True

        """
        top = self.scene.collection
        for part in filter(None, (self.kit.collection, self.plate)):
            top.children.unlink(part)
            self.group.children.link(part)
        for item in (
            self.hero,
            self.rig,
            self.sword,
            self.shield,
            *self.sword.children,
            *self.shield.children,
        ):
            top.objects.unlink(item)
            self.group.objects.link(item)

    def place_facings(self) -> None:
        """Stand eight turned copies of the figure before the camera.

        Example:
            studio.place_facings()    # "Facing 0" to "Facing 7"

        """
        for facing in range(FACINGS):
            figure = bpy.data.objects.new(f"Facing {facing}", None)
            self.scene.collection.objects.link(figure)
            figure.instance_type = "COLLECTION"
            figure.instance_collection = self.group
            figure.rotation_euler.z = pi * facing / 4
        camera = self.scene.camera
        camera.location = (0, -10, 3.55)
        towards = Vector((0, 0, 0.88)) - camera.location
        camera.rotation_euler = towards.to_track_quat("-Z", "Y").to_euler()

    def make_idle(self) -> Any:
        """Return the standing action: the walk's arms over planted feet.

        Example:
            studio.make_idle().name    # "Ready"

        """
        self.rig.animation_data.action = bpy.data.actions["Armed walk"]
        self.scene.frame_set(STANDING_FRAME)
        idle = self.rig.animation_data.action.copy()
        idle.name = "Ready"
        self.rig.animation_data.action = idle
        for bone in self.rig.pose.bones:
            if bone.name.startswith(("Thigh", "Shin", "Foot", "Hips")):
                bone.rotation_quaternion = (1, 0, 0, 0)
                bone.keyframe_insert(
                    data_path="rotation_quaternion", frame=STANDING_FRAME
                )
            if bone.name == "Hips":
                bone.location = (0, 0, 0)
                bone.keyframe_insert(
                    data_path="location", frame=STANDING_FRAME
                )
        return idle

    def new_sheet(
        self, suffix: str, cell: int, columns: int, banks: int
    ) -> Sheet:
        """Start the sheet that this figure's armour calls suffix.

        Example:
            studio.new_sheet("Cast", 128, 12, 2).name
            # "HumanFighterCast"

        """
        return Sheet(self.name + suffix, self.folder, cell, columns, banks)

    @staticmethod
    def show(items: Sequence[Any], is_shown: bool) -> None:
        """Show or hide objects in the render.

        Example:
            Studio.show([sword], False)    # sword.hide_render is True

        """
        for item in items:
            item.hide_render = not is_shown

    def show_bow(self, is_shown: bool) -> None:
        """Show or hide the bow and quiver on the back.

        Example:
            studio.show_bow(True)

        """
        self.show([self.kit.quiver, self.kit.stowed], is_shown)

    def close_hand(self, side: int, is_closed: bool) -> None:
        """Clench or relax a hand.

        Example:
            studio.close_hand(LEFT, True)    # a fist

        """
        key = "Grip" + SIDE_NAMES[side]
        self.hero.data.shape_keys.key_blocks[key].value = float(is_closed)

    def swing_free_arm(self, side: int, column: int, frame: int) -> None:
        """Let an empty hand hang, swinging with the walk.

        Example:
            studio.swing_free_arm(LEFT, 0, 7)    # hangs still

        """
        is_walking = 1 <= column < FIRST_STRIKE_COLUMN
        stride = side * cos((frame - 1) * pi / 12) if is_walking else 0
        for name, pitch, roll in (
            ("UpperArm", 0.28 * stride + 0.12, side * 0.29),
            ("Forearm", -0.34 + 0.095 * stride, 0),
            ("Hand", 0.06, side * 0.105),
        ):
            bone = self.rig.pose.bones[name + SIDE_NAMES[side]]
            basis = bone.bone.matrix_local.to_3x3()
            turned = Matrix.Rotation(pitch, 3, "X") @ Matrix.Rotation(
                roll, 3, "Y"
            )
            bone.rotation_quaternion = (
                basis.inverted() @ turned @ basis
            ).to_quaternion()
            bone.keyframe_insert(data_path="rotation_quaternion")

    def render_with_and_without_bow(
        self, sheet: Sheet, bank: int, column: int
    ) -> None:
        """Render a pose, then again with a bow on the back.

        Example:
            studio.render_with_and_without_bow(sheet, 0, 4)
            # columns 4 and 19

        """
        for has_bow in (False, True):
            self.show_bow(has_bow)
            sheet.render(bank, column + has_bow * POSES, False)

    def pose_one_handed(
        self, grips: int, strike: Sequence[int]
    ) -> Iterator[int]:
        """Pose each column of a one-handed bank in turn and yield it.

        grips adds RIGHT_GRIP and LEFT_GRIP for the hands that hold
        something; the other arm swings free. The right hand always
        strikes, as a fist when it is empty.

        Example:
            list(studio.pose_one_handed(RIGHT_GRIP, SWORD_STRIKE))
            # 0 to 14

        """
        stand, walk, cut = self.copy_actions()
        frames = (STANDING_FRAME, *WALK_FRAMES, *strike)
        for column, frame in enumerate(frames):
            is_striking = column >= FIRST_STRIKE_COLUMN
            if is_striking:
                self.rig.animation_data.action = cut
            else:
                self.rig.animation_data.action = walk if column else stand
            self.scene.frame_set(frame)
            has_right = bool(grips & RIGHT_GRIP) or is_striking
            self.close_hand(RIGHT, has_right)
            if not has_right:
                self.swing_free_arm(RIGHT, column, frame)
            if not grips & LEFT_GRIP:
                self.swing_free_arm(LEFT, column, frame)
            yield column

    def pose_two_handed(self, kind: str) -> Iterator[int]:
        """Pose each column of a two-handed bank in turn and yield it.

        Example:
            list(studio.pose_two_handed("staff"))    # 0 to 14

        """
        stand, walk, cut = self.copy_actions()
        poser = ArmPoser(self.rig)
        for column, frame in enumerate((STANDING_FRAME, *WALK_FRAMES)):
            self.rig.animation_data.action = walk if column else stand
            self.scene.frame_set(frame)
            carry_two_handed(poser, kind)
            yield column
        self.rig.animation_data.action = cut
        for frame in range(ACTION_FRAMES):
            # Every strike pose starts from the same planted stance.
            self.scene.frame_set(STANDING_FRAME)
            strike_two_handed(poser, kind, frame)
            yield FIRST_STRIKE_COLUMN + frame

    def copy_actions(self) -> list[Any]:
        """Copy the stand, walk and cut, so a bank can key its own arms.

        Example:
            stand, walk, cut = studio.copy_actions()

        """
        return [
            action.copy()
            for action in (
                self.idle,
                bpy.data.actions["Armed walk"],
                bpy.data.actions["Sword cut"],
            )
        ]


def export_swords(studio: Studio) -> None:
    """Render the empty, sword and shield banks and the bow shot.

    Example:
        export_swords(studio)    # HumanFighter.png, 4096 by 4096

    """
    sheet = studio.new_sheet("", WIDE_CELL, 32, 4)
    for grips in (3, 2, 1, 0):
        studio.show(studio.sword.children, bool(grips & RIGHT_GRIP))
        studio.show(studio.shield.children, bool(grips & LEFT_GRIP))
        studio.close_hand(LEFT, bool(grips & LEFT_GRIP))
        for column in studio.pose_one_handed(grips, SWORD_STRIKE):
            studio.render_with_and_without_bow(sheet, grips, column)
    studio.show([*studio.shield.children, studio.kit.stowed], False)
    studio.show([studio.kit.quiver], True)
    studio.rig.animation_data.action = studio.kit.action
    studio.close_hand(LEFT, True)
    studio.close_hand(RIGHT, True)
    for frame, bow in enumerate(studio.kit.bows):
        studio.scene.frame_set(frame + 1)
        studio.show([bow], True)
        # The six poses sit two to a bank, past the banks' own columns.
        sheet.render(frame // 2, BOW_SHOT_COLUMN + frame % 2, False)
        studio.show([bow], False)
    sheet.save()


def export_cast(studio: Studio) -> None:
    """Render the spell release, open-handed and with a shield.

    Example:
        export_cast(studio)    # HumanFighterCast.png, 1536 by 2048

    """
    sheet = studio.new_sheet(
        "Cast", WIDE_CELL, 2 * ACTION_FRAMES, SHIELD_BANKS
    )
    studio.close_hand(RIGHT, False)
    for frame in cast_frames(studio.rig, studio.group, studio.idle):
        for bank in range(SHIELD_BANKS):
            studio.show(studio.shield.children, bool(bank))
            studio.close_hand(LEFT, bool(bank))
            for has_bow in (False, True):
                studio.show_bow(has_bow)
                sheet.render(bank, frame + has_bow * ACTION_FRAMES, False)
    sheet.save()


def export_one_handed(
    studio: Studio,
    suffix: str,
    weapons: Sequence[tuple[Sequence[Any], Sequence[int]]],
) -> None:
    """Render a bank for each weapon, then the same with a shield.

    Each weapon is its parts and the frames of its strike.

    Example:
        export_one_handed(studio, "Hafted", [(axe, AXE_STRIKE)])
        # two banks: the axe, and the axe with a shield

    """
    sheet = studio.new_sheet(
        suffix, NARROW_CELL, 2 * POSES, SHIELD_BANKS * len(weapons)
    )
    for parts, _ in weapons:
        studio.show(parts, False)
    for index, (parts, strike) in enumerate(weapons):
        studio.show(parts, True)
        for has_shield in (False, True):
            studio.show(studio.shield.children, has_shield)
            studio.close_hand(LEFT, has_shield)
            grips = RIGHT_GRIP + has_shield * LEFT_GRIP
            bank = index + has_shield * len(weapons)
            for column in studio.pose_one_handed(grips, strike):
                studio.render_with_and_without_bow(sheet, bank, column)
        studio.show(parts, False)
    sheet.save()


def export_hafted(studio: Studio) -> None:
    """Render the axe and mace banks.

    Example:
        export_hafted(studio)    # HumanFighterHafted.png

    """
    axe = build_hafted("axe", studio.sword, studio.group)
    mace = build_hafted("mace", studio.sword, studio.group)
    export_one_handed(
        studio, "Hafted", [(axe, AXE_STRIKE), (mace, MACE_STRIKE)]
    )


def export_side_arms(studio: Studio) -> None:
    """Render the hammer and dagger banks.

    Example:
        export_side_arms(studio)    # HumanFighterSideArms.png

    """
    hammer = [build_weapon("hammer", studio.sword, studio.group)]
    dagger = [build_weapon("dagger", studio.sword, studio.group)]
    export_one_handed(
        studio, "SideArms", [(hammer, MACE_STRIKE), (dagger, SWORD_STRIKE)]
    )


def export_two_handed(studio: Studio) -> None:
    """Render the two-handed banks, then the crossbow and sling shots.

    Example:
        export_two_handed(studio)    # HumanFighterTwoHanded.png

    """
    kinds = ("staff", "great_sword", "great_axe")
    sheet = studio.new_sheet("TwoHanded", WIDE_CELL, 2 * POSES, len(kinds) + 1)
    studio.show(studio.shield.children, False)
    studio.close_hand(LEFT, True)
    studio.close_hand(RIGHT, True)
    for bank, kind in enumerate(kinds):
        weapon = build_weapon(kind, studio.sword, studio.group)
        for column in studio.pose_two_handed(kind):
            studio.render_with_and_without_bow(sheet, bank, column)
        studio.show([weapon], False)
    studio.show_bow(False)
    for kind, first in (("crossbow", 0), ("sling", SLING_COLUMN)):
        shot = build_shot(
            kind, studio.rig, studio.kit.collection, studio.kit.surfaces
        )
        for frame, weapon in enumerate(shot.weapons):
            studio.scene.frame_set(frame + 1)
            studio.show([weapon], True)
            sheet.render(len(kinds), first + frame, False)
            studio.show([weapon], False)
    sheet.save()


def make_left_socket(studio: Studio) -> Any:
    """Return an empty in the left palm, its weapon pointing ahead.

    Example:
        make_left_socket(studio).parent_bone    # "Hand.L"

    """
    palm, along, _, _ = rest_palm(LEFT)
    bone = studio.rig.data.bones["Hand.L"]
    # The edge faces down, as near as the weapon's own line allows.
    edge = (along - LEFT_AIM * along.dot(LEFT_AIM)).normalized()
    placed = (
        Matrix([edge, LEFT_AIM.cross(edge), LEFT_AIM]).transposed().to_4x4()
    )
    placed.translation = palm
    socket = bpy.data.objects.new("Left weapon", None)
    studio.group.objects.link(socket)
    socket.parent = studio.rig
    socket.parent_type = "BONE"
    socket.parent_bone = bone.name
    # A bone's children hang from its tail.
    socket.matrix_basis = (
        Matrix.Translation((0, -bone.length, 0))
        @ bone.matrix_local.inverted()
        @ placed
    )
    return socket


def export_off_hand(studio: Studio) -> None:
    """Render the left hand's weapon alone, cut out by the body.

    Example:
        export_off_hand(studio)    # HumanFighterOffHand.png

    """
    socket = make_left_socket(studio)
    weapons: list[Sequence[Any]] = [
        [build_weapon("short_sword", socket, studio.group)],
        build_hafted("axe", socket, studio.group),
        build_hafted("mace", socket, studio.group),
        [build_weapon("dagger", socket, studio.group)],
    ]
    studio.show(studio.shield.children, False)
    studio.show_bow(False)
    studio.close_hand(LEFT, False)
    armour = studio.plate.objects if studio.plate else ()
    for item in (studio.hero, *armour):
        item.is_holdout = True
    sheet = studio.new_sheet("OffHand", NARROW_CELL, POSES, len(weapons))
    for parts in weapons:
        studio.show(parts, False)
    for bank, parts in enumerate(weapons):
        studio.show(parts, True)
        for column in studio.pose_one_handed(RIGHT_GRIP, SWORD_STRIKE):
            sheet.render(bank, column, True)
        studio.show(parts, False)
    sheet.save()


# OffHand comes last: it turns the body into a cut-out.
EXPORTS: dict[str, Callable[[Studio], None]] = {
    "Swords": export_swords,
    "Cast": export_cast,
    "Hafted": export_hafted,
    "SideArms": export_side_arms,
    "TwoHanded": export_two_handed,
    "OffHand": export_off_hand,
}


def main() -> None:
    """Render the sheets named after "--", or every sheet.

    Example:
        main()    # with "-- Cast" after the script, only that sheet

    """
    given = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    unknown = sorted(set(given) - set(EXPORTS))
    if unknown:
        raise SystemExit(f"unknown sheets {unknown}; known: {list(EXPORTS)}")
    studio = Studio()
    for name, export in EXPORTS.items():
        if given and name not in given:
            continue
        # The sword is the only weapon the file itself holds.
        studio.show(studio.sword.children, False)
        export(studio)


if __name__ == "__main__":
    main()
