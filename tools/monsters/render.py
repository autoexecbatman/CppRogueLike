"""Rig a monster's mesh and render its idle from eight sides, inside Blender.

Run it after generate.py, from the repository root, naming the monsters:

    blender -b --python-exit-code 1 -P tools/monsters/render.py -- goblin bat
    # -> build/monsters/goblin/pose0001.png to pose0016.png, and goblin.blend

Each strip is 512 by 64 pixels: the eight facings side by side, starting south
and turning toward east. pack.py joins the strips into the game's sheet. The
run stops before rendering when no monster is named or a name is unknown.
"""

import sys
from math import cos, pi, sin
from pathlib import Path
from typing import Any

import bpy
import numpy as np
import numpy.typing as npt
from mathutils import Matrix, Vector

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
# Blender does not search this folder by itself.
from models import CELL_PIXELS, FACINGS, FRAMES, MONSTERS  # noqa: E402
from rig import animate, body_plan  # noqa: E402

type Array = npt.NDArray[np.floating[Any]]
type Point = tuple[float, float, float]

OUTPUT = HERE.parents[1] / "build/monsters"
FRAMES_PER_SECOND = 12
CAMERA_DISTANCE = 8

# The widest span of each silhouette, in pixels of a 64px cell.
ANIMAL_SIZES = {
    "spider_small": 34,
    "spider_weaver": 46,
    "spider_giant": 59,
    "rat": 39,
    "giant_rat": 57,
    "bat": 58,
    "giant_centipede": 58,
}
SIZES = ANIMAL_SIZES | {
    name: monster.size for name, monster in MONSTERS.items()
}

# Radians the camera looks down, by body plan.
TILTS = {
    "bat": 0.29,
    "centipede": 0.89,
    "biped": 0.45,
    "spirit": 0.45,
    "winged": 0.45,
    "cobra": 0.5,
    "jaw": 0.6,
    "wolf": 0.56,
    "rat": 0.56,
    "spider": 0.7,
}

# Centre and scale of the contact shadow, by body plan.
UPRIGHT_SHADOW = ((0, 0, 0), (0.3, 0.22, 1))
WIDE_SHADOW = ((0, 0, 0), (0.41, 0.34, 1))
SHADOWS = {
    "biped": UPRIGHT_SHADOW,
    "spirit": UPRIGHT_SHADOW,
    "winged": UPRIGHT_SHADOW,
    "wolf": ((0, 0, 0), (0.2, 0.4, 1)),
    "rat": ((-0.06, -0.09, 0), (0.29, 0.37, 1)),
    "bat": ((0, 0, -0.115), (0.3, 0.19, 1)),
    "centipede": ((0, 0, 0), (0.17, 0.44, 1)),
    "cobra": WIDE_SHADOW,
    "jaw": WIDE_SHADOW,
    "spider": WIDE_SHADOW,
}

# Direction, power and colour of each lamp.
LAMPS = [
    ((-2, -3, 4), 1.64, (1, 0.91, 0.8)),
    ((3, -2, 2), 0.74, (0.82, 0.9, 1)),
    ((1, 2, 3), 2.3, (1, 0.89, 0.75)),
]


def vertices(mesh: bpy.types.Mesh) -> Array:
    """Return the mesh's vertex positions, one row each.

    Example:
        vertices(mesh).shape   # -> (vertex count, 3)

    """
    positions = np.empty(len(mesh.vertices) * 3, dtype="f")
    mesh.vertices.foreach_get("co", positions)
    return positions.reshape(-1, 3)


