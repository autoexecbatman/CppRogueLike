"""Drive the web build with keys and save a picture of each screen.

The game draws to a WebGL canvas, so its source does not show how it looks.
This opens the page in a headless browser, sends the keys a step file lists,
and writes one PNG a step to look at.

The game animates, so pixels differ between two captures whether or not a key
did anything. Each step first measures how much its screen moves by itself,
the floor, and counts as changed only when its keys moved more than that.

Serve the local build from build-web-warn/bin, then run from the repository
root:

    python -m http.server 8765
    python docs/shoot_game.py http://127.0.0.1:8765/ docs/steps_minimap.json \
shots --width 1280 --height 900

That printed:

      00_main_menu                 moved 0.0000  floor 0.0000  no keys sent
      01_select_gender             moved 0.0253  floor 0.0000  changed
      02_select_race               moved 0.0690  floor 0.0000  changed
      03_select_class              moved 0.0523  floor 0.0000  changed
      04_allocate_opened           moved 0.4051  floor 0.0000  changed
      05_allocate_die_on_strength  moved 0.0023  floor 0.0000  changed
      06_enter_name                moved 0.2859  floor 0.0000  changed
      07_in_game                   moved 0.6608  floor 0.0000  changed
      08_minimap                   moved 0.1421  floor 0.0033  changed

"UNCHANGED - the keys reached nothing" marks a step whose keys moved no more
than the floor. Its picture is written too, and shows where the game stuck.

Exit codes: 0 every step was captured, changed or not, 2 the step file is
malformed, the page did not open, the game drew nothing, the canvas changed
size, or Playwright knows no such key.

A step file is a JSON list. Each step has a label, which names its picture,
and its keys, as Playwright names them:

    [
      {"label": "main_menu", "keys": []},
      {"label": "new_game", "keys": ["Enter"]},
      {"label": "character_sheet", "keys": ["Shift+2"]}
    ]

"Shift+2" holds Shift around the key. The game works out a shifted character
from the shift state it reads itself, so a bare "@" arrives as a 2.

Entry points:

    load_steps          read and check a step file
    wait_for_game       block until the game has drawn its first screen
    run_step            send one step's keys and capture the result
    changed_fraction    how much of the canvas differs between two captures
    painted_fraction    how much of a capture carries content

WHAT IT CANNOT SEE. A key that changes less than the animation does reads as
unchanged. A step is captured at its first change, which may be part way
through a transition. Pictures from an earlier run stay in the directory.

Needs playwright with its Chromium, and Pillow.
"""

import argparse
import io
import json
import sys
import time
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

from PIL import Image, ImageChops
from playwright.sync_api import Error as BrowserError
from playwright.sync_api import Page, sync_playwright

# How long the page may take to load, and then to draw.
LOAD_TIMEOUT_SECONDS = 90
# How long a screen may take to answer a key.
SETTLE_TIMEOUT_SECONDS = 6
CAPTURE_INTERVAL_SECONDS = 0.35
# The game polls once a frame and misses a key released within one. A hold of
# 50 ms always registered.
KEY_HOLD_SECONDS = 0.12
# Animation runs on a timer, so one pair of captures can miss it.
NOISE_FLOOR_SAMPLES = 4
# An undrawn canvas measured 0.0038 and the main menu 0.2178.
MINIMUM_PAINTED_FRACTION = 0.02


@dataclass(frozen=True)
class Step:
    """One screen to capture, and the keys that lead to it.

    Example:
        >>> Step("new_game", ("Enter",)).keys
        ('Enter',)

    """

    label: str
    keys: tuple[str, ...]


@dataclass(frozen=True)
class Capture:
    """What a step's keys moved, against what moves by itself.

    Example:
        >>> Capture(fraction=0.139, floor=0.006).has_moved
        True
        >>> Capture(fraction=0.006, floor=0.006).has_moved
        False

    """

    fraction: float
    floor: float

    @property
    def has_moved(self) -> bool:
        """Whether the keys moved more than the animation does.

        Example:
            >>> Capture(fraction=0.0, floor=0.0).has_moved
            False

        """
        return self.fraction > self.floor


def canvas_shot(page: Page) -> Image.Image:
    """Return the game's canvas as an RGB picture.

    The page around the canvas is left out, so it cannot dilute a measure.

    Example:
        >>> from unittest import mock
        >>> stored = io.BytesIO()
        >>> Image.new("RGBA", (4, 2)).save(stored, "PNG")
        >>> page = mock.Mock()
        >>> page.locator("#canvas").screenshot.return_value = stored.getvalue()
        >>> shot = canvas_shot(page)
        >>> shot.size, shot.mode
        ((4, 2), 'RGB')

    """
    data = page.locator("#canvas").screenshot(type="png")
    return Image.open(io.BytesIO(data)).convert("RGB")


