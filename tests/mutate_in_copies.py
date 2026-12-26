r"""Run mutations in many copies of this checkout at once.

Every mutation needs a build of its own, and one build keeps one processor
busy. So the work is cut into pieces, and copies of the checkout work on them
side by side. The checkout is only read, and only until the build is done.

## How to use it

    python tests/mutate_in_copies.py
        # every mutation that HEAD does not have, each with a prediction

    python tests/mutate_in_copies.py item_row key_hints
        # all mutations of tests/**/item_row_mutations.json and of key_hints

    python tests/mutate_in_copies.py --copies 4 item_row
        # in four copies instead of as many as fit

    python -m doctest tests/mutate_in_copies.py
        # checks the examples below

A run prints each mutation as it is tried, then the totals and the cost:

    built after 3 s
    caught    a worthless thing listed as 0 gp
    ...
    48 mutations: 48 caught
    13 copies, 91 s, at least 5.3 GB of memory stayed free

A mutation that HEAD does not have is refused without a prediction: the keys
`test`, `right`, `wrong` and `says`, which mutate.py explains.

## Exit codes

    0  every mutation was caught
    1  one survived, or its test failed for another reason than predicted
    2  one tested nothing, has no verdict or no prediction, or a build failed

## The copies

They stand in COPIES. The folder copy_00 is brought up to date with the
checkout and built, and no mutation is ever made in it. The others are made
equal to it before each run, its finished build included, so whatever changed
is compiled once however many copies there are. Everything a run left behind
in a copy is gone with that too.

The first build of copy_00 takes some minutes. It has no debug information:
that changes no instruction, and leaving it out makes the link quicker and
smaller. How many copies work at once is decided at the start: as many as
there is free memory and processors for one compiler each. All of them give
way to other programs.

If a run is stopped, each copy finishes the mutation it is at and puts its
file back.
"""

import argparse
import ctypes
import itertools
import json
import msvcrt
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from collections import Counter
from collections.abc import Callable, Sequence
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from queue import Empty, SimpleQueue
from typing import Any, NamedTuple

ROOT = Path(__file__).resolve().parent.parent
COPIES = Path("D:/repo/cpprl_mutations")
BUILT = COPIES / "copy_00"
MUTATE = Path.home() / ".claude/mutate.py"

# What a compiler takes at the most, with the build around it, and what is
# left alone for everything else on the computer. A linker takes less.
_GIGABYTES_PER_COMPILER = 0.9
_GIGABYTES_LEFT_FREE = 4.0

# How many mutations a copy takes from the queue at once. Each time it tries
# their plan's whole suite first, so small pieces cost more than they even out.
_MUTATIONS_IN_A_PIECE = 4

_PREDICTION_KEYS = {"test", "right", "wrong", "says"}
_VERDICT = re.compile(r"(caught|SURVIVED|OTHER|SKIP) ")

# Files of a build that hold no folder name the next build would look at.
_NAMELESS = {".dll", ".exe", ".lib", ".obj"}

_NO_DEBUG_INFORMATION = (
    "-DCMAKE_CXX_FLAGS_DEBUG=/Ob0 /Od /RTC1",
    "-DCMAKE_EXE_LINKER_FLAGS_DEBUG=/OPT:NOREF /OPT:NOICF",
)


class RunError(Exception):
    """A run that cannot start or go on, with the reason to print."""


class Work(NamedTuple):
    """One mutation, and the plan it belongs to."""

    plan: Path
    entry: dict[str, Any]


class MemoryStatus(ctypes.Structure):
    """What Windows fills in when asked about the memory."""

    _fields_ = (
        ("length", ctypes.c_ulong),
        ("load", ctypes.c_ulong),
        ("total", ctypes.c_ulonglong),
        ("free", ctypes.c_ulonglong),
        ("others", ctypes.c_ulonglong * 5),
    )


def free_gigabytes() -> float:
    """Return how much memory no program uses at this moment.

    Example:
        free_gigabytes()   # -> 13.7

    """
    status = MemoryStatus(length=ctypes.sizeof(MemoryStatus))
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
    return float(status.free) / 2**30


def compilers_that_fit(processors: int, free: float) -> int:
    """Return how many compilers can run at once, in all copies together.

    Example:
        >>> compilers_that_fit(processors=28, free=14.0)
        11
        >>> compilers_that_fit(processors=8, free=64.0)
        7
        >>> compilers_that_fit(processors=28, free=1.0)
        1

    """
    by_memory = int((free - _GIGABYTES_LEFT_FREE) / _GIGABYTES_PER_COMPILER)
    return max(1, min(processors - 1, by_memory))


