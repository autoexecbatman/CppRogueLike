"""Report which tests and comments each source file is missing.

A row is a .cpp together with the header of the same name. It has three marks:

- plan: a mutation plan under tests changes the file, to ask whether its
  tests notice.
- probe: tests/assert_probes.ps1 has a probe that makes one of its asserts
  fail. "n/a" means it has no asserts.
- docs: how many of its declarations carry a comment, of those that need one,
  as api_surface.py counts them.

Run from anywhere:

    python docs/coverage_gaps.py                   every file, worst first
    python docs/coverage_gaps.py --missing plan    only files without a plan
    python docs/coverage_gaps.py --file Trap       one file, exact case

    $ python docs/coverage_gaps.py --file Trap
      Trap                     plan yes  probe no   docs 20/26

    142 source files: 33 with no mutation plan, 79 with unprobed asserts
    1582 of 2852 declarations documented, and 471 more in headers with no .cpp

It reports and does not gate. Exit codes: 0 the report was printed, 2 no file
has that name, or api_surface.py could not read the source.

The first run after a change to api_surface.py reads all of src again, which
takes many minutes. Later runs read only the files that changed.

Entry points:

    collect_gaps    every row, worst first
    describe        one row as text
    totals          the closing lines

WHAT IT CANNOT SEE. A plan or a probe counts whether or not it was run, and one
probe marks a file however many asserts it holds. A header with no .cpp has no
row; the last line counts the declarations in those.
"""

import argparse
import json
import re
import sys
from collections import Counter
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import api_surface
import cpp_text

ROOT = Path(__file__).resolve().parent.parent
ASSERT = re.compile(r"\bassert\s*\(")
PROBE_TARGET = re.compile(r'file\s*=\s*"src/(\w+)\.(?:cpp|h)"')


@dataclass(frozen=True)
class Gaps:
    """What one source file has, and what it lacks.

    Example:
        >>> trap = Gaps("Trap", True, True, False, 4, 11)
        >>> trap.is_unprobed, trap.documented_share < 0.5
        (True, True)

    """

    name: str
    has_plan: bool
    has_asserts: bool
    has_probe: bool
    documented: int
    required: int

    @property
    def is_unprobed(self) -> bool:
        """Whether it holds asserts and no probe targets one.

        Example:
            >>> Gaps("Trap", True, False, False, 0, 0).is_unprobed
            False
            >>> Gaps("Trap", True, True, True, 0, 0).is_unprobed
            False

        """
        return self.has_asserts and not self.has_probe

    @property
    def documented_share(self) -> float:
        """The share with a comment, 1 when none is needed.

        Example:
            >>> Gaps("Trap", True, False, False, 1, 4).documented_share
            0.25
            >>> Gaps("Trap", True, False, False, 0, 0).documented_share
            1.0

        """
        return self.documented / self.required if self.required else 1.0


def planned_files(tests_directory: Path) -> set[str]:
    """Return the names, without suffix, of src files a plan changes.

    Example:
        >>> import tempfile
        >>> with tempfile.TemporaryDirectory() as folder:
        ...     plan = Path(folder) / "trap_mutations.json"
        ...     files = ("src/Trap.h", "data/content/items.json")
        ...     entries = [{"file": name} for name in files]
        ...     _ = plan.write_text(json.dumps({"mutations": entries}))
        ...     planned_files(Path(folder))
        {'Trap'}

    """
    return {
        Path(mutation["file"]).stem
        for plan in tests_directory.rglob("*mutations*.json")
        for mutation in json.loads(plan.read_text(encoding="utf-8"))[
            "mutations"
        ]
        if Path(mutation["file"]).parent == Path("src")
    }


def probed_files(harness: str) -> set[str]:
    r"""Return the names, without suffix, of src files a probe targets.

    Example:
        >>> targets = 'file   = "src/Trap.cpp"\nfile = "src/RecordEditor.h"'
        >>> sorted(probed_files(targets))
        ['RecordEditor', 'Trap']

    Args:
        harness: the text of assert_probes.ps1.

    """
    return set(PROBE_TARGET.findall(harness))