def contact_shadow(plan: str) -> bpy.types.Object:
    """Add a soft dark ellipse on the ground, which turns with the mesh.

    It absorbs light rather than painting black, so through the sprite's alpha
    it darkens whatever floor the game draws beneath it.

    Example:
        contact_shadow("bat").name   # -> "Footprint"

    """
    bpy.ops.mesh.primitive_plane_add(size=2)
    floor = bpy.context.object
    floor.name = "Footprint"
    floor.visible_shadow = False
    floor.visible_diffuse = False
    floor.visible_glossy = False
    floor.location, floor.scale = SHADOWS[plan]

    # Fade from the middle outward by distance in the plane's own space.
    material = bpy.data.materials.new("Soft contact")
    tree = material.node_tree
    coordinates = tree.nodes.new("ShaderNodeTexCoord")
    distance = tree.nodes.new("ShaderNodeVectorMath")
    distance.operation = "LENGTH"
    tree.links.new(coordinates.outputs["Object"], distance.inputs[0])
    fade = tree.nodes.new("ShaderNodeValToRGB")
    fade.color_ramp.interpolation = "EASE"
    core = fade.color_ramp.elements[0]
    # A flier's shadow is fainter, because it does not touch the ground.
    is_airborne = plan in ("bat", "spirit")
    brightness = 0.57 if is_airborne else 0.18
    core.color = (brightness, brightness, brightness, 1)
    core.position = 0.16
    tree.links.new(distance.outputs["Value"], fade.inputs["Fac"])
    absorber = tree.nodes.new("ShaderNodeBsdfTransparent")
    tree.links.new(fade.outputs[0], absorber.inputs["Color"])
    surface = tree.nodes["Material Output"].inputs["Surface"]
    tree.links.new(absorber.outputs[0], surface)
    floor.data.materials.append(material)
    return floor


def start_scene(name: str) -> bpy.types.Scene:
    """Start an empty Cycles scene set up for one monster's strips.

    Example:
        start_scene("bat").render.engine   # -> "CYCLES"

    """
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.render.threads_mode = "FIXED"
    scene.render.threads = 6
    scene.cycles.samples = 24
    scene.cycles.max_bounces = 1
    scene.cycles.use_denoising = False
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.exposure = 1.17 if name == "bat" else 1.04
    scene.world = bpy.data.worlds.new("Ambient")
    scene.world.color = (0.58, 0.57, 0.55)
    return scene


def import_model(name: str) -> bpy.types.Object:
    """Load the monster's mesh from its .glb, smooth and with a dull surface.

    Example:
        import_model("goblin").name   # -> "goblin"

    """
    bpy.ops.import_scene.gltf(filepath=str(OUTPUT / (name + ".glb")))
    model = max(
        (item for item in bpy.context.selected_objects if item.type == "MESH"),
        key=lambda item: len(item.data.vertices),
    )
    bpy.context.view_layer.objects.active = model
    model.name = name
    mesh = model.data
    if mesh.has_custom_normals:
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    bpy.ops.object.shade_smooth()
    shader = next(
        node
        for node in mesh.materials[0].node_tree.nodes
        if node.type == "BSDF_PRINCIPLED"
    )
    shader.inputs["Specular IOR Level"].default_value = 0.22
    mesh.transform(model.matrix_world.copy())
    model.matrix_world = Matrix.Identity(4)
    return model


def level_spider(name: str, mesh: bpy.types.Mesh) -> None:
    """Undo the pitch the high view baked in, so the feet share one height.

    Example:
        level_spider("spider_small", mesh)   # fits a plane through the legs

    """
    points = vertices(mesh)
    legs = points[abs(points[:, 0]) > 0.22 * np.ptp(points[:, 0])]
    pitch = np.arctan(np.polyfit(legs[:, 1], legs[:, 2], 1)[0])
    print(name, "pitch", pitch, flush=True)
    mesh.transform(Matrix.Rotation(-float(pitch), 4, "X"))