def pieces_of(work: Sequence[Work]) -> list[list[Work]]:
    """Cut the work into pieces of one plan each, the largest first.

    The mutations of a piece are neighbours, so a copy rebuilds few files.
    The small pieces come last, to fill the time until the last copy is done.

    Example:
        >>> plans = [Path("a")] * 6 + [Path("b")] * 3
        >>> [len(piece) for piece in pieces_of([Work(p, {}) for p in plans])]
        [4, 3, 2]

    """
    pieces = [
        list(piece)
        for _, neighbours in itertools.groupby(work, lambda one: one.plan)
        for piece in itertools.batched(neighbours, _MUTATIONS_IN_A_PIECE)
    ]
    return sorted(pieces, key=len, reverse=True)


def output_of(*command: str) -> str:
    r"""Return what a git command prints about the checkout.

    Example:
        output_of("git", "rev-parse", "HEAD")   # -> "1ed569c5...\n"

    """
    finished = subprocess.run(
        command, cwd=ROOT, capture_output=True, check=True
    )
    return finished.stdout.decode("utf-8")


def mutations_in_head(plan: Path) -> list[dict[str, Any]]:
    """Return the mutations of a plan as committed, or none for a new plan.

    Example:
        mutations_in_head(ROOT / "tests/Systems/item_row_mutations.json")

    """
    name = plan.relative_to(ROOT).as_posix()
    if not output_of("git", "ls-tree", "HEAD", name):
        return []
    committed = json.loads(output_of("git", "show", f"HEAD:{name}"))
    return list(committed["mutations"])


def work_for(names: Sequence[str]) -> list[Work]:
    """Return all mutations of the named plans, or those HEAD does not have.

    Example:
        work_for(["item_row"])   # -> 13 pieces of work
        work_for([])             # -> what is new since HEAD
        work_for(["item_raw"])   # raises RunError

    Raises:
        RunError: no plan has a given name, or a new mutation has no
            prediction.

    """
    plans = {
        path.name.removesuffix("_mutations.json"): path
        for path in sorted((ROOT / "tests").rglob("*_mutations.json"))
    }
    unknown = [name for name in names if name not in plans]
    if unknown:
        raise RunError(f"no plan is called {', '.join(unknown)}")

    work = []
    for path in [plans[name] for name in names or plans]:
        entries = json.loads(path.read_text(encoding="utf-8"))["mutations"]
        if not names:
            committed = mutations_in_head(path)
            entries = [entry for entry in entries if entry not in committed]
        work += [Work(path, entry) for entry in entries]

    if not names:
        bare = [
            f"  {piece.plan.name}: {piece.entry['catches']}"
            for piece in work
            if not piece.entry.keys() >= _PREDICTION_KEYS
        ]
        if bare:
            raise RunError("no prediction:\n" + "\n".join(bare))
    return sorted(work, key=lambda piece: (piece.plan, piece.entry["file"]))


def bring_up_to_date() -> None:
    """Make the files of copy_00 those of the checkout, ignored files aside.

    A file that is equal already keeps its time, so its object stays valid.

    Example:
        bring_up_to_date()

    """
    listed = output_of(
        "git", "ls-files", "-c", "-o", "--exclude-standard", "-z"
    )
    names = {
        name for name in listed.split("\0") if name and (ROOT / name).is_file()
    }
    for name in names:
        content = (ROOT / name).read_bytes()
        target = BUILT / name
        if not target.is_file() or target.read_bytes() != content:
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(content)

    # Only what an earlier run copied is ever deleted here.
    memo = BUILT / "build/copied_files.json"
    if memo.is_file():
        for name in set(json.loads(memo.read_text("utf-8"))) - names:
            (BUILT / name).unlink(missing_ok=True)
    memo.parent.mkdir(exist_ok=True)
    memo.write_text(json.dumps(sorted(names)), encoding="utf-8")
    shutil.copy2(MUTATE, BUILT / "mutate.py")


def cached_setting(name: str) -> str:
    """Return a setting of the checkout's own build.

    Example:
        cached_setting("CMAKE_GENERATOR")   # -> "Visual Studio 17 2022"

    """
    cache = (ROOT / "build/CMakeCache.txt").read_text(encoding="utf-8")
    found = re.search(rf"^{name}:\w+=(.*)$", cache, re.MULTILINE)
    if found is None:
        raise RunError(f"build/CMakeCache.txt has no {name}")
    return found.group(1)


