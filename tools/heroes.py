"""Model the adventurer's clothes and gear and render them as one sheet.

Run it inside Blender, from any folder; it takes no arguments:

    blender -b -t 6 --python-exit-code 1 -P tools/heroes.py
    # -> assets/Characters/Adventurer.png, 3060 by 2720 pixels
    # -> build/walk-tunic.png and one more picture for each other layer

A layer is one thing the player can wear or hold, drawn alone, so the game can
stack a robe, a hood and a staff on one figure. Every layer has nine poses
across, standing and then eight walking, and eight facings down, starting
south and turning toward east. The sheet sets the layers out five to a row.

BUILDERS lists the layers in the sheet's order, which src/AdventurerLayer.h
repeats. Add a new layer at the end of both, with a function that models it.
The run stops when a drawing touches the edge of its cell.
"""

from collections.abc import Callable, Sequence
from dataclasses import dataclass
from itertools import pairwise
from math import cos, pi, radians, sin, tau
from pathlib import Path
from typing import Any

import bpy
import numpy as np
import numpy.typing as npt
from mathutils import Matrix, Vector

type Array = npt.NDArray[np.floating[Any]]
# A place in the model: x to screen right, y away from the viewer, z up.
type Point = Vector | tuple[float, float, float]

ROOT = Path(__file__).resolve().parents[1]
PICTURES = ROOT / "build"
SHEET = ROOT / "assets/Characters/Adventurer.png"

POSES = 9
WALK_POSES = POSES - 1
FACINGS = 8
LAYERS_PER_ROW = 5
CELL_PIXELS = 68

# A cell is drawn at twice its size, then averaged down to smooth its edges.
OVERSAMPLE = 2
DRAWN_CELL = CELL_PIXELS * OVERSAMPLE
# The picture gives each pose a wider square, and the cell is cut inside it.
SQUARE_PIXELS = 160
CELL_MARGIN = (SQUARE_PIXELS - DRAWN_CELL) // 2
# The same square, in model units.
SQUARE_UNITS = 80
CAMERA_TILT = radians(16)
# How far the figures sit below their square's centre, in model units.
DROP = 29

# Colours, as red, green and blue in hexadecimal.
INK = "211a18"
HIDE = "523222"
OAK = "87512e"
BRASS = "c1944e"
STEEL = "797f81"
EDGE = "c7cdcb"
MAIL = "414243"
LINEN = "bda37c"
RUST = "8a3022"
SKIN = "bd845f"
MOSS = "46513a"
VIOLET_CLOTH = "49404e"
COWL_CLOTH = "51465c"
CLOAK_FOLD = "394332"
TROUSERS = "463932"
HAIR = "39271e"
BEARD = "493125"
GEM = "488272"
STAFF_STONE = "928569"
SHIELD_PAINT = "713728"
METALS = (BRASS, STEEL, EDGE, MAIL)

# The clothes that cover the whole body, and each one's main colour.
OUTFITS = {
    "tunic": MOSS,
    "leather": OAK,
    "chain": MAIL,
    "plate": STEEL,
    "robe": VIOLET_CLOTH,
}
HEADGEAR = {
    "helm": STEEL,
    "coif": MAIL,
    "hood": MOSS,
    "cowl": COWL_CLOTH,
}

# Dark line around each silhouette: strong on the body, fainter on gear.
OUTLINE_COLOR = (0.055, 0.039, 0.028)
OUTFIT_OUTLINE = 0.9
GEAR_OUTLINE = 0.58

# Direction, strength and colour of the key, fill and rim lights.
SUNS = (
    ((4, 5, -8), 5, (1, 0.87, 0.70)),
    ((-5, -3, -4), 5, (0.75, 0.85, 1)),
    ((-4, 6, -1), 0.8, (0.75, 0.8, 1)),
)

# The right side is screen left when the figure faces south.
RIGHT = -1
LEFT = 1
SIDES = (RIGHT, LEFT)


