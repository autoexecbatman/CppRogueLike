"""Find functions that dereference a GameContext member they never assert.

Every member of GameContext is a pointer a caller may have left unwired, and
the house rule is to assert it before reaching through it. This reads each
.cpp directly in src/ and reports the (function, member) pairs that do not.

    python docs/bare_derefs.py           # the total, then one line a member
    python docs/bare_derefs.py --list    # the same, then one line a pair

It reports and never gates: it exits 0 whatever it finds.

Example, on 2026-12-22; print_report's own example shows a finding:

    $ python docs/bare_derefs.py
    0 (function, member) pairs dereferenced with no assert
    in the function

A caller other than main uses findings_in_text(name, text).

HOW IT READS. Comments and literals are blanked first. A body runs from a `{`
alone at column 0 to the next `}` alone there, which is how this tree lays out
every definition. Its head is the last line before the `{` that starts with a
letter and holds a `(` with no `;` before it. In a body, `ctx.member->` and
`*ctx.member` not followed by a call are dereferences, and
`assert(ctx.member` is the assertion.

FALSIFIED, 2026-10-17. With the assert on ctx.dice deleted from
TrapDisarm::disarm_at the report rose by one, and --list named that pair. The
file was then restored and the pair was gone.

WHAT IT CANNOT SEE. An assertion inside a helper, an invariant set up by a
constructor, a context under another name than ctx, and the bodies written in
headers. A lambda counts as part of the function holding it. A null check is
not read, so a member that may be absent is reported although it is handled.
"""

import argparse
import collections
import pathlib
import re
import sys
from collections.abc import Iterator, Sequence
from dataclasses import dataclass

from cpp_text import blank

ROOT = pathlib.Path(__file__).resolve().parent.parent

DEREFERENCE = re.compile(
    r"\bctx\.([A-Za-z_]\w*)\s*->|\*\s*ctx\.([A-Za-z_]\w*)\b(?!\s*\()"
)
ASSERTION = re.compile(r"assert\(\s*ctx\.([A-Za-z_]\w*)\b")
HEAD = re.compile(r"^[A-Za-z][^;]*\(")


@dataclass(frozen=True)
class Function:
    """A function's body, and the index of the line its head is on."""

    head: int
    body: str


@dataclass(frozen=True)
class BareMember:
    """A member dereferenced in a function that never asserts it."""

    file: str
    line: int
    head: str
    member: str


def functions(code: Sequence[str]) -> Iterator[Function]:
    r"""Yield each function, by the braces alone at column 0.

    Example:
        >>> list(functions(["int f()", "{", "\treturn 1;", "}"]))
        [Function(head=0, body='{\n\treturn 1;\n}')]
        >>> list(functions(["int x = 1;"]))
        []
        >>> code = ["f();", "int g()", "int a; h();", "{", "}", "{", "}"]
        >>> [function.head for function in functions(code)]
        [1]

    """
    head = None
    start = None
    for index, line in enumerate(code):
        # Outside a body, the latest head is the one a lone { belongs to.
        if start is None:
            if HEAD.match(line):
                head = index
            elif line == "{" and head is not None:
                start = index
        elif line == "}" and head is not None:
            yield Function(head, "\n".join(code[start : index + 1]))
            start = None
            head = None


def findings_in_text(name: str, text: str) -> list[BareMember]:
    r"""Return each bare member in one file's text, by function then name.

    Example:
        >>> text = "void f(GameContext& ctx)\n{\n\tctx.map->draw();\n}"
        >>> [(each.line, each.member) for each in findings_in_text(
        ...     "A.cpp", text)]
        [(1, 'map')]
        >>> findings_in_text(
        ...     "A.cpp", text.replace("{", "{\n\tassert(ctx.map);"))
        []
        >>> text = text.replace("ctx.map->", "use(*ctx.dice); // ctx.map->")
        >>> text = text.replace("{", "{ // Rolls.")
        >>> [each.member for each in findings_in_text("A.cpp", text)]
        ['dice']
        >>> findings_in_text("A.cpp", text.replace("dice", "player()"))
        []

    """
    lines = text.split("\n")
    found: list[BareMember] = []
    # Trailing spaces go, since a comment after a brace leaves them.
    code = [line.rstrip() for line in blank(text).split("\n")]
    for function in functions(code):
        # Each match fills one group of the two, by the form it took.
        reached = {
            arrow or star for arrow, star in DEREFERENCE.findall(function.body)
        }
        asserted = set(ASSERTION.findall(function.body))
        head = lines[function.head].strip()[:90]
        found.extend(
            BareMember(name, function.head + 1, head, member)
            for member in sorted(reached - asserted)
        )
    return found


def print_report(found: Sequence[BareMember], is_listed: bool) -> None:
    """Print the total and each member's count, then the pairs if is_listed.

    Example:
        >>> print_report([BareMember("A.cpp", 1, "void f()", "map")], True)
        1 (function, member) pairs dereferenced with no assert in the function
          map                    1
        A.cpp:1  map                  void f()

    """
    print(
        f"{len(found)} (function, member) pairs dereferenced with no assert "
        "in the function"
    )
    by_member = collections.Counter(each.member for each in found)
    for member, count in by_member.most_common():
        print(f"  {member:<22} {count}")
    if is_listed:
        for each in found:
            print(f"{each.file}:{each.line}  {each.member:<20} {each.head}")


def main() -> int:
    """Report on every .cpp in src/ and return 0.

    Example:
        >>> sys.argv = ["bare_derefs.py", "--help"]
        >>> main()  # doctest: +ELLIPSIS
        Traceback (most recent call last):
        SystemExit: 0

    """
    parser = argparse.ArgumentParser(
        description="Find GameContext members dereferenced with no assert."
    )
    parser.add_argument(
        "--list", action="store_true", help="also print one line per pair"
    )
    arguments = parser.parse_args()
    found = [
        each
        for path in sorted((ROOT / "src").glob("*.cpp"))
        for each in findings_in_text(
            path.name, path.read_text(encoding="utf-8")
        )
    ]
    print_report(found, arguments.list)
    return 0


if __name__ == "__main__":
    sys.exit(main())
