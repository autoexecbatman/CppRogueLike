"""Find comments inside function bodies that run to three lines or more.

The house rule is one or two lines for a comment inside a body. A block above
a function and a file's opening block may be longer, and are not reported.

    python docs/long_comments.py                    # per file, worst first
    python docs/long_comments.py --list             # every run as file:line
    python docs/long_comments.py --file Thing.cpp   # that file, not src/
    python docs/long_comments.py --self-test        # the fixture's exact runs

It exits 1 when it finds a run and 0 when it finds none.

Example, on this script's own fixture:

    $ python docs/long_comments.py --file docs/long_comments_fixture.cpp.txt
      11  long_comments_fixture.cpp.txt
    11 runs in 1 file

With --list, that file's first run prints as:

    long_comments_fixture.cpp.txt:16  3 lines

A caller other than main uses long_runs(text). in_body_lines(text) says which
lines sit in a body, and opens_body(statement) judges one brace.

HOW A BODY IS TOLD FROM A SCOPE. Each `{` is judged by the code before it,
back to the last `;` or body brace, with literals and comments blanked:

    ) then qualifiers such as const or -> type      a function's or lambda's
    ) : initializers, ending in } or )              a constructor's body
    ] alone, as in [&] {                            a lambda's body
    anything else                                   a namespace, a class or
                                                    an initializer

A brace that is not a body's does not end the statement, so
`Widget() : count{ 1 } {` still reads as a constructor. A run is consecutive
lines holding only a // comment; a code line or a blank line ends it.

FALSIFIED, 2026-10-18, against docs/long_comments_fixture.cpp.txt, which
marks each run that must report and each block that must not. Each rule above
was broken in a copy, and --self-test failed every time. A separate rule for
namespace, class and enum was tried and removed: breaking it changed nothing.

WHAT IT CANNOT SEE. It reads text, not a parse tree. A macro that expands to
a brace is misread, and so is a function with a qualifier missing from
QUALIFIERS.
"""

import argparse
import pathlib
import re
import sys
from dataclasses import dataclass

from cpp_text import blank

DOCS = pathlib.Path(__file__).resolve().parent
ROOT = DOCS.parent
LONGEST_ALLOWED = 2

# The first line of each run marked REPORT in the fixture.
FIXTURE = DOCS / "long_comments_fixture.cpp.txt"
FIXTURE_RUNS = frozenset({16, 21, 50, 58, 69, 77, 99, 108, 120, 128, 136})

QUALIFIERS = (
    r"(?:\s*(?:const|noexcept(?:\s*\([^()]*\))?|override|final|mutable"
    r"|&&|&|->\s*[\w:<>,\s*&]+|requires\b.*))*\s*$"
)
FUNCTION_TAIL = re.compile(r"\)" + QUALIFIERS)
CONSTRUCTOR_TAIL = re.compile(r"\)\s*(?:noexcept\s*)?:\s*[A-Za-z_]")
LAMBDA_TAIL = re.compile(r"\]\s*$")


@dataclass(frozen=True)
class Run:
    """Consecutive comment lines: the first line's number, and how many."""

    line: int
    length: int


def opens_body(statement: str) -> bool:
    """Return whether a brace after statement opens a function's body.

    Example:
        >>> opens_body("int f(int x) const")
        True
        >>> opens_body("Widget() : count{ 1 }")
        True
        >>> opens_body("namespace fixture")
        False

    """
    tail = statement.strip()
    # A brace after `count` is that member's; one after `count{ 1 }` is not.
    if CONSTRUCTOR_TAIL.search(tail) and tail.endswith(("}", ")")):
        return True
    return bool(FUNCTION_TAIL.search(tail) or LAMBDA_TAIL.search(tail))