@dataclass(frozen=True)
class Stance:
    """Where the body's parts are in one pose; pose 0 stands, 1 to 8 walk.

    Example:
        Stance(0).hip       # -> 27.0
        Stance(0).shoulder  # -> 43.0
        Stance(0).head      # -> 51.0
        round(Stance(3).stride, 6)  # -> 1.0, the longest step
        round(Stance(3).hip, 6)     # -> 25.4, the body dips on it

    """

    pose: int

    @property
    def phase(self) -> float:
        """Angle through the walk, in radians; pose 1 starts at zero.

        Example:
            Stance(1).phase            # -> 0.0
            round(Stance(3).phase, 4)  # -> 1.5708, a quarter of the walk

        """
        return (self.pose - 1) * tau / WALK_POSES

    @property
    def stride(self) -> float:
        """How far the legs are apart, from -1 to 1; zero when standing.

        Example:
            Stance(0).stride            # -> 0
            round(Stance(7).stride, 6)  # -> -1.0, the other leg leads

        """
        return sin(self.phase) if self.pose else 0

    @property
    def bounce(self) -> float:
        """How far the body has dipped below its standing height.

        Example:
            Stance(0).bounce            # -> 0.0
            round(Stance(3).bounce, 6)  # -> 1.6

        """
        return abs(self.stride) * 1.6

    @property
    def hip(self) -> float:
        """Height of the hips.

        Example:
            round(Stance(3).hip, 6)  # -> 25.4

        """
        return 27 - self.bounce

    @property
    def shoulder(self) -> float:
        """Height of the shoulders.

        Example:
            round(Stance(3).shoulder, 6)  # -> 41.4

        """
        return self.hip + 16

    @property
    def head(self) -> float:
        """Height of the middle of the head.

        Example:
            round(Stance(3).head, 6)  # -> 49.4

        """
        return self.shoulder + 8

    def hand(self, side: int) -> Vector:
        """Give the hand on one side; the hands swing against each other.

        Example:
            Stance(0).hand(LEFT)   # -> (11.0, -5.0, 28.5)
            Stance(0).hand(RIGHT)  # -> (-11.0, -5.0, 28.5)

        """
        swing = side * self.stride
        return Vector(
            (side * 11, -5 + swing * 4, self.hip + 1.5 + swing * 1.3)
        )

    def lift(self, side: int) -> float:
        """Give how far the foot on one side is off the ground.

        Example:
            Stance(0).lift(LEFT)   # -> 0
            Stance(1).lift(LEFT)   # -> 4.0
            Stance(1).lift(RIGHT)  # -> 0

        """
        return max(0, side * cos(self.phase)) * 4 if self.pose else 0

    def foot(self, side: int) -> Vector:
        """Give the ankle on one side.

        Example:
            Stance(0).foot(LEFT)  # -> (4.8, -2.0, 4.0)

        """
        reach = self.stride * 9 if self.pose else 2
        return Vector((side * 4.8, -side * reach, 4 + self.lift(side)))

    def knee(self, side: int) -> Vector:
        """Give the knee on one side, which follows its foot.

        Example:
            Stance(0).knee(LEFT)  # -> (4.6, -3.04, 15.0)

        """
        lift = self.lift(side)
        return Vector(
            (
                side * 4.6,
                self.foot(side).y * 0.52 - 2 - lift * 0.65,
                15 + lift * 0.55 - self.bounce,
            )
        )


class Model:
    """A mesh put together from rounded and many-sided shapes.

    Example:
        model = Model()
        model.rod((0, 0, 0), (0, 0, 5), 1, 1, OAK)
        len(model.vertices), len(model.faces)  # -> (20, 12)

    """

    def __init__(self) -> None:
        """Start with no shapes.

        Example:
            Model().vertices, Model().faces  # -> ([], [])

        """
        self.vertices: list[Vector] = []
        self.faces: list[tuple[int, ...]] = []
        self.colors: list[str] = []

    def lathe(
        self,
        start: Point,
        end: Point,
        rings: Sequence[tuple[float, float]],
        color: str,
        sides: int,
        depth: float,
    ) -> None:
        """Add a closed shape turned around the line from start to end.

        Each ring is how far along the line it sits, from 0 to 1, and its
        radius. Depth squashes the rings: 1 is round, 0.5 is half as deep.

        Example:
            point = Model()
            point.lathe((0, 0, 0), (0, 0, 9), [(0, 2), (1, 0.1)], EDGE, 4, 0.5)
            len(point.vertices), len(point.faces)  # -> (8, 6)

        """
        origin = Vector(start)
        axis = Vector(end) - origin
        turn = axis.to_track_quat("Z", "Y")
        first = len(self.vertices)
        # The two end caps wind in opposite ways, so both face outward.
        self.faces.append(tuple(reversed(range(first, first + sides))))
        for ring, (along, radius) in enumerate(rings):
            for corner in range(sides):
                angle = tau * corner / sides
                offset = Vector(
                    (radius * cos(angle), radius * sin(angle) * depth, 0)
                )
                self.vertices.append(origin + along * axis + turn @ offset)
                if ring:
                    # Join this corner to the ring below it.
                    below = first + (ring - 1) * sides
                    following = (corner + 1) % sides
                    self.faces.append(
                        (
                            below + corner,
                            below + following,
                            below + following + sides,
                            below + corner + sides,
                        )
                    )
        last = len(self.vertices)
        self.faces.append(tuple(range(last - sides, last)))
        self.colors.extend([color] * (2 + sides * (len(rings) - 1)))

    def bar(
        self,
        start: Point,
        end: Point,
        radii: tuple[float, float],
        color: str,
        sides: int,
        depth: float,
    ) -> None:
        """Add a straight bar, given its radius at each end.

        Example:
            belt = Model()
            belt.bar((0, 0, 0), (0, 0, 4), (8, 8), OAK, 14, 0.8)
            len(belt.vertices), len(belt.faces)  # -> (28, 16)

        """
        rings = [(0, radii[0]), (1, radii[1])]
        self.lathe(start, end, rings, color, sides, depth)

    def rod(
        self,
        start: Point,
        end: Point,
        start_radius: float,
        end_radius: float,
        color: str,
    ) -> None:
        """Add a round bar of ten sides.

        Example:
            arm = Model()
            arm.rod((0, 0, 0), (0, 0, 9), 2, 3, HIDE)
            len(arm.vertices), len(arm.faces)  # -> (20, 12)

        """
        self.bar(start, end, (start_radius, end_radius), color, 10, 1)

    def ball(
        self,
        centre: Point,
        width: float,
        depth: float,
        height: float,
        color: str,
    ) -> None:
        """Add an egg shape; the three sizes are half of its full extent.

        Example:
            head = Model()
            head.ball((0, 0, 51), 4.3, 4.4, 5.7, SKIN)
            len(head.vertices), len(head.faces)  # -> (50, 42)

        """
        x, y, z = centre
        rings = [
            (0, 0.35 * width),
            (0.23, 0.87 * width),
            (0.57, width),
            (0.85, 0.72 * width),
            (1, 0.2 * width),
        ]
        self.lathe(
            (x, y, z - height),
            (x, y, z + height),
            rings,
            color,
            10,
            depth / width,
        )