def changed_fraction(before: Image.Image, after: Image.Image) -> float:
    """Return the share of pixels that differ, from 0 to 1.

    A pixel counts once, however far it moved.

    Example:
        >>> black = Image.new("RGB", (4, 1))
        >>> after = black.copy()
        >>> after.putpixel((0, 0), (0, 0, 1))
        >>> after.putpixel((1, 0), (255, 255, 255))
        >>> changed_fraction(black, after), changed_fraction(black, black)
        (0.5, 0.0)
        >>> changed_fraction(black, Image.new("RGB", (8, 1)))
        Traceback (most recent call last):
        ValueError: canvas resized between captures: (4, 1) then (8, 1)

    Raises:
        ValueError: the captures differ in size.

    """
    if before.size != after.size:
        raise ValueError(
            f"canvas resized between captures: {before.size} then {after.size}"
        )
    red, green, blue = ImageChops.difference(before, after).split()
    # A grey conversion would round a one-shade change to nothing.
    largest = ImageChops.lighter(ImageChops.lighter(red, green), blue)
    total = before.width * before.height
    return (total - largest.histogram()[0]) / total


def painted_fraction(shot: Image.Image) -> float:
    """Return the share of pixels outside the most common colour.

    An undrawn canvas is almost all one colour. It holds a few stray shades,
    so counting colours cannot tell it from a drawn one.

    Example:
        >>> shot = Image.new("RGB", (4, 1))
        >>> painted_fraction(shot)
        0.0
        >>> shot.putpixel((0, 0), (0, 0, 9))
        >>> painted_fraction(shot)
        0.25

    """
    total = shot.width * shot.height
    colours = shot.getcolors(maxcolors=total)
    assert colours is not None, "painted_fraction: more colours than pixels"
    return 1.0 - max(count for count, _ in colours) / total


def wait_for_game(page: Page, timeout_seconds: float) -> None:
    """Block until the loading overlay is gone and the game has drawn.

    Example:
        >>> from unittest import mock
        >>> page = mock.Mock()
        >>> blank, drawn = Image.new("RGB", (4, 1)), Image.new("RGB", (4, 1))
        >>> drawn.putpixel((0, 0), (9, 9, 9))
        >>> shots = mock.patch(f"{__name__}.canvas_shot")
        >>> with mock.patch("time.sleep"), shots as shot:
        ...     shot.side_effect = [blank, drawn]
        ...     wait_for_game(page, 90)
        ...     shot.call_count
        2
        >>> clock = mock.patch("time.monotonic", side_effect=[0, 1, 91])
        >>> with mock.patch("time.sleep"), clock, shots as shot:
        ...     shot.return_value = blank
        ...     wait_for_game(page, 90)
        Traceback (most recent call last):
        TimeoutError: the canvas was still blank after 90s: 0.0000 painted

    Args:
        page: a page that has gone to the game's address.
        timeout_seconds: the limit for the overlay, and again for the drawing.

    Raises:
        TimeoutError: the canvas stayed blank.
        BrowserError: the overlay stayed up.

    """
    page.wait_for_selector(
        "#loading-overlay", state="hidden", timeout=timeout_seconds * 1000
    )
    deadline = time.monotonic() + timeout_seconds
    painted = 0.0
    while time.monotonic() < deadline:
        painted = painted_fraction(canvas_shot(page))
        if painted >= MINIMUM_PAINTED_FRACTION:
            return
        time.sleep(CAPTURE_INTERVAL_SECONDS)
    raise TimeoutError(
        f"the canvas was still blank after {timeout_seconds}s: "
        f"{painted:.4f} painted"
    )


def measure_noise_floor(page: Page, before: Image.Image) -> float:
    """Return the most a screen moves by itself over several captures.

    Example:
        >>> from unittest import mock
        >>> still, lit = Image.new("RGB", (4, 1)), Image.new("RGB", (4, 1))
        >>> lit.putpixel((0, 0), (9, 9, 9))
        >>> shots = [still, lit, still, still]
        >>> with mock.patch("time.sleep"), mock.patch(
        ...     f"{__name__}.canvas_shot", side_effect=shots
        ... ):
        ...     measure_noise_floor(mock.Mock(), still)
        0.25

    Args:
        page: the page the game runs in.
        before: the capture the others are compared with.

    """
    floor = 0.0
    for _ in range(NOISE_FLOOR_SAMPLES):
        time.sleep(CAPTURE_INTERVAL_SECONDS)
        floor = max(floor, changed_fraction(before, canvas_shot(page)))
    return floor


