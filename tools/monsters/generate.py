"""Paint each monster and build its mesh on a local ComfyUI.

Needs ComfyUI listening on port 8196 with build/monsters as its input and
output folder. Name monsters to do only those; the rest are left alone, and so
is any picture or mesh that already exists:

    python tools/monsters/generate.py              # every monster
    python tools/monsters/generate.py goblin orc   # only these two
    # -> build/monsters/goblin.png, then build/monsters/goblin.glb

qwen.json paints the picture from the prompt, and pixal.json turns the picture
into a painted mesh. Each graph is written beside its result, as
goblin-png.json and goblin-glb.json, so a run can be repeated. The run stops
when a graph fails or ComfyUI loses it.
"""

import json
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any, NamedTuple

from models import MONSTERS, POSES

# A graph, or an answer of ComfyUI's, as parsed from JSON.
type Json = dict[str, Any]

HERE = Path(__file__).resolve().parent
OUTPUT = HERE.parents[1] / "build/monsters"
COMFYUI_URL = "http://127.0.0.1:8196/"
REQUEST_SECONDS = 90
POLL_SECONDS = 2
ERROR_CHARACTERS = 1400

# The graphs' node numbers, as ComfyUI exported them.
PAINT_PROMPT, PAINT_NEGATIVE, PAINT_SIZE = "4", "5", "6"
PAINT_SAMPLER, PAINT_SAVE = "8", "10"
MESH_IMAGE, MESH_SAVE = "122", "322"

STYLE = (
    "One complete creature painted for a gritty old school tabletop fantasy "
    "roleplaying manual. Hand painted gouache and fine dark ink, rich "
    "shadows, worn tactile materials, subdued earth pigments. "
)
FRAMING = (
    " Whole creature centered with white space on all sides. Orthographic "
    "model reference. Soft diffuse daylight. Solid white background, no "
    "shadow."
)
SPIDER = (
    " A menacing spider facing the viewer, high three-quarter view from "
    "above, symmetric, eight separate thick jointed legs spread wide, four on "
    "each side with clear white gaps, crouched, fully visible, two curved "
    "fangs and small bright red eyes. "
)
RAT = (
    " A feral dungeon rat standing on four sturdy legs, facing left in side "
    "profile, sharp snout and incisors, pink ears, beady red eye. Long thick "
    "naked tail stretched to the right in a gentle curve, separated from its "
    "body. "
)
ANIMAL_NEGATIVE = (
    "text, border, watermark, scenery, ground, cast shadow, humans, "
    "equipment, illustration frame, cartoon, anime, plastic, extra heads, "
    "multiple creatures, cropped limbs, overlapping legs"
)
MONSTER_NEGATIVE = (
    "text, border, watermark, lettering, scenery, ground, cast shadow, "
    "illustration frame, cartoon, anime, plastic, multiple creatures, cropped "
    "limbs, overlapping legs, extra arms"
)
PORTRAIT = (768, 1152)
LANDSCAPE = (1152, 768)
SQUARE = (960, 960)
# A body plan missing here is painted square.
RIG_SIZES = {"biped": PORTRAIT, "spirit": PORTRAIT, "wolf": LANDSCAPE}


class Picture(NamedTuple):
    """What the paint graph needs for one monster: prompt, seed and size."""

    description: str
    negative: str
    seed: int
    size: tuple[int, int]


