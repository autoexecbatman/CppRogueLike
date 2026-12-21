"""Pack the rendered monster strips into DawnLike/Characters/Bestiary.png.

Run it from anywhere, after render.py:

    python tools/monsters/pack.py
    # -> one line per monster, then "43 monsters, 4096 x 5632"

Every record in monsters.json on SHEET_BESTIARY names the top-left cell of its
block. A block is sixteen frames across and eight facings down, so its column
is a multiple of 16 and its row a multiple of 8. The sheet is sized to hold the
furthest block. Pixels are copied, never scaled. The run stops on a missing
strip, a block off the grid, two monsters in one block, a sprite that touches
its cell's edge, an empty cell, or a monster whose frames are not all
different. The sheet is written only after every check has passed.
"""

import json
import re
from pathlib import Path
from typing import Any

from PIL import Image

from models import CELL_PIXELS, FACINGS, FRAMES

ROOT = Path(__file__).resolve().parents[2]
STRIPS = ROOT / "build/monsters"
SHEET_PATH = ROOT / "DawnLike/Characters/Bestiary.png"
RECORDS_PATH = ROOT / "data/content/monsters.json"
SHEET_ENUM_PATH = ROOT / "src/TileRef.h"
# Alpha at or below this is the shadow's faint rim.
FAINTEST_ALPHA = 12


def sheet_number(name: str) -> int:
    """Return the number TileSheet gives a sheet, its place in the enum.

    Example:
        sheet_number("SHEET_BESTIARY")   # -> 74
        sheet_number("SHEET_NOWHERE")    # raises ValueError

    """
    source = SHEET_ENUM_PATH.read_text(encoding="utf-8")
    body = source.split("enum class TileSheet", 1)[1].split("};", 1)[0]
    entries = re.findall(r"^\s*(SHEET_\w+)\b", body, re.MULTILINE)
    return entries.index(name)


def blocks_by_corner(
    records: dict[str, Any], sheet: int
) -> dict[tuple[int, int], str]:
    """Key each monster on the sheet by its block's column and row.

    Raises ValueError for a block off the grid, a block two monsters share, or
    a sheet with no monster.

    Example:
        blocks_by_corner(records, 74)[(0, 0)]   # -> "spider_small"

    """
    blocks: dict[tuple[int, int], str] = {}
    for name, record in records.items():
        tile = record["tile"]
        if tile["sheet"] != sheet:
            continue
        corner = (tile["col"], tile["row"])
        if corner[0] % FRAMES or corner[1] % FACINGS:
            raise ValueError(f"{name} is off the grid of blocks, at {corner}")
        if corner in blocks:
            raise ValueError(f"{name} and {blocks[corner]} share {corner}")
        blocks[corner] = name
    if not blocks:
        raise ValueError(f"no monster is on sheet {sheet}")
    return blocks


def check_cell(cell: Image.Image, place: str) -> None:
    """Raise ValueError, naming the place, unless a sprite fits in the cell.

    Example:
        check_cell(cell, "bat, pose 1, facing 0")
        # raises "bat, pose 1, facing 0: the cell is empty"

    """
    solid = cell.getchannel("A").point(
        lambda alpha: 255 if alpha > FAINTEST_ALPHA else 0
    )
    box = solid.getbbox()
    if box is None:
        raise ValueError(f"{place}: the cell is empty")
    left, top, right, bottom = box
    if min(left, top, CELL_PIXELS - right, CELL_PIXELS - bottom) <= 0:
        raise ValueError(f"{place}: the sprite touches the edge")


def paste_monster(
    atlas: Image.Image, name: str, corner: tuple[int, int]
) -> None:
    """Copy one monster's sixteen strips into its block of the atlas.

    Raises ValueError naming the monster when a strip is the wrong size, a
    sprite is missing or touches an edge, or a frame repeats.

    Example:
        paste_monster(atlas, "bat", (16, 8))   # fills columns 16-31, rows 8-15

    """
    first_column, first_row = corner
    poses = set()
    for frame in range(FRAMES):
        with Image.open(STRIPS / name / f"pose{frame + 1:04}.png") as strip:
            if strip.size != (FACINGS * CELL_PIXELS, CELL_PIXELS):
                raise ValueError(f"{name} has a strip of {strip.size}")
            poses.add(strip.tobytes())
            for facing in range(FACINGS):
                left = facing * CELL_PIXELS
                cell = strip.crop((left, 0, left + CELL_PIXELS, CELL_PIXELS))
                check_cell(cell, f"{name}, pose {frame + 1}, facing {facing}")
                column = first_column + frame
                row = first_row + facing
                atlas.paste(cell, (column * CELL_PIXELS, row * CELL_PIXELS))
    if len(poses) != FRAMES:
        raise ValueError(f"{name} repeats a frame")


def main() -> None:
    """Pack every monster and write the sheet.

    Example:
        main()   # prints "43 monsters, 4096 x 5632" last

    """
    records = json.loads(RECORDS_PATH.read_text(encoding="utf-8"))
    blocks = blocks_by_corner(records, sheet_number("SHEET_BESTIARY"))
    columns = max(column for column, _ in blocks) + FRAMES
    rows = max(row for _, row in blocks) + FACINGS
    atlas = Image.new("RGBA", (columns * CELL_PIXELS, rows * CELL_PIXELS))
    for corner in sorted(blocks, key=lambda place: (place[1], place[0])):
        paste_monster(atlas, blocks[corner], corner)
        print(blocks[corner], "at", *corner)
    atlas.save(SHEET_PATH)
    print(f"{len(blocks)} monsters, {atlas.width} x {atlas.height}")


if __name__ == "__main__":
    main()
