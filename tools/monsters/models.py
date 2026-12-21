"""The monsters drawn from a description, and the shape of a sprite.

generate.py paints MONSTERS[name].description with POSES[rig] after it, and
render.py and rig.py read the size and the rig. Keep each seed: a new one
draws a different monster.

    from models import MONSTERS
    MONSTERS["goblin"].size   # -> 43
    MONSTERS["goblin"].rig    # -> "biped"

CELL_PIXELS, FRAMES and FACINGS are the sprite's shape, shared by render.py,
rig.py and pack.py. The game reads the same shape in src/BestiarySheet.cpp.
"""

from typing import NamedTuple

CELL_PIXELS = 64
FRAMES = 16
FACINGS = 8


class Monster(NamedTuple):
    """One monster: its picture seed, sprite size, body plan and prompt.

    size is the widest span of the silhouette, in pixels of a 64px cell.
    rig is one of biped, spirit, wolf, winged, cobra and jaw.

    Example:
        MONSTERS["wolf"].rig   # -> "wolf"

    """

    seed: int
    size: int
    rig: str
    description: str


MONSTERS = {
    "goblin": Monster(
        seed=73101,
        size=43,
        rig="biped",
        description=(
            "Small wiry olive green goblin scavenger, big pointed ears, long "
            "hooked nose, needle teeth, ochre eyes, ragged mustard hood, "
            "patchwork leather jerkin, rust red scarf, dirty foot wraps, "
            "little rusted knife in right hand."
        ),
    ),
    "kobold": Monster(
        seed=73102,
        size=40,
        rig="biped",
        description=(
            "Short sly rust red scaly reptilian kobold, long doglike muzzle "
            "and little bone horns, golden eyes, wiry limbs, sturdy clawed "
            "feet, dark hide vest, wrapped belt, short curved tail behind him."
        ),
    ),
    "orc": Monster(
        seed=73103,
        size=55,
        rig="biped",
        description=(
            "Stocky tusked muscular moss green orc warrior, flat broad nose, "
            "fierce red eyes, shaved head, iron pauldrons, red sash and "
            "battered mail hauberk. Thick iron chopper held low."
        ),
    ),
    "hobgoblin": Monster(
        seed=73104,
        size=53,
        rig="biped",
        description=(
            "Regimented orange skinned hobgoblin veteran, pointed ears, "
            "severe square face with blue nose, blackened iron conical "
            "helmet, scarlet lamellar armor, polished boots, short sword held "
            "low."
        ),
    ),
    "gnoll": Monster(
        seed=73105,
        size=59,
        rig="biped",
        description=(
            "Towering spotted hyena headed gnoll raider, snarling canine "
            "muzzle, rounded ears, ochre mane, bent hocks and clawed feet, "
            "scavenged chainmail shirt, thick bark brown leather harness, "
            "bone charms."
        ),
    ),
    "bugbear": Monster(
        seed=73106,
        size=58,
        rig="biped",
        description=(
            "Hulking hairy bugbear goblinoid with a broad tawny muzzle and "
            "jutting tusks, big pointed ears, shaggy chestnut fur, battered "
            "blue leather vest, spiked iron bracers and heavy studded belt."
        ),
    ),
    "troll": Monster(
        seed=73107,
        size=60,
        rig="biped",
        description=(
            "Tall hunched lanky swamp troll, warty dark green skin, hook "
            "nose, yellow staring eyes, black wiry hair, elongated sinewy "
            "forearms hanging to the knees, great ivory hooked claws, "
            "shredded brown hide kilt."
        ),
    ),
    "ogre": Monster(
        seed=73108,
        size=59,
        rig="biped",
        description=(
            "Massive ugly potbellied ogre, wide crooked jaw, bald head, "
            "yellow ochre skin, small ears, thick forearms, filthy stained "
            "hide apron and huge iron shackles on wrists, heavy wooden cudgel."
        ),
    ),
    "hill_giant": Monster(
        seed=73109,
        size=60,
        rig="biped",
        description=(
            "Huge shaggy hill giant, thick wild auburn beard, long tangled "
            "hair, huge brow ridge, crude fur tunic with sewn hides and stone "
            "belt buckle, tree trunk club in one fist, broad bare feet."
        ),
    ),
    "skeleton": Monster(
        seed=73110,
        size=53,
        rig="biped",
        description=(
            "Animated human skeleton sentinel, dry yellowed ivory bones, "
            "intact skull and visible ribs, tiny amber fire in empty eye "
            "sockets, scraps of rusted armor, torn faded blue waist cloth, "
            "short iron sword held low."
        ),
    ),
    "zombie": Monster(
        seed=73111,
        size=53,
        rig="biped",
        description=(
            "Shambling undead peasant zombie, sallow putrid grey green face, "
            "missing teeth, milky eyes, torn faded blue tunic and ragged "
            "hose, bare feet, drooping clawed hands, crooked posture."
        ),
    ),
    "ghoul": Monster(
        seed=73112,
        size=54,
        rig="biped",
        description=(
            "Gaunt hunched grave ghoul, pallid blue grey leathery skin, long "
            "pointed ears, open jaw with jagged teeth and a long dark crimson "
            "tongue, clawed fingers, ragged burgundy trousers."
        ),
    ),
    "wight": Monster(
        seed=73113,
        size=55,
        rig="biped",
        description=(
            "Ancient undead barrow knight, corpse grey sunken face with cold "
            "blue glowing eyes, tarnished bronze scale armor, iron nasal "
            "helm, pale fur collar, torn dark green mantle and clawed "
            "gauntlets."
        ),
    ),
    "vampire": Monster(
        seed=73114,
        size=56,
        rig="biped",
        description=(
            "Aristocratic male vampire lord, alabaster white face, high black "
            "swept hair, bared fangs, high collar dark crimson lined cape, "
            "black velvet doublet with tarnished gold fastenings, black "
            "riding boots."
        ),
    ),
    "lich": Monster(
        seed=73115,
        size=58,
        rig="biped",
        description=(
            "Ancient undead sorcerer lich, ivory skull with violet burning "
            "eye sockets, tall corroded gold crown, layered tattered imperial "
            "purple robes with gold trim, heavy jeweled collar and skeletal "
            "hands."
        ),
    ),
    "wraith": Monster(
        seed=73116,
        size=57,
        rig="spirit",
        description=(
            "Spectral wraith, hovering hooded figure with shadowed empty "
            "face, two icy cyan eyes, tattered pale slate blue burial robes "
            "with flowing ragged hem tapering into a single ghostly wisp, "
            "skeletal hands."
        ),
    ),
    "shadow": Monster(
        seed=73117,
        size=54,
        rig="spirit",
        description=(
            "Living shadow, gaunt faceless soot black humanoid silhouette "
            "with tiny violet eyes, smoky indigo edges, elongated taloned "
            "hands, an indistinct trailing wisp instead of legs, dark "
            "material fully opaque."
        ),
    ),
    "archer": Monster(
        seed=73118,
        size=54,
        rig="biped",
        description=(
            "Human dungeon archer, lean hardened man wearing a dark forest "
            "green hood and weathered chestnut leather brigandine, quiver of "
            "arrows over his shoulder, bracers, sturdy boots, short wooden "
            "bow at his side."
        ),
    ),
    "mage": Monster(
        seed=73119,
        size=56,
        rig="biped",
        description=(
            "Human battle mage, weatherbeaten elderly face, long grey beard, "
            "faded cobalt blue pointed cap and layered midnight blue "
            "traveling robes, copper embroidery, belt with scrolls and "
            "alchemy pouches, bare hands."
        ),
    ),
    "shopkeeper": Monster(
        seed=73120,
        size=52,
        rig="biped",
        description=(
            "Friendly stout medieval merchant, smiling adult man with bushy "
            "moustache, burgundy wool cap, cream linen sleeves, ochre leather "
            "apron and broad belt with overflowing coin pouch, sturdy brown "
            "shoes."
        ),
    ),
    "dungeon_jailer": Monster(
        seed=73121,
        size=55,
        rig="biped",
        description=(
            "Brutish living human prison guard, ruddy weathered flesh face "
            "with heavy dark stubble and a pale scar across one cheek, "
            "bareheaded with short greasy black hair, dirty ochre gambeson, "
            "grimy leather apron, heavy iron key ring on belt, holding a "
            "stout truncheon."
        ),
    ),
    "dungeon_warden": Monster(
        seed=73122,
        size=58,
        rig="biped",
        description=(
            "Imposing human captain of a dungeon prison, stern bearded face "
            "under open iron sallet, ornate blackened plate armor with brass "
            "edges, dark red tabard with prison tower emblem and heavy "
            "gauntlets."
        ),
    ),
    "medusa": Monster(
        seed=73123,
        size=55,
        rig="biped",
        description=(
            "Adult female gorgon with a mass of thick coiling green snakes "
            "instead of hair, furious gold eyes, olive scaled face, antique "
            "bronze cuirass over full length emerald Greek gown, long skirt "
            "and sandals."
        ),
    ),
    "golem_stone": Monster(
        seed=73124,
        size=60,
        rig="biped",
        description=(
            "Massive stone guardian golem, broad angular humanoid statue of "
            "cracked ancient granite blocks, square head with glowing amber "
            "slit eyes, moss in seams, giant squared fists and deeply carved "
            "runic chest."
        ),
    ),
    "werewolf": Monster(
        seed=73125,
        size=58,
        rig="biped",
        description=(
            "Bipedal werewolf in beast form, tall muscular wolf headed beast, "
            "silver charcoal shaggy fur, snarling raised muzzle, sharp white "
            "teeth, pointed ears, amber eyes, clawed hands, tattered leather "
            "trousers, wolf feet."
        ),
    ),
    "wolf": Monster(
        seed=73126,
        size=47,
        rig="wolf",
        description=(
            "Lean dungeon wolf, coarse grey and dun guard hairs, thick cream "
            "ruff, erect ears, yellow eyes, long bushy tail and bared white "
            "teeth."
        ),
    ),
    "fire_wolf": Monster(
        seed=73127,
        size=54,
        rig="wolf",
        description=(
            "Large black wolf with sooty black fur, a thick shaggy rust "
            "orange mane on its neck and shoulders, glowing red eyes, grey "
            "paws, a long bushy dark red tail and a snarling jaw."
        ),
    ),
    "ice_wolf": Monster(
        seed=73128,
        size=58,
        rig="wolf",
        description=(
            "Huge arctic winter wolf with a shaggy mane of snowy white fur, "
            "blue grey shadows, icicle-like tufts on its back, piercing "
            "crystal blue eyes, long white tail and dark blue muzzle."
        ),
    ),
    "giant_snake": Monster(
        seed=73129,
        size=56,
        rig="cobra",
        description=(
            "One enormous coiled serpent, heavy olive and gold patterned "
            "scales, raised king cobra head with spread hood, snarling mouth "
            "with two fangs, its long thick body coiled in loose loops "
            "beneath it with nothing under the coils, no pedestal, no stand. "
            "Straight front view."
        ),
    ),
    "mimic": Monster(
        seed=73130,
        size=52,
        rig="jaw",
        description=(
            "A single monstrous treasure chest mimic, squat box of weathered "
            "oak and thick iron bands, half-open hinged lid, gaping "
            "horizontal mouth lined with triangular ivory teeth, red fleshy "
            "tongue protruding forward. Frontal view, symmetrical."
        ),
    ),
    "harpy": Monster(
        seed=73131,
        size=59,
        rig="winged",
        description=(
            "Adult female harpy with wild copper hair, fierce weathered face, "
            "fully clothed in dark leather cuirass and thick brown plumage, "
            "two broad tawny eagle wings in place of arms, two strong yellow "
            "bird talons."
        ),
    ),
    "gargoyle": Monster(
        seed=73132,
        size=58,
        rig="winged",
        description=(
            "Crouching living stone gargoyle, horned bulldog face, massive "
            "clawed hands, muscular grey basalt body, short powerful bat "
            "wings behind its shoulders, cracked and mossy stone, glowing "
            "amber eyes."
        ),
    ),
    "pit_fiend": Monster(
        seed=73133,
        size=60,
        rig="winged",
        description=(
            "Huge muscular crimson horned devil, great curved black ram "
            "horns, yellow eyes, black iron armor, powerful scarlet bat "
            "wings, two clawed arms and cloven hooves, thick pointed tail."
        ),
    ),
    "wyvern": Monster(
        seed=73134,
        size=60,
        rig="winged",
        description=(
            "Two-legged olive green wyvern, crocodilian horned head, open "
            "mouth with teeth, copper leathery wings in place of arms, heavy "
            "clawed hind feet, barbed tail curving to the side."
        ),
    ),
    "dragon": Monster(
        seed=73135,
        size=60,
        rig="winged",
        description=(
            "Old red dragon standing on four clawed legs, proud upright "
            "horned head with long snout, massive rust red scaled chest, "
            "golden belly plates, two great dark scarlet leathery wings swept "
            "upwards and thick tail curled beside hind feet."
        ),
    ),
    "chimera": Monster(
        seed=73236,
        size=60,
        rig="winged",
        description=(
            "Mythological chimera with a muscular tawny lion body, four paws, "
            "three distinct adjacent heads facing forward: a snarling maned "
            "lion flanked by a horned goat and green dragon. Pair of raised "
            "dark brown dragon wings."
        ),
    ),
}

# The stance each body plan is painted in, added to the description.
POSES = {
    "biped": (
        " Upright, straight front view, symmetrical ready stance, arms "
        "lowered and angled away from the torso, hands beside hips, visible "
        "gaps between limbs, feet apart. Full length from head to toes."
    ),
    "spirit": (
        " Floating upright, straight front view, arms spread slightly, clear "
        "space between arms and torso."
    ),
    "wolf": (
        " Four-legged animal in strict side profile facing LEFT, head on the "
        "left and tail extended to the right, standing on all four paws with "
        "separated legs."
    ),
    "winged": (
        " Facing directly forward, centered, both wings half spread in a wide "
        "raised V, both wingtips and feet visible, clearly separated limbs."
    ),
    "cobra": "",
    "jaw": "",
}