def holds_assert(text: str) -> bool:
    """Return whether C++ text calls assert outside comments and strings.

    Example:
        >>> holds_assert("assert(owner);")
        True
        >>> holds_assert("static_assert(true); // assert(owner)")
        False

    """
    return bool(ASSERT.search(cpp_text.blank(text)))


def asserting_files(source_directory: Path) -> set[str]:
    """Return the names, without suffix, of files that hold an assert.

    Example:
        >>> import tempfile
        >>> with tempfile.TemporaryDirectory() as folder:
        ...     _ = (Path(folder) / "Trap.h").write_text("int a;")
        ...     _ = (Path(folder) / "Trap.cpp").write_text("assert(a);")
        ...     _ = (Path(folder) / "Dice.h").write_text("assert(b);")
        ...     _ = (Path(folder) / "Map.cpp").write_text("int c;")
        ...     sorted(asserting_files(Path(folder)))
        ['Dice', 'Trap']

    """
    return {
        path.stem
        for suffix in ("*.cpp", "*.h")
        for path in source_directory.glob(suffix)
        if holds_assert(path.read_text(encoding="utf-8-sig"))
    }


def source_names(source_directory: Path) -> list[str]:
    """Return the names, without suffix, of the .cpp files, sorted.

    Example:
        >>> import tempfile
        >>> with tempfile.TemporaryDirectory() as folder:
        ...     for name in ("Trap.cpp", "Map.cpp", "Dice.h"):
        ...         (Path(folder) / name).touch()
        ...     source_names(Path(folder))
        ['Map', 'Trap']

    """
    return sorted(path.stem for path in source_directory.glob("*.cpp"))


def count_comments(
    parsed: Sequence[api_surface.ParsedFile],
) -> tuple[Counter[str], Counter[str]]:
    """Return the documented and the required declarations of each name.

    Example:
        >>> gold = api_surface.Declaration("gold", "int", "", False, "// a")
        >>> bare = api_surface.Declaration("silver", "int", "", False, "")
        >>> documented, required = count_comments([
        ...     api_surface.ParsedFile("Loot.h", (), (gold, bare)),
        ...     api_surface.ParsedFile("Loot.cpp", (), (bare,)),
        ... ])
        >>> documented["Loot"], required["Loot"]
        (1, 3)

    """
    documented: Counter[str] = Counter()
    required: Counter[str] = Counter()
    for file in parsed:
        written, needed = api_surface.coverage([file])
        documented[Path(file.name).stem] += written
        required[Path(file.name).stem] += needed
    return documented, required


def collect_gaps(
    root: Path, parsed: Sequence[api_surface.ParsedFile]
) -> list[Gaps]:
    """Return a row for every .cpp in src, worst first.

    No plan is worst, then an unprobed assert, then the fewest comments.

    Example:
        >>> import tempfile
        >>> with tempfile.TemporaryDirectory() as folder:
        ...     for name in ("src", "tests"):
        ...         (Path(folder) / name).mkdir()
        ...     for name in ("Ant", "Bow", "Map", "Trap"):
        ...         _ = (Path(folder) / f"src/{name}.cpp").write_text("")
        ...     _ = (Path(folder) / "src/Map.h").write_text("assert(a);")
        ...     harness = Path(folder) / "tests/assert_probes.ps1"
        ...     _ = harness.write_text("")
        ...     plan = Path(folder) / "tests/ant_mutations.json"
        ...     entries = [{"file": "src/Ant.cpp"}]
        ...     _ = plan.write_text(json.dumps({"mutations": entries}))
        ...     bare = api_surface.Declaration("a", "int", "", False, "")
        ...     read = [api_surface.ParsedFile("Trap.h", (), (bare,))]
        ...     [gaps.name for gaps in collect_gaps(Path(folder), read)]
        ['Map', 'Trap', 'Bow', 'Ant']

    Args:
        root: the directory that holds src and tests.
        parsed: what api_surface.collect read from src.

    """
    planned = planned_files(root / "tests")
    harness = root / "tests" / "assert_probes.ps1"
    probed = probed_files(harness.read_text(encoding="utf-8"))
    asserting = asserting_files(root / "src")
    documented, required = count_comments(parsed)
    rows = [
        Gaps(
            name,
            name in planned,
            name in asserting,
            name in probed,
            documented[name],
            required[name],
        )
        for name in source_names(root / "src")
    ]
    return sorted(
        rows,
        key=lambda gaps: (
            gaps.has_plan,
            not gaps.is_unprobed,
            gaps.documented_share,
        ),
    )