type Builder = Callable[[Model, Stance], None]


def add_boots(model: Model, stance: Stance) -> None:
    """Model both boots, each with a sole and a buckled cuff.

    Example:
        layer_model("boots", 0)  # -> 180 vertices, 132 faces

    """
    for side in SIDES:
        foot, knee = stance.foot(side), stance.knee(side)
        model.rod(foot, foot.lerp(knee, 0.8), 2.8, 3.8, MOSS)
        sole = (foot.x, foot.y - 1.4, foot.z - 1)
        model.ball(sole, 3, 5, 2.3, OAK)
        cuff = foot.lerp(knee, 0.62)
        model.rod(cuff, foot.lerp(knee, 0.76), 3.9, 3.9, BRASS)


def add_gloves(model: Model, stance: Stance) -> None:
    """Model both steel gloves, each a fist and a wrist guard.

    Example:
        layer_model("gloves", 0)  # -> 140 vertices, 108 faces

    """
    for side in SIDES:
        hand = stance.hand(side)
        model.ball(hand, 2.6, 2.9, 2.7, STEEL)
        model.rod(hand, hand + Vector((0, 2, 4)), 2.6, 3.1, STEEL)


def add_belt(model: Model, stance: Stance) -> None:
    """Model a belt and its jewelled buckle.

    Example:
        layer_model("belt", 0)  # -> 128 vertices, 100 faces

    """
    hip = stance.hip
    model.bar((0, 0, hip + 1), (0, 0, hip + 5), (8, 8), OAK, 14, 0.8)
    model.ball((0, -7, hip + 3), 3, 1.3, 2.4, BRASS)
    model.ball((0, -8, hip + 3), 1.3, 0.7, 1.3, RUST)


def add_amulet(model: Model, stance: Stance) -> None:
    """Model a pendant with a gem, on a chain around the neck.

    Example:
        layer_model("amulet", 0)  # -> 140 vertices, 108 faces

    """
    shoulder = stance.shoulder
    pendant = (0, -7, shoulder - 5)
    for side in SIDES:
        neck = (side * 4, -6, shoulder + 1)
        model.rod(neck, pendant, 0.55, 0.55, BRASS)
    model.ball(pendant, 1.7, 0.9, 2, BRASS)
    model.ball((0, -8, shoulder - 5), 1, 0.6, 1.3, GEM)


def add_crossbow(model: Model, stance: Stance) -> None:
    """Model a crossbow slung across the back.

    Example:
        layer_model("crossbow", 0)  # -> 40 vertices, 24 faces

    """
    hip, shoulder = stance.hip, stance.shoulder
    model.rod((-9, 7, hip - 8), (10, 7, shoulder + 4), 2, 1.5, OAK)
    model.rod((0, 7, shoulder + 8), (17, 7, shoulder - 5), 1.3, 1.3, STEEL)


def add_leg(model: Model, stance: Stance, side: int, clothes: str) -> None:
    """Model one leg with its shoe; plate adds a knee cap and a shin guard.

    Example:
        leg = Model()
        add_leg(leg, Stance(0), LEFT, "robe")
        len(leg.vertices), len(leg.faces)  # -> (200, 144)

    """
    foot, knee = stance.foot(side), stance.knee(side)
    model.rod(knee, (side * 3.5, 0, stance.hip), 2.8, 4, TROUSERS)
    model.rod(foot, knee, 2.3, 3.1, HIDE)
    shoe_y = foot.y - 1.4
    model.ball((foot.x, shoe_y, foot.z - 1), 2.8, 4.8, 2.1, HIDE)
    model.ball((foot.x, shoe_y, foot.z - 2.4), 2.8, 4.8, 0.85, INK)
    # Straps around the shin, wider toward the knee.
    for along, color in ((0.2, OAK), (0.67, INK), (0.8, OAK)):
        strap = foot.lerp(knee, along)
        top = strap + Vector((0, 0, 1.1))
        model.rod(strap, top, 2.65 + along, 2.8 + along, color)
    if clothes == "plate":
        model.ball((knee.x, knee.y - 1, knee.z), 3.3, 3, 3.4, STEEL)
        shin_top = knee + Vector((0, -1, -2))
        model.rod(foot + Vector((0, -1, 1)), shin_top, 2.3, 3, STEEL)