# The animals, whose body plans rig.py builds by name.
ANIMALS = {
    "bat": Picture(
        "A fierce large cave bat in flight facing the viewer, straight front "
        "view, both broad leathery wings spread wide horizontally, scalloped "
        "edges, dark rusty red translucent membranes with pale raised finger "
        "bones, thick brown fur, two pointed ears, bright eyes, snarling with "
        "ivory fangs, tiny clawed feet.",
        ANIMAL_NEGATIVE,
        71201,
        LANDSCAPE,
    ),
    "spider_giant": Picture(
        "A huge black widow with a bulky black abdomen with vivid crimson "
        "chevron markings, charcoal brown hairy legs with ruddy knee "
        "plates." + SPIDER,
        ANIMAL_NEGATIVE,
        71202,
        LANDSCAPE,
    ),
    "giant_rat": Picture(
        "Huge muscular scarred charcoal grey fur, bristly raised hackles and "
        "ragged ears." + RAT,
        ANIMAL_NEGATIVE,
        71203,
        LANDSCAPE,
    ),
    "giant_centipede": Picture(
        "Natural history plate of a real Scolopendra gigantea, a giant "
        "Amazonian centipede. Glossy flattened dark copper segmented wormlike "
        "body with twenty identical pairs of yellow hooked legs, one pair per "
        "segment all the way along the entire body, amber head with thin "
        "feelers at the bottom, rear legs at the top. Straight vertical "
        "specimen photographed directly from above.",
        ANIMAL_NEGATIVE + ", scorpion, pincers, stinger, claws",
        71274,
        PORTRAIT,
    ),
    "spider_small": Picture(
        "A hairy golden brown tarantula with dense ocher hairs and broad dark "
        "bands on the legs." + SPIDER,
        ANIMAL_NEGATIVE,
        71205,
        LANDSCAPE,
    ),
    "spider_weaver": Picture(
        "A sinister orb weaver with a round ivory abdomen with black "
        "intricate skull markings and purple-black banded legs." + SPIDER,
        ANIMAL_NEGATIVE,
        71206,
        LANDSCAPE,
    ),
    "rat": Picture(
        "Small lean brown sewer rat with tawny cinnamon fur, pale belly and "
        "whiskers." + RAT,
        ANIMAL_NEGATIVE,
        71207,
        LANDSCAPE,
    ),
}


def all_pictures() -> dict[str, Picture]:
    """Return every monster's picture: the animals, then those of models.py.

    Example:
        all_pictures()["goblin"].size   # -> (768, 1152)
        len(all_pictures())             # -> 43

    """
    pictures = dict(ANIMALS)
    for name, monster in MONSTERS.items():
        pictures[name] = Picture(
            monster.description + POSES[monster.rig],
            MONSTER_NEGATIVE,
            monster.seed,
            RIG_SIZES.get(monster.rig, SQUARE),
        )
    return pictures


def paint_graph(name: str, picture: Picture) -> Json:
    """Build the Qwen graph that paints one monster.

    Example:
        paint_graph("bat", ANIMALS["bat"])["8"]["inputs"]["seed"]   # -> 71201

    """
    graph: Json = json.loads((HERE / "qwen.json").read_text(encoding="utf-8"))
    graph[PAINT_PROMPT]["inputs"]["text"] = (
        STYLE + picture.description + FRAMING
    )
    graph[PAINT_NEGATIVE]["inputs"]["text"] = picture.negative
    width, height = picture.size
    graph[PAINT_SIZE]["inputs"].update(width=width, height=height)
    graph[PAINT_SAMPLER]["inputs"]["seed"] = picture.seed
    graph[PAINT_SAVE]["inputs"]["filename_prefix"] = name
    return graph


def mesh_graph(name: str) -> Json:
    """Build the Pixal3D graph that makes a mesh from the monster's picture.

    Example:
        mesh_graph("bat")["122"]["inputs"]["image"]   # -> "bat.png"

    """
    graph: Json = json.loads((HERE / "pixal.json").read_text(encoding="utf-8"))
    graph[MESH_IMAGE]["inputs"]["image"] = name + ".png"
    graph[MESH_SAVE]["inputs"]["filename_prefix"] = name
    return graph


