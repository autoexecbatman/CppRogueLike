"""Draw the 64px dungeon atlas, assets/Objects/Dungeon.png, from scratch.

Needs numpy, scipy and Pillow. The seed is fixed, so a rerun writes the same
pixels. Run it from any folder; it takes no arguments:

    python tools/dungeon/generate.py
    # -> assets/Objects/Dungeon.png, 2048 by 2496: 32 columns, 39 rows

The layout the game reads, kept in src/DungeonSheet.cpp:

- rows 0-2: walls, one cell per junction in Autotile's WALL_TABLE order,
  six columns, then the same six again from new stone;
- rows 3-5: floor, three columns of edges, five sets;
- row 6: corridor, 16 variants;
- rows 7-22: water, one row per shoreline mask (north 8, east 4, south 2,
  west 1) and one column per wave frame, 16 frames;
- columns 16-31 and rows 23-38: the other quarters of the 128px wave, so four
  neighbouring cells join into one continuous surface.

Walls and floors draw their noise from one stream, so one added or moved
changes all the stone drawn after it.
"""

from itertools import pairwise
from math import tau
from pathlib import Path
from typing import Any

import numpy as np
import numpy.typing as npt
from PIL import Image
from scipy.ndimage import gaussian_filter

type Array = npt.NDArray[np.floating[Any]]

CELL_PIXELS = 64
ATLAS_COLUMNS = 32
ATLAS_ROWS = 39
SEED = 7913
FLOOR_FIRST_ROW = 3
FLOOR_SETS = 5
CORRIDOR_ROW = 6
WATER_FIRST_ROW = 7
SHORELINE_MASKS = 16
WAVE_FRAMES = 16
SHEET_PATH = Path(__file__).resolve().parents[2] / "assets/Objects/Dungeon.png"

# Pixel centres of one cell, by row and by column.
PIXEL_Y, PIXEL_X = np.mgrid[:CELL_PIXELS, :CELL_PIXELS] + 0.5

# Junction masks of the wall rows, in Autotile's WALL_TABLE order.
WALL_MASK_ROWS = [
    [6, 5, 3, 0, 7, 5],
    [10, 5, 10, 14, 15, 11],
    [12, 5, 9, 0, 13, 5],
]


def smooth_noise(rng: np.random.Generator, radius: float) -> Array:
    """Return noise blurred by a radius, wrapping at the cell's edges.

    Its values have a standard deviation of 1.

    Example:
        >>> noise = smooth_noise(np.random.default_rng(1), 2)
        >>> noise.shape, round(float(noise.std()), 6)
        ((64, 64), 1.0)

    """
    field: Array = gaussian_filter(
        rng.normal(size=PIXEL_X.shape), radius, mode="wrap"
    )
    scaled: Array = field / field.std()
    return scaled


def to_image(colour: Array) -> Image.Image:
    """Return float channels as an RGB image, clipped to 0-255.

    Example:
        >>> cell = to_image(np.full((64, 64, 3), [300.0, 90.6, -5.0]))
        >>> cell.size, cell.getpixel((0, 0))
        ((64, 64), (255, 90, 0))

    """
    return Image.fromarray(np.clip(colour, 0, 255).astype("uint8"))


def stone(
    rng: np.random.Generator,
    course_edges: list[int],
    block_width: int,
    base_light: int,
) -> Array:
    """Return the RGB of courses of stone, lit from above and the left.

    Example:
        >>> rng = np.random.default_rng(1)
        >>> dark, light = (stone(rng, [0, 64], 32, base) for base in (40, 120))
        >>> dark.shape, bool(dark.mean() < light.mean())
        ((64, 64, 3), True)

    Args:
        rng: the source of the noise.
        course_edges: the pixel rows between courses, from 0 to 64.
        block_width: about how wide each block is, in pixels.
        base_light: the brightness before noise and shading, 0-255.

    """
    grain = smooth_noise(rng, 0.4)
    veins = smooth_noise(rng, 2)
    drift = smooth_noise(rng, 6)
    warped_x = PIXEL_X + 0.42 * veins + 0.28 * grain
    warped_y = PIXEL_Y + 0.32 * smooth_noise(rng, 1.3) + 0.17 * grain
    joint_distance = np.full_like(PIXEL_X, 100)
    tone = np.zeros_like(PIXEL_X)
    for top, bottom in pairwise(course_edges):
        block_count = max(1, round(CELL_PIXELS / block_width))
        block_edges = (
            [0]
            + [
                round(CELL_PIXELS * block / block_count + rng.uniform(-5, 5))
                for block in range(1, block_count)
            ]
            + [CELL_PIXELS]
        )
        for left, right in pairwise(block_edges):
            distance_x = np.minimum(warped_x - left, right - warped_x)
            distance_y = np.minimum(warped_y - top, bottom - warped_y)
            in_block = (
                (PIXEL_X >= left)
                & (PIXEL_X < right)
                & (PIXEL_Y >= top)
                & (PIXEL_Y < bottom)
            )
            joint_distance[in_block] = np.minimum(
                np.minimum(distance_x, distance_y),
                (distance_x + distance_y - 2) * 0.7,
            )[in_block]
            tone[in_block] = rng.uniform(-9, 9)
    height = (
        np.clip((joint_distance - 0.45) / 2, 0, 1)
        + 0.04 * grain
        + 0.08 * veins
        + 0.16 * drift
    )
    # Pits: the lowest grain dips below the surface.
    height -= 0.24 * (grain < -1.85)
    slope_y, slope_x = np.gradient(height)
    light = (
        base_light
        + tone
        + grain * 4
        + veins * 3
        + drift * 5
        + slope_x * 42
        + slope_y * 58
    )
    light *= 0.43 + 0.57 * np.clip(joint_distance + 0.1, 0, 1)
    moss = np.clip(drift + veins * 0.5 - 1.45, 0, 1)
    warm: Array = light[..., None] * [1.04, 1, 0.93]
    return warm + moss[..., None] * [-16, 4, -9]