def add_arm(model: Model, stance: Stance, side: int, clothes: str) -> None:
    """Model one arm; leather, chain and plate add layered shoulder guards.

    Example:
        arm = Model()
        add_arm(arm, Stance(0), LEFT, "robe")
        len(arm.vertices), len(arm.faces)  # -> (180, 132)

    """
    swing = side * stance.stride
    shoulder = Vector((side * 7.8, -1 - swing * 1.7, stance.shoulder))
    elbow = Vector((side * 10.5, 1 + swing * 4, stance.hip + 8))
    hand = stance.hand(side)
    cloth = OUTFITS[clothes]
    is_plate = clothes == "plate"
    guard = STEEL if is_plate else HIDE

    model.rod(elbow, shoulder, 2.6, 3.4, cloth)
    model.rod(hand, elbow, 2, 2.8, guard)
    for along in (0.22, 0.8):
        band = hand.lerp(elbow, along)
        band_end = band + (elbow - hand) * 0.1
        model.rod(band, band_end, 2.85, 2.85, BRASS if is_plate else OAK)
    model.ball(hand, 2.2, 2.7, 2.4, HIDE)
    model.ball(shoulder, 3.8, 4, 3.7, cloth)
    if clothes in ("chain", "plate", "leather"):
        for row in range(3):
            centre = shoulder.lerp(elbow, 0.17 * row)
            radius = 4.5 - 0.28 * row
            model.ball(centre, radius, radius, 2.5, guard)
            rim = MAIL if row else BRASS
            below = centre - Vector((0, 0, 1))
            model.rod(below, centre, radius + 0.1, radius, rim)


def add_torso(model: Model, stance: Stance, clothes: str) -> None:
    """Model the skirt, chest, harness and belt; plate adds its bands.

    Example:
        torso = Model()
        add_torso(torso, Stance(0), "robe")
        len(torso.vertices), len(torso.faces)  # -> (360, 276)

    """
    hip, shoulder = stance.hip, stance.shoulder
    cloth = OUTFITS[clothes]
    is_plate = clothes == "plate"
    is_robe = clothes == "robe"

    # The skirt, and its two front panels. A robe's reaches the ankles.
    hem = 7 if is_robe else hip - 6
    skirt = (10 if is_robe else 8.6, 6)
    model.bar((0, 0, hem), (0, 0, hip + 4), skirt, cloth, 14, 0.76)
    panel = RUST if is_plate else HIDE
    for side in SIDES:
        bottom = (side * 2, -5, hem - 1)
        top = (side * 1.6, -4, hip + 3)
        model.bar(bottom, top, (2.3, 2), panel, 6, 0.48)

    chest = [(0, 6), (0.36, 6.7), (0.78, 9), (1, 6)]
    model.lathe((0, 0, hip), (0, -1, shoulder + 2), chest, cloth, 14, 0.68)
    if is_plate:
        for row in range(3):
            z = hip + 4 + row * 1.8
            radii = (7 + row * 0.45, 6.8 + row * 0.45)
            model.bar((0, -0.5, z), (0, -0.5, z + 1.5), radii, STEEL, 14, 0.74)
        ridge = (0, -6, hip + 8)
        model.bar(ridge, (0, -7, shoulder), (0.5, 0.8), EDGE, 4, 1)

    # The harness crosses the chest in front and behind.
    for side in SIDES:
        low = (-6, side * 5 - 1, hip + 2)
        high = (6, side * 5 - 1, shoulder + 1)
        model.bar(low, high, (1.25, 1.3), HIDE, 6, 1)
    # The belt, its buckle, and a pouch on the right hip.
    model.bar((0, 0, hip + 1), (0, 0, hip + 4), (7.8, 7.8), HIDE, 14, 0.79)
    model.ball((0, -6.1, hip + 2.5), 2.3, 0.9, 1.8, BRASS)
    model.ball((0, -7, hip + 2.5), 1.25, 0.4, 0.85, INK)
    model.ball((-6, -4.7, hip), 2.6, 1.9, 3, OAK)
    model.ball((-6, -6.5, hip), 0.65, 0.5, 0.65, BRASS)