def in_body_lines(text: str) -> set[int]:
    r"""Return the lines, counted from 1, that start inside a function body.

    Example:
        >>> in_body_lines("int f()\n{\n\treturn 0;\n}\n")  # the } line too
        {3, 4}
        >>> in_body_lines("struct A\n{\n\tint a;\n};\n")
        set()
        >>> in_body_lines("void f()\nrequires A\n&& B\n{\n}\n")
        {5}
        >>> in_body_lines("void f() requires A;\nstruct B\n{\n};\n")
        set()

    """
    inside = set()
    # Whether each open brace is a body's.
    bodies: list[bool] = []
    statement: list[str] = []
    line = 1
    for character in blank(text):
        if character == "\n":
            line += 1
            if any(bodies):
                inside.add(line)
        ends_statement = character == ";"
        if character == "{":
            ends_statement = opens_body("".join(statement))
            bodies.append(ends_statement)
        elif character == "}" and bodies:
            ends_statement = bodies.pop()
        # Any other brace is part of the statement, as x{ 0 } is.
        if ends_statement:
            statement.clear()
        else:
            # On one line, so a pattern's dot reaches across breaks.
            statement.append(" " if character == "\n" else character)
    return inside


def long_runs(text: str) -> list[Run]:
    r"""Return every run of comment lines in a body past LONGEST_ALLOWED.

    Example:
        >>> long_runs("void f()\n{\n\t// a\n\t// b\n\t// c\n}\n")
        [Run(line=3, length=3)]
        >>> long_runs("// a\n// b\n// c\nvoid f()\n{\n\t// d\n}\n")
        []

    """
    inside = in_body_lines(text)
    runs = []
    length = 0
    # The empty line at the end closes a run on the last line.
    for number, line in enumerate([*text.splitlines(), ""], start=1):
        if line.strip().startswith("//") and number in inside:
            length += 1
            continue
        if length > LONGEST_ALLOWED:
            runs.append(Run(number - length, length))
        length = 0
    return runs


def source_files() -> list[pathlib.Path]:
    """Return every .cpp and .h file directly in src/, sorted.

    Example:
        >>> ROOT / "src" / "Map.cpp" in source_files()
        True

    """
    source = ROOT / "src"
    return sorted([*source.glob("*.cpp"), *source.glob("*.h")])


def self_test() -> int:
    """Return 0 when the fixture gives exactly FIXTURE_RUNS, else 1.

    Example:
        >>> self_test()
        self-test: 11 of 11 runs, none missed, none extra
        0

    """
    runs = long_runs(FIXTURE.read_text(encoding="utf-8"))
    reported = {run.line for run in runs}
    missed = sorted(FIXTURE_RUNS - reported)
    extra = sorted(reported - FIXTURE_RUNS)
    if missed or extra:
        print(f"self-test FAILED: missed {missed}, extra {extra}")
        return 1
    count = len(FIXTURE_RUNS)
    print(f"self-test: {count} of {count} runs, none missed, none extra")
    return 0


def main() -> int:
    """Print the runs in the files named, then the total.

    Example:
        >>> sys.argv = ["long_comments.py", "--file", str(ROOT / "src/Map.h")]
        >>> main()
        0 runs in 0 files
        0

    """
    parser = argparse.ArgumentParser(
        description="Find comments of three lines or more in function bodies."
    )
    parser.add_argument(
        "--list", action="store_true", help="print every run as file:line"
    )
    parser.add_argument(
        "--file",
        action="append",
        type=pathlib.Path,
        help="read this file instead of src/; may be repeated",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="check the fixture's exact runs",
    )
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()

    found = {}
    for path in arguments.file or source_files():
        runs = long_runs(path.read_text(encoding="utf-8"))
        if runs:
            found[path.name] = runs
    if arguments.list:
        for name, runs in sorted(found.items()):
            for run in runs:
                print(f"{name}:{run.line}  {run.length} lines")
    else:
        # Most runs first, then by name.
        for name in sorted(found, key=lambda each: (-len(found[each]), each)):
            print(f"{len(found[name]):4}  {name}")
    total = sum(len(runs) for runs in found.values())
    run_word = "run" if total == 1 else "runs"
    file_word = "file" if len(found) == 1 else "files"
    print(f"{total} {run_word} in {len(found)} {file_word}")
    return 1 if total else 0


if __name__ == "__main__":
    sys.exit(main())
