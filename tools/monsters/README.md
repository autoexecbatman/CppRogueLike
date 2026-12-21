# Monster sprites

These scripts turn a written description of a monster into the moving picture the
game draws. For example, this line about the goblin

    "Small wiry olive green goblin scavenger, big pointed ears, long hooked nose ..."

becomes a painting, then a 3D model, then 128 small pictures of a goblin
breathing, seen from eight sides.

## Words used here

| Word | What it means | Example |
|---|---|---|
| Prompt | The text that tells the painting model what to draw. | "Lean dungeon wolf, coarse grey and dun guard hairs ..." |
| Seed | A number that picks one result out of the many a prompt can give. The same prompt and seed paint the same picture. | the goblin's is `73101` |
| ComfyUI | The program that runs the AI models. It listens at `http://127.0.0.1:8196`, on this computer only. | |
| Graph | A recipe ComfyUI follows, saved as a file. | `qwen.json` paints, `pixal.json` builds the mesh |
| Mesh | A 3D model: a painted surface with no bones. | `goblin.glb` |
| Rig | The bones put inside a mesh so that it can move. | the goblin has a spine, a head and two arms |
| Body plan | Which set of bones a monster gets. | `biped` for the goblin, `wolf` for the wolf |
| Cell | One 64 by 64 pixel square, holding one small picture. | |
| Frame | One moment of the movement. There are 16, played 12 a second. | |
| Facing | One of the 8 directions a monster can look. | south, southeast, east ... |
| Strip | One frame from all 8 facings, side by side. | `goblin/pose0001.png`, 512 by 64 pixels |
| Block | All the cells of one monster: 16 frames across, 8 facings down. | the goblin's starts at column 48, row 8 |
| Sheet | The one big picture that holds every block. The game loads this. | |

## The three steps, following the goblin

Run everything from the repository root.

**1. Paint it and build the mesh.** This is the only step that needs ComfyUI.

    python tools/monsters/generate.py goblin

This makes `goblin.png`, the painting, and `goblin.glb`, the mesh, in
`build/monsters`. Look at both before going on. A file that already exists is
kept, not made again. Without a name it does every monster.

**2. Add the bones and render the strips.**

    blender -b --python-exit-code 1 -P tools/monsters/render.py -- goblin

This makes `build/monsters/goblin/pose0001.png` to `pose0016.png`, and
`goblin.blend`, which you can open in Blender to see the bones. It needs a name,
and stops if you give none. To do several, list them: `-- goblin orc troll`.

**3. Pack every monster into the sheet.**

    python tools/monsters/pack.py

It prints where each block starts, by column and row, then the sheet's size:

    spider_small at 0 0
    spider_weaver at 16 0
    ...
    43 monsters, 4096 x 5632

It always packs all the monsters, so every one of them needs its strips. The
sheet is written to `SHEET_PATH`, set at the top of `pack.py`.

## What you need

- **Python**, with Pillow installed.
- **Blender 5.3.** `blender` must be on PATH. To check, run `blender --version`.
- **ComfyUI** on port 8196, with `build/monsters` as both its input folder and
  its output folder.
- **The AI model files** that the graphs load:
  - for `qwen.json`: `qwen_image_fp8_e4m3fn`, `qwen_2.5_vl_7b_fp8_scaled`,
    `qwen_image_vae`
  - for `pixal.json`: `pixal3d_int8_convrot`, `trellis_2_shape_vae_bf16`,
    `trellis_2_texture_vae_bf16`, `dino_v3_L_naf_fp32`,
    `moge_2_vitl_normal_fp16`, `birefnet`

## Example: draw a new monster

Say the game has a new monster, a minotaur, that has no sprite yet. It must
already have its `MonsterId` in the code and its record in
`data/content/monsters.json`. These steps only give it a picture.

**1. Describe it.** Add an entry to `MONSTERS` in `models.py`:

    "minotaur": Monster(
        seed=73301,      # any number no other monster uses
        size=59,         # widest span in its 64-pixel cell; the goblin is 43
        rig="biped",     # its body plan, from the table below
        description=(
            "Towering bull headed minotaur, shaggy dark brown fur, brass nose "
            "ring, heavy curved horns, leather loincloth, iron bracers."
        ),
    ),

Describe only the monster. `generate.py` adds the painting style, the white
background and, for most body plans, the pose.

**2. Give it a block.** A block starts at column 0, 16, 32 or 48, and at a row
that is a multiple of 8. Pick a start that `pack.py` did not print, and put it in
the monster's record. `74` is the number of the monster sheet:

    "tile": { "col": 48, "row": 80, "sheet": 74 }

`pack.py` stops if another monster already has that block.

**3. Run the three steps** with `minotaur` as the name.

## Body plans

| Body plan | How the picture must look | What moves | Example |
|---|---|---|---|
| `biped` | standing, from the front | spine, head, arms | goblin |
| `spirit` | floating, from the front | the same, and the hem of its robe | wraith |
| `winged` | from the front, wings half open | spine, head, wings | dragon |
| `wolf` | from the side, facing left | neck, chest, tail | fire wolf |
| `cobra` | from the front, on its coils | neck, hood | giant snake |
| `jaw` | from the front, on a flat base | the lid | mimic |

`generate.py` adds the pose to the prompt for the first four. For `cobra` and
`jaw`, describe the pose in the prompt yourself.

The bat, rats, spiders and centipede have body plans of their own, listed in
`ANIMAL_PLANS` in `rig.py`. Their prompts are in `ANIMALS` in `generate.py`, and
their sizes in `ANIMAL_SIZES` in `render.py`.

## Example: redraw the goblin

1. Change its prompt or its seed in `models.py`.
2. Move `goblin.png` and `goblin.glb` out of `build/monsters`. If they stay, step
   1 keeps the old ones.
3. Run the three steps again.

## Known traps

- **ComfyUI remembers what it has drawn.** If you delete `goblin.png` and run the
  same prompt and seed again, it names the deleted file instead of painting. Make
  it forget first, in Git Bash:

      curl -X POST http://127.0.0.1:8196/free -H "Content-Type: application/json" -d '{"free_memory": true}'

- **The centipede's prompt and picture disagree.** The prompt asks for the head at
  the bottom, but the picture we kept has it at the top, and `render.py` expects
  the top. After a redraw, check which way it faces.
- **Some words draw the wrong thing.** "Skullcap" drew a skull for a face, "hell
  hound" and "ember" drew flames, and "coils forming a round base" drew a wooden
  pedestal.