def add_head(model: Model, stance: Stance, collar: str) -> None:
    """Model the collar, face, hair, beard, eyes, sideburns and nose.

    Example:
        head = Model()
        add_head(head, Stance(0), MOSS)
        len(head.vertices), len(head.faces)  # -> (420, 348)

    """
    shoulder, head = stance.shoulder, stance.head
    model.rod((0, -1, shoulder), (0, -1, shoulder + 3), 5.5, 4, collar)
    model.ball((0, -1.4, head), 4.3, 4.4, 5.7, SKIN)
    model.ball((0, 0, head + 1.7), 4.7, 4.7, 4.9, HAIR)
    model.ball((0, -4.1, head - 2.9), 3.9, 2.6, 3.5, BEARD)
    for side in SIDES:
        model.ball((side * 2, -5.4, head + 0.5), 1.7, 0.7, 0.75, INK)
        model.ball((side * 3.8, -2.4, head), 1.1, 1.6, 3.1, HIDE)
    model.ball((0, -6, head - 0.6), 1, 1.5, 1.5, SKIN)


def outfit(name: str) -> Builder:
    """Make the function that models a whole dressed figure.

    Example:
        layer_model("robe", 0)   # -> 1540 vertices, 1176 faces
        layer_model("plate", 0)  # -> 2192 vertices, 1662 faces
        outfit("sack")           # -> KeyError: 'sack'

    """
    collar = OUTFITS[name]

    def build(model: Model, stance: Stance) -> None:
        for side in SIDES:
            add_leg(model, stance, side, name)
            add_arm(model, stance, side, name)
        add_torso(model, stance, name)
        add_head(model, stance, collar)

    return build


def headgear(name: str) -> Builder:
    """Make the function that models a helm, coif, hood or cowl.

    Example:
        layer_model("helm", 0)  # -> 180 vertices, 132 faces
        layer_model("hood", 0)  # -> 210 vertices, 162 faces
        headgear("crown")       # -> KeyError: 'crown'

    """
    color = HEADGEAR[name]

    def build(model: Model, stance: Stance) -> None:
        head = stance.head
        model.ball((0, -1, head + 2), 5.6, 6, 5.4, color)
        model.ball((0, 1, head - 1), 5.9, 5.5, 6.5, color)
        for side in SIDES:
            cheek = (side * 5, -3, head - 5)
            model.rod(cheek, (side * 4, -3, head + 3), 1.7, 1.8, color)
        if name == "helm":
            # A brass band and a nose guard.
            model.rod((0, -1, head + 1), (0, -1, head + 2.5), 5.9, 5.8, BRASS)
            model.rod((0, -7, head - 3), (0, -7, head + 2), 0.8, 1, STEEL)
        else:
            # The cloth's peak hangs back, and its folds gather at the neck.
            model.rod((0, 0, head + 4), (-3, 6, head + 7), 5, 1, color)
            model.ball((0, -1, head - 5), 7, 6.5, 2.4, color)

    return build


def shield(radius: float) -> Builder:
    """Make the function that models a round shield in the left hand.

    Example:
        layer_model("shield", 0)   # -> 742 vertices, 570 faces
        layer_model("buckler", 0)  # -> 742 vertices, 570 faces, but smaller

    """
    # Radius of each plate as a share of the shield, from back to front.
    plates = (
        (1, MAIL),
        (0.97, STEEL),
        (0.86, HIDE),
        (0.72, SHIELD_PAINT),
        (0.4, BRASS),
        (0.32, STEEL),
    )
    rivets = 10

    def build(model: Model, stance: Stance) -> None:
        centre = stance.hand(LEFT) + Vector((2, -2, 2))
        facing = Vector((0.64, -0.77, 0))
        for row, (share, color) in enumerate(plates):
            back = centre + facing * (row * 0.5)
            front = centre + facing * (row * 0.5 + 1)
            size = radius * share
            model.bar(back, front, (size, size), color, 16, 1)
        model.ball(centre + facing * 3, 2.5, 2.5, 2.5, STEEL)
        for rivet in range(rivets):
            angle = tau * rivet / rivets
            around = Vector((0.77 * cos(angle), 0.64 * cos(angle), sin(angle)))
            place = centre + facing * 1.6 + around * radius * 0.9
            model.ball(place, 0.65, 0.65, 0.65, BRASS)

    return build


def add_bow(model: Model, stance: Stance) -> None:
    """Model a strung bow slung across the back.

    Example:
        layer_model("bow", 0)  # -> 100 vertices, 60 faces

    """
    hip = stance.hip
    curve = [
        (-14, 5, hip + 2),
        (-11, 8, hip + 11),
        (-4, 9, hip + 20),
        (6, 8, hip + 26),
        (14, 5, hip + 28),
    ]
    for start, end in pairwise(curve):
        model.rod(start, end, 1, 1, OAK)
    model.rod(curve[0], curve[-1], 0.35, 0.35, LINEN)


def add_cloak(model: Model, stance: Stance) -> None:
    """Model a cloak as nine hanging folds that sway with the stride.

    Example:
        layer_model("cloak", 0)  # -> 180 vertices, 108 faces

    """
    for fold in range(-4, 5):
        # Every second fold hangs one unit further back.
        back = 8 + stance.stride * 2 + abs(fold) % 2
        hem = (fold * 2.6, back, stance.hip - 14 + abs(fold))
        top = (fold * 1.5, 3, stance.shoulder + 2)
        model.rod(hem, top, 2.3, 2.4, MOSS if fold % 2 else CLOAK_FOLD)