def call_api(path: str, body: Json | None) -> Json:
    """Return ComfyUI's JSON answer; a body makes the call a POST.

    Raises RuntimeError with ComfyUI's own message when it refuses the call.

    Example:
        call_api("history/" + prompt_id, None)   # -> {} until it finishes

    """
    request = urllib.request.Request(
        COMFYUI_URL + path,
        None if body is None else json.dumps(body).encode(),
        {"Content-Type": "application/json"},
    )
    try:
        with urllib.request.urlopen(
            request, timeout=REQUEST_SECONDS
        ) as response:
            answer: Json = json.load(response)
    except urllib.error.HTTPError as error:
        message = error.read().decode()[:ERROR_CHARACTERS]
        raise RuntimeError(message) from error
    return answer


def saved_file(outputs: Json, extension: str) -> Json:
    """Find the first file with the extension among a node's outputs.

    Raises RuntimeError when there is none.

    Example:
        saved_file({"images": [{"filename": "bat_1.png"}]}, "png")
        # -> {"filename": "bat_1.png"}

    """
    for group in outputs.values():
        if not isinstance(group, list):
            continue
        for entry in group:
            if isinstance(entry, dict) and entry.get("filename", "").endswith(
                "." + extension
            ):
                found: Json = entry
                return found
    raise RuntimeError(f"no {extension} file in {outputs}")


def wait_for_result(prompt_id: str) -> Json:
    """Wait until ComfyUI finishes a prompt, and return its history entry.

    Raises RuntimeError when the prompt is neither queued nor finished, as
    after ComfyUI restarts or someone clears its queue.

    Example:
        wait_for_result(prompt_id)["status"]["status_str"]   # -> "success"

    """
    while True:
        # Queue before history: a prompt that ends in between is still found.
        queue = call_api("queue", None)
        result: Json | None = call_api("history/" + prompt_id, None).get(
            prompt_id
        )
        if result:
            return result
        jobs = queue["queue_running"] + queue["queue_pending"]
        if prompt_id not in [job[1] for job in jobs]:
            raise RuntimeError(f"ComfyUI lost prompt {prompt_id}")
        time.sleep(POLL_SECONDS)


def run_graph(name: str, graph: Json, save_node: str, extension: str) -> None:
    """Run a graph to its end and copy what it saved to name.extension.

    Example:
        run_graph("bat", mesh_graph("bat"), "322", "glb")
        # -> build/monsters/bat.glb, after a minute or more

    """
    record_path = OUTPUT / f"{name}-{extension}.json"
    record_path.write_text(json.dumps(graph, indent=2), encoding="utf-8")
    prompt_id = call_api("prompt", {"prompt": graph})["prompt_id"]
    print(name, extension, prompt_id, flush=True)
    result = wait_for_result(prompt_id)
    if result["status"]["status_str"] != "success":
        raise RuntimeError(
            str(result["status"]["messages"][-1])[:ERROR_CHARACTERS]
        )
    saved = saved_file(result["outputs"][save_node], extension)
    source = OUTPUT / saved["subfolder"] / saved["filename"]
    (OUTPUT / f"{name}.{extension}").write_bytes(source.read_bytes())


def main() -> None:
    """Paint every missing picture first, then build every missing mesh.

    Example:
        main()   # with "nobody" on the command line, stops with
                 # "no such monster: nobody"

    """
    OUTPUT.mkdir(exist_ok=True, parents=True)
    pictures = all_pictures()
    wanted = sys.argv[1:] or list(pictures)
    unknown = [name for name in wanted if name not in pictures]
    if unknown:
        raise SystemExit(f"no such monster: {', '.join(unknown)}")
    # Both stages follow the table's order, whatever order was asked for.
    chosen = [name for name in pictures if name in wanted]
    for name in chosen:
        if not (OUTPUT / f"{name}.png").exists():
            run_graph(
                name, paint_graph(name, pictures[name]), PAINT_SAVE, "png"
            )
    for name in chosen:
        if not (OUTPUT / f"{name}.glb").exists():
            run_graph(name, mesh_graph(name), MESH_SAVE, "glb")


if __name__ == "__main__":
    main()
