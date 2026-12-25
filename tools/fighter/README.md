# Fighter sprites

These scripts turn one 3D fighter into the small pictures the game draws: the
man standing, walking, striking, shooting and casting, seen from eight sides.
The scripts use no AI model: Blender poses the same figure and takes the
pictures. The figure himself was made once, with AI tools.

## Words used here

| Word | What it means | Example |
|---|---|---|
| Figure | The 3D man, with bones inside. He is 1.8 metres tall. | `Armed-Fighter.blend` |
| Sheet | One big picture that holds many small ones. The game loads this. | `HumanFighterCast.png` |
| Cell | One small picture in a sheet: 128 or 96 pixels square. | the figure is about 58 pixels tall in both |
| Facing | One of the 8 directions he can look. | south, southeast, east ... |
| Bank | Eight rows of a sheet, one row for each facing, all with the same things in hand. | sword and shield |
| Column | One pose: 0 stands, 1 to 8 walk, 9 to 14 strike. | column 11 is the third strike pose |
| Strip | One pose from all 8 facings, side by side. | `HumanFighterCast-0-3.png`, 1024 by 128 pixels |
| Socket | The point in a hand that a weapon hangs from. | "Long sword" in the right hand |
| Cut-out | A picture of a weapon alone, with the parts behind the body missing. | every cell of `HumanFighterOffHand.png` |

## Making the sheets

Run everything from the repository root. `blender` must be on PATH.

**Before the first time,** copy `Armed-Fighter.blend` from this folder to
`build/human-fighter/equipment`. Make that folder if it is missing. The commands
open the copy there. The file in this folder is the original, so if you change
the figure in Blender, copy it back here. Blender saves paths from your computer
in the file, so take them out before you commit it.

**1. Fit the plate mail.** Needed the first time, and after changing the figure
or `fit_plate.py`.

    blender -b build/human-fighter/equipment/Armed-Fighter.blend --python-exit-code 1 -P tools/fighter/fit_plate.py

This makes `Plate-Fighter.blend` in the same folder. It stops if a plate would
cut into the sword or the shield while he moves.

**2. Render the sheets.** Once for each armour:

    blender -b build/human-fighter/equipment/Armed-Fighter.blend --python-exit-code 1 -P tools/fighter/export_human.py
    blender -b build/human-fighter/equipment/Plate-Fighter.blend --python-exit-code 1 -P tools/fighter/export_human.py

The first makes the six `HumanFighter` sheets in `assets/Characters`, the
second the six `HumanPlate` sheets. To render only some, name them at the end:

    ... -P tools/fighter/export_human.py -- Cast OffHand

A wrong name stops it and lists the right ones: Swords, Cast, Hafted, SideArms,
TwoHanded, OffHand. Swords is the plain one, saved as `HumanFighter.png`.

The same scripts and the same figure always give exactly the same pictures. To
check a change that should not show, render again and compare the pixels.

## The files

| File | What it does |
|---|---|
| `Armed-Fighter.blend` | The figure, with his sword and shield. About 18 MB. |
| `export_human.py` | Renders the sheets. Its opening text lists what every bank holds. |
| `fit_plate.py` | Builds the plate mail on the figure. |
| `poses.py` | Moves an arm so that its palm reaches a point. |
| `stances.py` | The poses for a staff, great sword and great axe. |
| `archery.py` | The bow, the quiver, and the bow shot. |
| `shots.py` | The crossbow and sling shots. |
| `casting.py` | The spell, with its light. |
| `hafted.py` | The one-handed axe and mace. |
| `weapons.py` | The other weapons. |
| `meshes.py` | Builds a 3D shape from pipes, blades and plates. |

## Example: adding a spear

1. In `weapons.py`, write `def spear(builder)` beside `staff`, and add it to
   `MODELS`.
2. In `stances.py`, add a `"spear"` entry to `STANCES`: where the right palm
   goes and which way the shaft points, once for carrying and six times for the
   strike. A pose where the left hand cannot reach the shaft stops the render
   and says by how much.
3. In `export_human.py`, add `"spear"` to `kinds` in `export_two_handed`. It
   gets a new bank, and the shots move down one. That makes the sheet 5120
   pixels tall, and some old graphics cards stop at 4096.
4. The game picks a bank by the item's class, and it has no spear class yet.
   Add `SPEAR` to `ItemClass` in `src/ItemClassification.h`, with its record.
   Then, in `src/FighterSheet.cpp`, give it a bank and a case in
   `held_weapon_bank`, and move `SHOT_BANK`. Change the same numbers in
   `tests/Systems/FighterSheetTest.cpp`.
5. Render TwoHanded for both armours, and look at the result.

If you move a hand at the moment a shot leaves it, change the matching
`HandPosition` in `src/PlayerMotion.cpp`. The game starts the arrow there.

## What is not in the repository

`Plate-Fighter.blend`, the figure in plate mail. Step 1 makes it from
`Armed-Fighter.blend`.