def is_missing(gaps: Gaps, mark: str) -> bool:
    """Return whether a file lacks what a mark stands for.

    Example:
        >>> trap = Gaps("Trap", True, True, False, 4, 11)
        >>> [is_missing(trap, mark) for mark in ("plan", "probe", "docs")]
        [False, True, True]

    Args:
        gaps: the file's row.
        mark: "plan", "probe" or "docs".

    """
    if mark == "plan":
        return not gaps.has_plan
    if mark == "probe":
        return gaps.is_unprobed
    return gaps.documented < gaps.required


def describe(gaps: Gaps) -> str:
    """Return a row as text.

    Example:
        >>> describe(Gaps("Trap", True, True, False, 4, 11))
        '  Trap                     plan yes  probe no   docs 4/11'
        >>> describe(Gaps("Web", False, False, False, 0, 0))
        '  Web                      plan no   probe n/a  docs -'

    """
    plan = "yes" if gaps.has_plan else "no"
    probe = "no" if gaps.is_unprobed else "yes" if gaps.has_probe else "n/a"
    share = f"{gaps.documented}/{gaps.required}" if gaps.required else "-"
    return f"  {gaps.name:<24} plan {plan:<3}  probe {probe:<3}  docs {share}"


def totals(rows: Sequence[Gaps], required_everywhere: int) -> str:
    """Return the closing lines, for all files whatever was asked for.

    Example:
        >>> trap = Gaps("Trap", False, True, False, 4, 11)
        >>> print(totals([trap], 15))
        1 source files: 1 with no mutation plan, 1 with unprobed asserts
        4 of 11 declarations documented, and 4 more in headers with no .cpp

    Args:
        rows: every row.
        required_everywhere: api_surface.py's own total.

    """
    unplanned = sum(not gaps.has_plan for gaps in rows)
    unprobed = sum(gaps.is_unprobed for gaps in rows)
    documented = sum(gaps.documented for gaps in rows)
    required = sum(gaps.required for gaps in rows)
    return (
        f"{len(rows)} source files: {unplanned} with no mutation plan, "
        f"{unprobed} with unprobed asserts\n"
        f"{documented} of {required} declarations documented, and "
        f"{required_everywhere - required} more in headers with no .cpp"
    )


def main() -> int:
    """Print the rows asked for and the totals, and return the exit code.

    Example:
        >>> sys.argv = ["coverage_gaps.py", "--file", "trap"]
        >>> main()
        no source file named trap
        2

    """
    parser = argparse.ArgumentParser(
        description="Report the tests and comments each file is missing."
    )
    parser.add_argument("--file", help="one file, named without its suffix")
    parser.add_argument(
        "--missing",
        choices=["plan", "probe", "docs"],
        help="only files without this",
    )
    arguments = parser.parse_args()
    # Windows would find a file whose name differs only in case.
    if arguments.file and arguments.file not in source_names(ROOT / "src"):
        print(f"no source file named {arguments.file}")
        return 2
    try:
        parsed = api_surface.collect(
            ROOT / "src", ROOT / api_surface.CACHE_PATH
        )
    except (ImportError, RuntimeError) as error:
        print(error)
        return 2

    rows = collect_gaps(ROOT, parsed)
    for gaps in rows:
        if arguments.file and gaps.name != arguments.file:
            continue
        if arguments.missing and not is_missing(gaps, arguments.missing):
            continue
        print(describe(gaps))
    print()
    print(totals(rows, api_surface.coverage(parsed)[1]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