def environment(compilers: int) -> dict[str, str]:
    """Return the environment for a build that starts so many compilers.

    Example:
        environment(3)["_CL_"]   # -> "/MP3"

    """
    return os.environ | {"_CL_": f"/MP{compilers}", "GTEST_FAIL_FAST": "1"}


def run_step(command: list[str], compilers: int) -> None:
    """Run one step of the build in copy_00.

    Example:
        run_step(["cmake", "--build", "build"], compilers=11)

    Raises:
        RunError: the step failed; the reason holds the end of its output.

    """
    finished = subprocess.run(
        command,
        cwd=BUILT,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        check=False,
        env=environment(compilers),
        creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,
    )
    if finished.returncode != 0:
        said = finished.stdout.decode("utf-8", errors="replace")
        raise RunError(f"{' '.join(command[:2])} failed\n{said[-2000:]}")


def build_once(compilers: int) -> None:
    """Bring copy_00 and its test program up to date with the checkout.

    Example:
        build_once(compilers=11)

    Raises:
        RunError: a step of the build failed.

    """
    bring_up_to_date()
    if not (BUILT / "build/CMakeCache.txt").exists():
        shutil.copytree(
            ROOT / "build/vcpkg_installed",
            BUILT / "build/vcpkg_installed",
            dirs_exist_ok=True,
        )
        toolchain = cached_setting("CMAKE_TOOLCHAIN_FILE")
        run_step(
            [
                "cmake",
                *("-S", ".", "-B", "build"),
                *("-G", cached_setting("CMAKE_GENERATOR")),
                f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
                "-DBUILD_TESTS=ON",
                *_NO_DEBUG_INFORMATION,
            ],
            compilers,
        )
    run_step(
        ["cmake", "--build", "build", "--config", "Debug"]
        + ["--target", "test_exe"],
        compilers,
    )


def spellings(name: str) -> list[bytes]:
    r"""Return a folder's name in every form that a build writes it in.

    Example:
        >>> spellings("copy_00")[:2]
        [b'copy_00', b'c\x00o\x00p\x00y\x00_\x000\x000\x00']

    """
    return [
        form.encode(encoding)
        for form in (name, name.upper())
        for encoding in ("ascii", "utf-16-le")
    ]


def become_like_built(copy: Path) -> None:
    """Make a copy equal to copy_00, with its own name in the build's files.

    The build tells what is current from logs that hold whole paths, so with
    the names right and the times kept nothing is compiled again. All names
    are equally long, which a precompiled header needs to stay readable.

    Example:
        become_like_built(COPIES / "copy_01")

    Raises:
        RunError: a mutation is in the copy, or a file could not be copied.

    """
    in_flight = copy / ".mutate_in_flight"
    if in_flight.exists():
        raise RunError(
            f"{copy} holds a mutation: another run is at work there, or one "
            f"was killed. If nothing is running, delete {in_flight}"
        )
    mirrored = subprocess.run(
        ["robocopy", str(BUILT), str(copy), "/MIR", "/MT:4", "/R:2", "/W:1"],
        stdout=subprocess.DEVNULL,
        check=False,
    )
    # Robocopy counts up to 7 for what it copied; from 8 on it failed.
    if mirrored.returncode >= 8:
        raise RunError(f"robocopy to {copy} failed: {mirrored.returncode}")

    names = list(zip(spellings(BUILT.name), spellings(copy.name), strict=True))
    for path in (copy / "build").rglob("*"):
        if path.suffix.lower() in _NAMELESS or not path.is_file():
            continue
        content = path.read_bytes()
        renamed = content
        for old, new in names:
            renamed = renamed.replace(old, new)
        if renamed != content:
            times = path.stat()
            path.write_bytes(renamed)
            os.utime(path, ns=(times.st_atime_ns, times.st_mtime_ns))


def verdicts_in(
    copy: Path, plan: Path, entries: list[Any], compilers: int
) -> Counter[str]:
    """Run some mutations of one plan in the copy, and count each verdict.

    Example:
        verdicts_in(copy, plan, entries, 1)   # -> Counter({"caught": 4})

    """
    part = copy / "build" / plan.name
    changed = {"cwd": copy.as_posix(), "mutations": entries}
    own_plan = copy / plan.relative_to(ROOT)
    content = json.loads(own_plan.read_text(encoding="utf-8")) | changed
    part.write_text(json.dumps(content), encoding="utf-8")

    # A killed run closes this pipe, and that stops mutate.py as soon as it
    # has put its file back and prints the verdict.
    counted: Counter[str] = Counter()
    said = []
    with subprocess.Popen(
        [sys.executable, "-u", "mutate.py", str(part)],
        cwd=copy,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        encoding="utf-8",
        errors="replace",
        env=environment(compilers),
        creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS,
    ) as sweep:
        assert sweep.stdout is not None
        for line in sweep.stdout:
            verdict = _VERDICT.match(line)
            if verdict:
                counted[verdict.group(1)] += 1
                print(line, end="", flush=True)
            else:
                said.append(line)
    if counted.total() != len(entries):
        print(f"{copy.name}, {plan.name}:\n{''.join(said)}", flush=True)
    return counted