def split_chord(key: str) -> tuple[list[str], str]:
    """Return the modifiers a key is held with, and the key.

    Example:
        >>> split_chord("Control+Shift+2")
        (['Control', 'Shift'], '2')
        >>> split_chord("+"), split_chord("Shift++")
        (([], '+'), (['Shift'], '+'))

    """
    # The last character is part of the key, even when it is a plus.
    held, _, start = key[:-1].rpartition("+")
    return held.split("+") if held else [], start + key[-1]


def press(page: Page, key: str) -> None:
    """Hold a key, inside its modifiers, long enough for the game to see it.

    Example:
        >>> from unittest import mock
        >>> page = mock.Mock()
        >>> with mock.patch("time.sleep", page.wait):
        ...     press(page, "Shift+2")
        >>> [(call[0], call[1][0]) for call in page.mock_calls]
        ... # doctest: +NORMALIZE_WHITESPACE
        [('keyboard.down', 'Shift'), ('keyboard.down', '2'), ('wait', 0.12),
         ('keyboard.up', '2'), ('keyboard.up', 'Shift')]

    """
    modifiers, final = split_chord(key)
    for modifier in modifiers:
        page.keyboard.down(modifier)
    page.keyboard.down(final)
    time.sleep(KEY_HOLD_SECONDS)
    page.keyboard.up(final)
    for modifier in reversed(modifiers):
        page.keyboard.up(modifier)


def run_step(page: Page, step: Step, destination: Path) -> Capture:
    """Send a step's keys, write the picture, and return what moved.

    It captures until the screen has moved more than its floor, or the time
    for that runs out. The last capture is written either way.

    Example:
        >>> import tempfile
        >>> from unittest import mock
        >>> still = Image.new("RGB", (4, 1))
        >>> flicker, menu = still.copy(), still.copy()
        >>> flicker.putpixel((0, 0), (9, 9, 9))
        >>> menu.paste((5, 5, 5), (0, 0, 2, 1))
        >>> shots = [still, flicker, still, still, still, flicker, menu]
        >>> shots += [still] * 5
        >>> with (
        ...     tempfile.TemporaryDirectory() as folder,
        ...     mock.patch("time.sleep"),
        ...     mock.patch(f"{__name__}.canvas_shot", side_effect=shots),
        ... ):
        ...     path = Path(folder) / "menu.png"
        ...     run_step(mock.Mock(), Step("menu", ("Enter",)), path)
        ...     Image.open(path).convert("RGB").getpixel((0, 0))
        ...     run_step(mock.Mock(), Step("menu", ()), path)
        Capture(fraction=0.5, floor=0.25)
        (5, 5, 5)
        Capture(fraction=0.0, floor=0.0)

    """
    before = canvas_shot(page)
    # Measured on every screen: menus stand still and the dungeon does not.
    floor = measure_noise_floor(page, before)
    for key in step.keys:
        press(page, key)

    after = before
    capture = Capture(0.0, floor)
    deadline = time.monotonic() + SETTLE_TIMEOUT_SECONDS
    # With no keys there is nothing to wait for.
    while step.keys and not capture.has_moved and time.monotonic() < deadline:
        time.sleep(CAPTURE_INTERVAL_SECONDS)
        after = canvas_shot(page)
        capture = Capture(changed_fraction(before, after), floor)
    after.save(destination)
    return capture


def verdict(step: Step, capture: Capture) -> str:
    """Return what a step's measure means, in words.

    Example:
        >>> verdict(Step("menu", ()), Capture(0.0, 0.0))
        'no keys sent'
        >>> verdict(Step("menu", ("Enter",)), Capture(0.2, 0.0))
        'changed'
        >>> verdict(Step("menu", ("Enter",)), Capture(0.0, 0.0))
        'UNCHANGED - the keys reached nothing'

    """
    if not step.keys:
        return "no keys sent"
    if capture.has_moved:
        return "changed"
    return "UNCHANGED - the keys reached nothing"


def is_step(entry: object) -> bool:
    """Return whether a JSON value is a step that can be run.

    A label names a file, so it holds letters, digits, "_" and "-" only.

    Example:
        >>> is_step({"label": "main_menu", "keys": []})
        True
        >>> is_step({"label": "a/b", "keys": []}), is_step(["main_menu"])
        (False, False)
        >>> is_step({"label": "menu", "keys": "Enter"})
        False
        >>> is_step({"label": "menu", "keys": [""]})
        False

    """
    if not isinstance(entry, dict):
        return False
    label, keys = entry.get("label"), entry.get("keys")
    return (
        isinstance(label, str)
        and label.replace("_", "").replace("-", "").isalnum()
        and isinstance(keys, list)
        and all(isinstance(key, str) and key for key in keys)
    )