def floor(
    rng: np.random.Generator,
    edge_col: int,
    edge_row: int,
    is_corridor: bool,
) -> Image.Image:
    """Return a floor cell, darkened towards the room edges it touches.

    Example:
        >>> west = floor(np.random.default_rng(1), 0, 1, False).convert("L")
        >>> edge, middle = west.crop((0, 0, 8, 64)), west.crop((28, 0, 36, 64))
        >>> bool(np.mean(edge) < np.mean(middle))
        True

    Args:
        rng: the source of the noise.
        edge_col: 0 at the room's west wall, 2 at its east wall, or 1.
        edge_row: 0 at the room's north wall, 2 at its south wall, or 1.
        is_corridor: whether to lay the corridor's smaller, darker blocks.

    """
    split = int(rng.integers(26, 39))
    colour = stone(
        rng,
        [0, 19, 43, 64] if is_corridor else [0, split, 64],
        22 if is_corridor else 32,
        77 if is_corridor else 91,
    )
    edge_distance = np.full_like(PIXEL_X, CELL_PIXELS)
    if edge_col != 1:
        edge_distance = np.minimum(
            edge_distance,
            PIXEL_X if edge_col == 0 else CELL_PIXELS - PIXEL_X,
        )
    if edge_row != 1:
        edge_distance = np.minimum(
            edge_distance,
            PIXEL_Y if edge_row == 0 else CELL_PIXELS - PIXEL_Y,
        )
    return to_image(
        colour * (1 - 0.49 * np.exp(-edge_distance / 9))[..., None]
    )


def wall(rng: np.random.Generator, mask: int) -> Image.Image:
    """Return the wall cell for a junction mask.

    Capstones extend only towards connected neighbours. Without one to the
    south the cap stops short and shows the wall's face.

    Example:
        >>> joined, ending = (
        ...     wall(np.random.default_rng(1), mask).convert("L")
        ...     for mask in (15, 8)
        ... )
        >>> foot = (0, 56, 64, 64)
        >>> bool(np.mean(ending.crop(foot)) < np.mean(joined.crop(foot)))
        True

    Args:
        rng: the source of the noise.
        mask: the neighbours that are wall: north 8, east 4, south 2, west 1.

    """
    top = 0 if mask & 8 else 4
    bottom = CELL_PIXELS if mask & 2 else 25
    left = 0 if mask & 1 else 7
    right = CELL_PIXELS if mask & 4 else 57
    body = stone(rng, [0, 22, 37, 50, 64], 29, 86)
    body *= np.interp(
        PIXEL_Y, [0, 25, 29, 38, 56, 64], [0.5, 0.29, 0.5, 1.03, 0.74, 0.28]
    )[..., None]
    cap = stone(
        rng, [0, 25, 45, 64] if bottom == CELL_PIXELS else [0, 25, 64], 32, 129
    )
    rim = np.minimum(
        PIXEL_X - left if left else 100 + 0 * PIXEL_X,
        right - PIXEL_X if right < CELL_PIXELS else 100 + 0 * PIXEL_X,
    )
    cap += (
        np.where(rim < 3, np.where(PIXEL_X < 32, 26, -47), 0)
        + np.where(PIXEL_Y < top + 2, 24, 0)
    )[..., None]
    if bottom != CELL_PIXELS:
        cap += np.where(PIXEL_Y > 22, -47, np.where(PIXEL_Y > 20, 23, 0))[
            ..., None
        ]
    cell = np.where((PIXEL_Y < bottom)[..., None], cap, body)
    cell *= np.where((rim < 0) | (PIXEL_Y < top), 0.22, 1)[..., None]
    if mask == 0:
        cell[28:54, 19:45] *= 0.45
        cell[30:51, 21:43] *= 1.65
    return to_image(cell)