def sampled_vertices(mesh: bpy.types.Mesh) -> Array:
    """Return about 20000 of the mesh's vertices at most, evenly spread.

    Example:
        len(sampled_vertices(mesh))   # -> 20000 or a little more

    """
    return vertices(mesh)[:: max(1, len(mesh.vertices) // 20000)]


def level_flat_base(name: str, mesh: bpy.types.Mesh) -> None:
    """Turn the mesh so the most vertices lie on its lowest plane.

    Example:
        level_flat_base("mimic", mesh)   # tries 81 pitches by 81 rolls

    """
    points = sampled_vertices(mesh)
    best = (-1, 0.0, 0.0)
    for pitch in np.radians(np.arange(-40, 41)):
        for roll in np.radians(np.arange(-40, 41)):
            turn = Matrix.Rotation(roll, 3, "Y") @ Matrix.Rotation(
                pitch, 3, "X"
            )
            heights = (points @ np.array(turn).T)[:, 2]
            lowest = heights.min() + 0.015 * np.ptp(heights)
            resting = np.count_nonzero(heights < lowest)
            if resting > best[0]:
                best = (resting, float(pitch), float(roll))
    print(name, "level pitch roll", best, flush=True)
    _, pitch, roll = best
    mesh.transform(
        Matrix.Rotation(roll, 4, "Y") @ Matrix.Rotation(pitch, 4, "X")
    )


def square_to_camera(name: str, mesh: bpy.types.Mesh) -> None:
    """Turn a box to its smallest footprint, so its front faces south.

    Example:
        square_to_camera("mimic", mesh)   # tries 91 yaws

    """
    ground = sampled_vertices(mesh)[:, :2]
    areas = {}
    for yaw in np.radians(np.arange(-45, 46)):
        turn = np.array(
            [[np.cos(yaw), -np.sin(yaw)], [np.sin(yaw), np.cos(yaw)]]
        )
        areas[float(yaw)] = float(np.prod(np.ptp(ground @ turn.T, axis=0)))
    yaw = min(areas, key=lambda angle: areas[angle])
    print(name, "yaw", yaw, flush=True)
    mesh.transform(Matrix.Rotation(yaw, 4, "Z"))


def stand_south(name: str, mesh: bpy.types.Mesh) -> Array:
    """Face the mesh south on the ground, one unit along its longest side.

    Returns the vertex positions it leaves the mesh with.

    Example:
        np.ptp(stand_south("wolf", mesh), axis=0).max()   # -> 1.0

    """
    plan = body_plan(name)
    print(name, "source bounds", np.ptp(vertices(mesh), axis=0), flush=True)
    if plan == "spider":
        level_spider(name, mesh)
    if plan in ("jaw", "cobra"):
        level_flat_base(name, mesh)
    if plan == "jaw":
        square_to_camera(name, mesh)
    # Rats and wolves were painted in profile, facing left.
    if plan in ("rat", "wolf"):
        mesh.transform(Matrix.Rotation(pi / 2, 4, "Z"))
    # The centipede was painted from above, head at the top.
    if plan == "centipede":
        mesh.transform(
            Matrix.Rotation(pi, 4, "Z") @ Matrix.Rotation(-pi / 2, 4, "X")
        )
    points = vertices(mesh)
    points -= (points.max(axis=0) + points.min(axis=0)) * 0.5
    points[:, 2] -= points[:, 2].min()
    points /= np.ptp(points, axis=0).max()
    mesh.vertices.foreach_set("co", points.ravel())
    mesh.update()
    print(name, "aligned bounds", np.ptp(points, axis=0), flush=True)
    return points


def cycle_extent(
    scene: bpy.types.Scene, model: bpy.types.Object, tilt: float
) -> Point:
    """Measure the idle's widest turn radius and its lowest and highest edge.

    Fitting every frame at once keeps the camera from pumping with the motion.

    Example:
        radius, low, high = cycle_extent(scene, model, 0.45)

    """
    radius = 0.0
    low = 10.0
    high = -10.0
    graph = bpy.context.evaluated_depsgraph_get()
    for frame in range(1, FRAMES + 1):
        scene.frame_set(frame)
        points = vertices(model.evaluated_get(graph).data)
        reach = np.hypot(points[:, 0], points[:, 1])
        radius = max(radius, reach.max())
        low = min(low, (points[:, 2] * cos(tilt) - reach * sin(tilt)).min())
        high = max(high, (points[:, 2] * cos(tilt) + reach * sin(tilt)).max())
    return radius, low, high


def place_facings(
    scene: bpy.types.Scene,
    name: str,
    parts: list[bpy.types.Object],
    spacing: float,
) -> None:
    """Stand eight copies in a row, each an eighth turn on from the last.

    Example:
        place_facings(scene, "bat", [model, rig, shadow], 1.2)

    """
    group = bpy.data.collections.new("Animated " + name)
    for part in parts:
        for parent in list(part.users_collection):
            parent.objects.unlink(part)
        group.objects.link(part)
    for facing in range(FACINGS):
        copy = bpy.data.objects.new("Facing " + str(facing), None)
        scene.collection.objects.link(copy)
        copy.instance_type = "COLLECTION"
        copy.instance_collection = group
        copy.rotation_euler.z = pi * facing / 4
        copy.location.x = spacing * (facing - 3.5)


def add_lamps() -> None:
    """Add three suns: a warm key, a cool fill and a warm rim from behind.

    Example:
        add_lamps()   # adds Sun, Sun.001 and Sun.002

    """
    for direction, power, color in LAMPS:
        bpy.ops.object.light_add(type="SUN", location=direction)
        lamp = bpy.context.object
        lamp.data.energy = power
        lamp.data.color = color
        lamp.data.angle = 0.4
        aim = (-Vector(direction)).to_track_quat("-Z", "Y")
        lamp.rotation_euler = aim.to_euler()


def add_camera(
    scene: bpy.types.Scene, tilt: float, center: float, spacing: float
) -> None:
    """Add a flat camera looking down by tilt, wide enough for eight copies.

    Example:
        add_camera(scene, 0.45, 0.5, 1.2)
        scene.camera.data.ortho_scale   # -> 9.6, eight copies 1.2 apart

    """
    height = center + CAMERA_DISTANCE * sin(tilt)
    bpy.ops.object.camera_add(
        location=(0, -CAMERA_DISTANCE * cos(tilt), height)
    )
    camera = bpy.context.object
    scene.camera = camera
    camera.rotation_euler = (pi / 2 - tilt, 0, 0)
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = spacing * FACINGS


def render(name: str) -> None:
    """Rig one monster, save its scene and render its sixteen strips.

    Example:
        render("bat")   # -> build/monsters/bat/pose0001.png to pose0016.png

    """
    scene = start_scene(name)
    model = import_model(name)
    points = stand_south(name, model.data)
    rig = animate(model, name, points)
    scene.frame_start = 1
    scene.frame_end = FRAMES
    scene.render.fps = FRAMES_PER_SECOND

    plan = body_plan(name)
    tilt = TILTS[plan]
    radius, low, high = cycle_extent(scene, model, tilt)
    spacing = float(max(2 * radius, high - low) * CELL_PIXELS / SIZES[name])
    center = float((high + low) / 2 / cos(tilt))
    place_facings(scene, name, [model, rig, contact_shadow(plan)], spacing)
    add_lamps()
    add_camera(scene, tilt, center, spacing)

    scene.frame_set(1)
    scene.render.resolution_x = FACINGS * CELL_PIXELS
    scene.render.resolution_y = CELL_PIXELS
    scene.render.filepath = str(OUTPUT / name / "pose")
    bpy.context.preferences.filepaths.save_version = 0
    scene_path = str(OUTPUT / (name + ".blend"))
    bpy.ops.wm.save_as_mainfile(filepath=scene_path, compress=True)
    bpy.ops.render.render(animation=True)


def main() -> None:
    """Render every monster named after "--" on the command line.

    Example:
        main()   # with no name, stops with "name the monsters after --"

    """
    wanted = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    if not wanted:
        raise SystemExit("name the monsters after --")
    unknown = [name for name in wanted if name not in SIZES]
    if unknown:
        raise SystemExit(f"no such monster: {', '.join(unknown)}")
    for name in wanted:
        render(name)


if __name__ == "__main__":
    main()