def add_fist(model: Model, hand: Vector) -> None:
    """Close the right hand around a weapon.

    Example:
        fist = Model()
        add_fist(fist, Stance(0).hand(RIGHT))
        len(fist.vertices), len(fist.faces)  # -> (50, 42)

    """
    model.ball(hand, 2.25, 2.8, 2.4, HIDE)


def weapon_axis(stance: Stance) -> Vector:
    """Give the way a one-handed weapon points, as a vector of length 1.

    Example:
        weapon_axis(Stance(0))  # -> (-0.4009, -0.3107, 0.8619)

    """
    lean = -0.31 + 0.07 * stance.stride
    return Vector((-0.40, lean, 0.86)).normalized()


def blade(length: float) -> Builder:
    """Make the function that models a sword or a dagger.

    Example:
        layer_model("sword", 0)   # -> 152 vertices, 118 faces
        layer_model("dagger", 0)  # -> 152 vertices, 118 faces, but shorter

    """

    def build(model: Model, stance: Stance) -> None:
        hand, axis = stance.hand(RIGHT), weapon_axis(stance)
        pommel, neck = hand + axis * -5, hand + axis * 4
        model.rod(pommel, neck, 0.85, 0.85, HIDE)
        model.ball(pommel, 1.4, 1.4, 1.4, BRASS)
        guard, half = hand + axis * 3, Vector((4, 0, 1))
        model.rod(guard - half, guard + half, 0.9, 0.9, BRASS)
        taper = [(0, 1.8), (0.8, 1.25), (1, 0.05)]
        model.lathe(neck, hand + axis * length, taper, EDGE, 4, 0.55)
        add_fist(model, hand)

    return build


def add_staff(model: Model, stance: Stance) -> None:
    """Model a tall staff with brass rings and a stone on top.

    Example:
        layer_model("staff", 0)  # -> 270 vertices, 222 faces

    """
    hand = stance.hand(RIGHT)
    # A staff stands nearly upright, whatever the step.
    axis = Vector((-0.12, -0.1, 1)).normalized()
    model.rod(hand + axis * -25, hand + axis * 24, 1, 1.25, OAK)
    for along in (19, 21, 23):
        model.ball(hand + axis * along, 1.7, 1.7, 1, BRASS)
    model.ball(hand + axis * 26, 2.4, 2.4, 3, STAFF_STONE)
    add_fist(model, hand)


def hafted(add_top: Callable[[Model, Vector, Vector], None]) -> Builder:
    """Make the function that models a weapon with a wooden handle.

    Add_top models the striking end. It gets the hand, and the way the handle
    points.

    Example:
        layer_model("mace", 0)  # -> 240 vertices, 168 faces

    """

    def build(model: Model, stance: Stance) -> None:
        hand, axis = stance.hand(RIGHT), weapon_axis(stance)
        model.rod(hand + axis * -6, hand + axis * 18, 1.1, 1.3, OAK)
        add_top(model, hand, axis)
        add_fist(model, hand)

    return build


def cross_head(radius: float) -> Callable[[Model, Vector, Vector], None]:
    """Make the function that models an axe's or a hammer's head.

    Example:
        layer_model("axe", 0)     # -> 82 vertices, 62 faces
        layer_model("hammer", 0)  # -> 82 vertices, 62 faces, a narrower head

    """

    def add_top(model: Model, hand: Vector, axis: Vector) -> None:
        middle, half = hand + axis * 16, Vector((4, 0, 1))
        model.bar(middle - half, middle + half, (radius, 2), STEEL, 6, 1)

    return add_top


def add_club_top(model: Model, hand: Vector, axis: Vector) -> None:
    """Thicken the end of the handle into a club.

    Example:
        layer_model("club", 0)  # -> 90 vertices, 66 faces

    """
    model.rod(hand + axis * 7, hand + axis * 18, 1.3, 3, HIDE)


def add_mace_top(model: Model, hand: Vector, axis: Vector) -> None:
    """Add a steel ball with six spikes around it.

    Example:
        layer_model("mace", 0)  # -> 240 vertices, 168 faces

    """
    spikes = 6
    middle = hand + axis * 16
    model.ball(middle, 3.5, 3.5, 4, STEEL)
    for spike in range(spikes):
        angle = spike * tau / spikes
        reach = Vector((5 * cos(angle), 5 * sin(angle), 0))
        model.rod(middle, middle + reach, 1.6, 0.1, EDGE)


# The sheet's layers, in the order src/AdventurerLayer.h repeats.
BUILDERS: dict[str, Builder] = {
    "tunic": outfit("tunic"),
    "leather": outfit("leather"),
    "chain": outfit("chain"),
    "plate": outfit("plate"),
    "robe": outfit("robe"),
    "hood": headgear("hood"),
    "helm": headgear("helm"),
    "sword": blade(25),
    "dagger": blade(12),
    "axe": hafted(cross_head(5)),
    "mace": hafted(add_mace_top),
    "staff": add_staff,
    "shield": shield(10),
    "bow": add_bow,
    "cloak": add_cloak,
    "hammer": hafted(cross_head(3)),
    "club": hafted(add_club_top),
    "buckler": shield(6.5),
    "cowl": headgear("cowl"),
    "coif": headgear("coif"),
    "boots": add_boots,
    "gloves": add_gloves,
    "belt": add_belt,
    "amulet": add_amulet,
    "crossbow": add_crossbow,
}