def water(
    mask: int, phase: float, quarter_x: int, quarter_y: int
) -> Image.Image:
    """Return a water cell, with a shore wherever no water joins it.

    Example:
        >>> water(7, 0.0, 0, 0).getpixel((32, 0))  # shore to the north
        (42, 43, 37)
        >>> water(15, 0.0, 0, 0).getpixel((32, 0)) == (42, 43, 37)
        False

    Args:
        mask: the neighbours that are water: north 8, east 4, south 2, west 1.
        phase: how far the wave has moved, in radians.
        quarter_x: the left or right half of the 128px wave, 0 or 1.
        quarter_y: the top or bottom half of it, 0 or 1.

    """
    angle_x = (PIXEL_X + quarter_x * CELL_PIXELS) * tau / 128
    angle_y = (PIXEL_Y + quarter_y * CELL_PIXELS) * tau / 128
    swell = np.sin(
        3 * angle_y + phase + 0.8 * np.cos(2 * angle_x - phase)
    ) + 0.53 * np.sin(5 * angle_y + 2 * angle_x - phase)
    wave = (
        7 * angle_y
        + 1.4 * np.sin(2 * angle_x + phase)
        + 0.63 * np.cos(3 * angle_x - angle_y)
        + swell
    )
    ripple = (
        np.sin(wave)
        + 0.55 * np.sin(11 * angle_y - 3 * angle_x - phase)
        + 0.36 * np.cos(5 * angle_x - 4 * angle_y + phase)
    )
    colour = np.array([27, 70, 78]) + (swell * 8 + ripple * 6)[..., None] * [
        0.55,
        1,
        1.12,
    ]
    colour += np.clip((ripple - 1.29) * 2.1, 0, 1)[..., None] * [47, 65, 64]
    colour += np.clip((np.cos(2 * wave + phase) - 0.84) * 5, 0, 1)[
        ..., None
    ] * [
        4,
        9,
        11,
    ]
    shore_distance = np.full_like(PIXEL_X, CELL_PIXELS)
    for shore_bit, distance in [
        (8, PIXEL_Y),
        (4, CELL_PIXELS - PIXEL_X),
        (2, CELL_PIXELS - PIXEL_Y),
        (1, PIXEL_X),
    ]:
        if not mask & shore_bit:
            shore_distance = np.minimum(shore_distance, distance)
    shoreline = shore_distance + 0.6 * swell + 0.55 * ripple
    colour *= np.clip(0.48 + shore_distance / 17, 0, 1)[..., None]
    colour += np.exp(-(((shoreline - 4) / 1.1) ** 2))[..., None] * [55, 90, 83]
    colour[shoreline < 1.6] = [42, 43, 37]
    return to_image(colour)


def put(atlas: Image.Image, col: int, row: int, sprite: Image.Image) -> None:
    """Paste a cell into the atlas at a column and row.

    Example:
        >>> atlas = Image.new("RGB", (128, 128))
        >>> put(atlas, 1, 0, Image.new("RGB", (64, 64), (9, 9, 9)))
        >>> atlas.getbbox()
        (64, 0, 128, 64)

    """
    atlas.paste(sprite, (col * CELL_PIXELS, row * CELL_PIXELS))


def draw_atlas() -> Image.Image:
    """Draw every cell, in the order the seed was tuned for.

    Example:
        >>> with Image.open(SHEET_PATH) as sheet:
        ...     draw_atlas().tobytes() == sheet.tobytes()
        True

    """
    rng = np.random.default_rng(SEED)
    atlas = Image.new(
        "RGBA", (ATLAS_COLUMNS * CELL_PIXELS, ATLAS_ROWS * CELL_PIXELS)
    )
    for row, masks in enumerate(WALL_MASK_ROWS):
        for col, mask in enumerate(masks * 2):
            put(atlas, col, row, wall(rng, mask))
    for row in range(3):
        for col in range(3 * FLOOR_SETS):
            cell = floor(rng, col % 3, row, False)
            put(atlas, col, FLOOR_FIRST_ROW + row, cell)
    for frame in range(WAVE_FRAMES):
        put(atlas, frame, CORRIDOR_ROW, floor(rng, 1, 1, True))
        phase = tau * frame / WAVE_FRAMES
        for mask in range(SHORELINE_MASKS):
            for quarter_x in range(2):
                for quarter_y in range(2):
                    put(
                        atlas,
                        frame + quarter_x * WAVE_FRAMES,
                        WATER_FIRST_ROW + mask + quarter_y * SHORELINE_MASKS,
                        water(mask, phase, quarter_x, quarter_y),
                    )
    return atlas


def main() -> None:
    """Draw the sheet and save it over the one the game loads.

    Example:
        main()  # -> assets/Objects/Dungeon.png, 2048 by 2496 pixels

    """
    draw_atlas().save(SHEET_PATH)


if __name__ == "__main__":
    main()