def load_steps(path: Path) -> list[Step]:
    r"""Return a step file's steps, or refuse the whole file.

    Example:
        >>> load_steps(Path("docs/steps.json"))[1]
        Step(label='select_gender', keys=('Enter',))
        >>> import tempfile
        >>> with tempfile.TemporaryDirectory() as folder:
        ...     path = Path(folder) / "steps.json"
        ...     for text in ('[{"label": "menu"}]', "[]"):
        ...         _ = path.write_text(text)
        ...         try:
        ...             load_steps(path)
        ...         except ValueError as error:
        ...             str(error).replace(folder, "").strip("/\\")
        'steps.json: step 0 needs a label and a list of keys'
        'steps.json holds no list of steps'

    Raises:
        ValueError: the file is not JSON, holds no steps, or one is malformed.
        OSError: the file cannot be read.

    """
    entries = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(entries, list) or not entries:
        raise ValueError(f"{path} holds no list of steps")
    for index, entry in enumerate(entries):
        if not is_step(entry):
            raise ValueError(
                f"{path}: step {index} needs a label and a list of keys"
            )
    return [Step(entry["label"], tuple(entry["keys"])) for entry in entries]


def shoot(
    url: str,
    steps: Sequence[Step],
    directory: Path,
    width: int,
    height: int,
) -> None:
    """Open the game, run every step, and print what each one moved.

    Example:
        >>> import tempfile
        >>> game = '''<p id="loading-overlay" hidden></p>
        ... <canvas id="canvas" tabindex="0"></canvas><script>
        ... const brush = canvas.getContext("2d");
        ... brush.fillRect(0, 0, 150, 150);
        ... canvas.onkeydown = (event) => {
        ...     if (event.key === "a") brush.clearRect(0, 0, 75, 150);
        ... };</script>'''
        >>> steps = [Step("start", ()), Step("half_of_canvas_cleared", ("a",))]
        >>> with tempfile.TemporaryDirectory() as folder:
        ...     page = Path(folder) / "game.html"
        ...     _ = page.write_text(game)
        ...     shoot(page.as_uri(), steps, Path(folder), 640, 480)
        ...     sorted(path.name for path in Path(folder).glob("*.png"))
          00_start                   moved 0.0000  floor 0.0000  no keys sent
          01_half_of_canvas_cleared  moved 0.2434  floor 0.0000  changed
        ['00_start.png', '01_half_of_canvas_cleared.png']

    Args:
        url: the address the game is served at.
        steps: what to run, in order.
        directory: where the pictures go; it has to exist.
        width: the browser window's width in pixels.
        height: the browser window's height in pixels.

    Raises:
        TimeoutError: the game drew nothing.
        ValueError: the canvas changed size.
        BrowserError: the page did not open, or a key has no such name.

    """
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch()
        page = browser.new_page(viewport={"width": width, "height": height})
        page.goto(url, wait_until="domcontentloaded")
        wait_for_game(page, LOAD_TIMEOUT_SECONDS)
        # A click would reach the game as a click on whatever is under it.
        page.locator("#canvas").focus()
        names = [
            f"{index:02d}_{step.label}" for index, step in enumerate(steps)
        ]
        width_of_names = max(map(len, names), default=0)
        for name, step in zip(names, steps, strict=True):
            capture = run_step(page, step, directory / f"{name}.png")
            print(
                f"  {name:<{width_of_names}}  moved {capture.fraction:.4f}  "
                f"floor {capture.floor:.4f}  {verdict(step, capture)}",
                flush=True,
            )
        browser.close()


def main() -> int:
    """Run a step file against the game, and return the exit code.

    Example:
        >>> size = ["--width", "640", "--height", "480"]
        >>> sys.argv = ["shoot_game.py", "http://127.0.0.1:1/", "no.json"]
        >>> sys.argv += ["shots", *size]
        >>> main()
        [Errno 2] No such file or directory: 'no.json'
        2

    """
    parser = argparse.ArgumentParser(
        description="Drive the web build and save a picture of each screen."
    )
    parser.add_argument("url", help="the address the game is served at")
    parser.add_argument("steps", help="JSON file listing the steps")
    parser.add_argument("directory", help="where to write the pictures")
    parser.add_argument(
        "--width", type=int, required=True, help="window width in pixels"
    )
    parser.add_argument(
        "--height", type=int, required=True, help="window height in pixels"
    )
    arguments = parser.parse_args()
    try:
        steps = load_steps(Path(arguments.steps))
        directory = Path(arguments.directory)
        directory.mkdir(parents=True, exist_ok=True)
        shoot(
            arguments.url,
            steps,
            directory,
            arguments.width,
            arguments.height,
        )
    except (BrowserError, OSError, ValueError) as error:
        print(error)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