def layer_model(layer: str, pose: int) -> Model:
    """Model one layer in one pose.

    Example:
        crossbow = layer_model("crossbow", 0)
        len(crossbow.vertices), len(crossbow.faces)  # -> (40, 24)
        layer_model("lute", 0)                       # -> KeyError: 'lute'

    """
    model = Model()
    BUILDERS[layer](model, Stance(pose))
    return model


def paint(color: str) -> Any:
    """Give Blender's material for a colour, making it the first time.

    Example:
        paint(BRASS).name            # -> 'c1944e'
        paint(BRASS) == paint(BRASS)  # -> True

    """
    material = bpy.data.materials.get(color)
    if material is None:
        material = bpy.data.materials.new(color)
        shader = material.node_tree.nodes["Principled BSDF"].inputs
        # Blender mixes light in linear values, so undo the screen's curve.
        linear = [(value / 255) ** 2.2 for value in bytes.fromhex(color)]
        shader["Base Color"].default_value = [*linear, 1]
        shader["Metallic"].default_value = 0.58 if color in METALS else 0
        shader["Roughness"].default_value = 0.4
        shader["Specular IOR Level"].default_value = 0.18
    return material


def blender_mesh(model: Model) -> Any:
    """Turn a model into a Blender mesh, painted face by face.

    Example:
        mesh = blender_mesh(layer_model("crossbow", 0))
        [material.name for material in mesh.materials]
        # -> ['87512e', '797f81'], oak and steel

    """
    mesh = bpy.data.meshes.new("Pose")
    mesh.from_pydata(model.vertices, [], model.faces)
    slots: dict[str, int] = {}
    for face, color in zip(mesh.polygons, model.colors, strict=True):
        if color not in slots:
            slots[color] = len(slots)
            mesh.materials.append(paint(color))
        face.material_index = slots[color]
    mesh.update()
    return mesh


def prepare_scene() -> None:
    """Empty Blender, then set the camera, the lights and the picture size.

    Example:
        prepare_scene()
        bpy.context.scene.render.resolution_x  # -> 1440
        bpy.context.scene.render.resolution_y  # -> 1280

    """
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 10
    scene.cycles.use_adaptive_sampling = False
    scene.cycles.use_denoising = False
    scene.render.film_transparent = True
    scene.view_settings.view_transform = "Standard"
    scene.render.resolution_percentage = 100
    scene.render.resolution_x = POSES * SQUARE_PIXELS
    scene.render.resolution_y = FACINGS * SQUARE_PIXELS
    scene.world = bpy.data.worlds.new("Skylight")
    scene.world.color = (0.21, 0.22, 0.27)

    bpy.ops.object.camera_add(location=(0, -100, 0))
    scene.camera = bpy.context.object
    scene.camera.rotation_euler.x = pi / 2
    scene.camera.data.type = "ORTHO"
    # The width of the picture, which is its longer side.
    scene.camera.data.ortho_scale = POSES * SQUARE_UNITS
    scene.camera.data.clip_end = 200

    for direction, strength, color in SUNS:
        bpy.ops.object.light_add(type="SUN")
        sun = bpy.context.object
        aim = Vector(direction).to_track_quat("-Z", "Y")
        sun.rotation_euler = aim.to_euler()
        sun.data.energy = strength
        sun.data.angle = 0.16
        sun.data.color = color


def render_layer(layer: str) -> Path:
    """Render every pose and facing of a layer into one picture.

    Example:
        render_layer("boots")  # -> .../build/walk-boots.png, 1440 by 1280

    """
    scene = bpy.context.scene
    for pose in range(POSES):
        mesh = blender_mesh(layer_model(layer, pose))
        across = (pose - (POSES - 1) / 2) * SQUARE_UNITS
        for facing in range(FACINGS):
            down = ((FACINGS - 1) / 2 - facing) * SQUARE_UNITS - DROP
            figure = bpy.data.objects.new(layer, mesh)
            scene.collection.objects.link(figure)
            figure.matrix_world = (
                Matrix.Translation((across, 0, down))
                @ Matrix.Rotation(CAMERA_TILT, 4, "X")
                @ Matrix.Rotation(facing * tau / FACINGS, 4, "Z")
            )
    picture = PICTURES / f"walk-{layer}.png"
    scene.render.filepath = str(picture)
    bpy.ops.render.render(write_still=True)
    # The next layer starts with only the camera and the lights.
    for figure in [item for item in scene.objects if item.type == "MESH"]:
        bpy.data.objects.remove(figure, do_unlink=True)
    for mesh in list(bpy.data.meshes):
        bpy.data.meshes.remove(mesh)
    return picture