def work_in(
    copy: Path, waiting: SimpleQueue[list[Work]], compilers: int
) -> Counter[str]:
    """Make one copy ready, and try piece after piece until none is waiting.

    Example:
        work_in(COPIES / "copy_01", waiting, compilers=1)

    """
    become_like_built(copy)
    counted: Counter[str] = Counter()
    while True:
        try:
            piece = waiting.get_nowait()
        except Empty:
            return counted
        entries = [one.entry for one in piece]
        counted += verdicts_in(copy, piece[0].plan, entries, compilers)


def least_free_memory(run: Callable[[], None]) -> float:
    """Do something, and return the least memory that was free meanwhile.

    Example:
        least_free_memory(lambda: time.sleep(5))   # -> 13.5

    """
    least = free_gigabytes()
    is_done = threading.Event()

    def watch() -> None:
        """Look twice a second until the work is done."""
        nonlocal least
        while not is_done.wait(0.5):
            least = min(least, free_gigabytes())

    watcher = threading.Thread(target=watch, daemon=True)
    watcher.start()
    try:
        run()
    finally:
        is_done.set()
        watcher.join()
    return least


def run_all(work: Sequence[Work], copies: int, compilers: int) -> int:
    """Try all of the work, print the totals, and return the exit code.

    `copies` is the most that are used, and `compilers` how many may run at
    once in all of them together.

    Example:
        run_all(work_for([]), copies=13, compilers=13)   # -> 0

    """
    started = time.monotonic()
    counted: Counter[str] = Counter()
    pieces = pieces_of(work)
    copies = min(copies, len(pieces))

    def share_out() -> None:
        """Build once, let every copy work, and add up their verdicts."""
        build_once(compilers)
        print(f"built after {time.monotonic() - started:.0f} s", flush=True)
        waiting: SimpleQueue[list[Work]] = SimpleQueue()
        for piece in pieces:
            waiting.put(piece)
        with ThreadPoolExecutor(copies) as pool:
            at_work = [
                pool.submit(
                    work_in,
                    COPIES / f"copy_{number + 1:02}",
                    waiting,
                    max(1, compilers // copies),
                )
                for number in range(copies)
            ]
            for one in at_work:
                counted.update(one.result())

    least = least_free_memory(share_out)
    counted["no verdict"] = len(work) - counted.total()
    totals = ", ".join(
        f"{count} {verdict}" for verdict, count in counted.items() if count
    )
    print(f"\n{len(work)} mutations: {totals}")
    print(
        f"{copies} copies, {time.monotonic() - started:.0f} s, "
        f"at least {least:.1f} GB of memory stayed free"
    )
    if counted["SKIP"] or counted["no verdict"]:
        return 2
    return 0 if counted["caught"] == len(work) else 1


def main(arguments: Sequence[str]) -> int:
    """Read the command line, run the mutations, and return the exit code.

    Example:
        main(["--copies", "4", "item_row"])   # -> 0

    """
    parser = argparse.ArgumentParser(
        description="Run mutations in many copies of this checkout at once."
    )
    parser.add_argument("plans", nargs="*", help="names of whole plans")
    parser.add_argument("--copies", type=int, help="how many copies to use")
    options = parser.parse_args(arguments)

    BUILT.mkdir(parents=True, exist_ok=True)
    with (COPIES / "lock").open("w") as lock:
        try:
            # Windows takes the lock away when this program ends or is killed.
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            print("another run is at work in the copies")
            return 2
        try:
            work = work_for(options.plans)
            if not work:
                print("no mutation is new since HEAD")
                return 0
            fitting = compilers_that_fit(os.cpu_count() or 1, free_gigabytes())
            return run_all(work, options.copies or fitting, fitting)
        except RunError as failure:
            print(failure)
            return 2


if __name__ == "__main__":
    # A console that cannot print a character must not stop a run.
    sys.stdout.reconfigure(encoding="ascii", errors="replace")  # type: ignore[union-attr]
    sys.exit(main(sys.argv[1:]))