def load_picture(picture: Path) -> Array:
    """Read a picture's pixels as rows from the top, values from 0 to 1.

    Example:
        load_picture(PICTURES / "walk-boots.png").shape  # -> (1280, 1440, 4)

    """
    image = bpy.data.images.load(str(picture))
    image.colorspace_settings.name = "Non-Color"
    width, height = image.size
    pixels = np.empty(height * width * 4, dtype=np.float32)
    image.pixels.foreach_get(pixels)
    bpy.data.images.remove(image)
    # Blender stores the bottom row first.
    return pixels.reshape(height, width, 4)[::-1]


def finish_cell(drawn: Array, outline_strength: float) -> Array:
    """Shrink one drawn cell to its final size and outline it.

    Refuses a drawing that touches the cell's edge, where it would be cut off.

    Example:
        empty = np.zeros((136, 136, 4), dtype=np.float32)
        finish_cell(empty, 0.9).shape                 # -> (68, 68, 4)
        finish_cell(np.ones_like(empty), 0.9)
        # -> ValueError: the drawing touches the edge of its cell

    """
    weighted = drawn.copy()
    # Weight colour by coverage, so clear pixels do not darken the average.
    weighted[:, :, :3] *= weighted[:, :, 3:]
    blocks = (CELL_PIXELS, OVERSAMPLE, CELL_PIXELS, OVERSAMPLE, 4)
    cell: Array = weighted.reshape(blocks).mean(axis=(1, 3))
    alpha = cell[:, :, 3]
    if alpha[[0, -1], :].any() or alpha[:, [0, -1]].any():
        message = "the drawing touches the edge of its cell"
        raise ValueError(message)
    # The outline fills the clear part of every pixel beside a covered one.
    neighbours = np.maximum.reduce(
        [np.roll(alpha, step, axis) for step in (-1, 1) for axis in (0, 1)]
    )
    outline = (1 - alpha) * neighbours * outline_strength
    alpha += outline
    cell[:, :, :3] += outline[:, :, None] * OUTLINE_COLOR
    cell[:, :, :3] /= np.maximum(0.001, alpha[:, :, None])
    return cell


def layer_block(layer: str, drawn: Array) -> Array:
    """Cut a layer's picture into finished cells: poses across, facings down.

    Example:
        clear = np.zeros((1280, 1440, 4), dtype=np.float32)
        layer_block("boots", clear).shape  # -> (544, 612, 4)
        layer_block("boots", np.ones_like(clear))
        # -> ValueError: boots, pose 0, facing 0: the drawing touches the
        #    edge of its cell

    """
    strength = OUTFIT_OUTLINE if layer in OUTFITS else GEAR_OUTLINE
    size = CELL_PIXELS
    block = np.zeros((FACINGS * size, POSES * size, 4), dtype=np.float32)
    for facing in range(FACINGS):
        for pose in range(POSES):
            top = facing * SQUARE_PIXELS + CELL_MARGIN
            left = pose * SQUARE_PIXELS + CELL_MARGIN
            square = drawn[top : top + DRAWN_CELL, left : left + DRAWN_CELL]
            try:
                cell = finish_cell(square, strength)
            except ValueError as error:
                message = f"{layer}, pose {pose}, facing {facing}: {error}"
                raise ValueError(message) from error
            row, column = facing * size, pose * size
            block[row : row + size, column : column + size] = cell
    return block


def save_sheet(sheet: Array, path: Path) -> None:
    """Write the finished pixels, rows from the top, as a PNG.

    Example:
        save_sheet(np.zeros((68, 68, 4), dtype=np.float32), PICTURES / "a.png")
        # -> build/a.png, 68 by 68 clear pixels

    """
    height, width = sheet.shape[:2]
    image = bpy.data.images.new(
        path.stem, width=width, height=height, alpha=True
    )
    image.colorspace_settings.name = "Non-Color"
    image.pixels.foreach_set(sheet[::-1].flatten())
    image.filepath_raw = str(path)
    image.file_format = "PNG"
    image.save()


def main() -> None:
    """Render every layer and write the sheet once all of them are good.

    Example:
        main()  # -> assets/Characters/Adventurer.png, 25 layers

    """
    prepare_scene()
    PICTURES.mkdir(exist_ok=True)
    block_height, block_width = FACINGS * CELL_PIXELS, POSES * CELL_PIXELS
    block_rows = -(-len(BUILDERS) // LAYERS_PER_ROW)
    sheet = np.zeros(
        (block_rows * block_height, LAYERS_PER_ROW * block_width, 4),
        dtype=np.float32,
    )
    for index, layer in enumerate(BUILDERS):
        block = layer_block(layer, load_picture(render_layer(layer)))
        row, column = divmod(index, LAYERS_PER_ROW)
        top, left = row * block_height, column * block_width
        sheet[top : top + block_height, left : left + block_width] = block
    save_sheet(sheet, SHEET)


if __name__ == "__main__":
    main()
