"""Find types declared in src/ that production never uses.

A type can be compiled in, carry tests and coverage, and be built by nothing
the game runs. Each type declared with a body in a src/ header falls in one
of four kinds:

    dead         nothing uses it, not even a test
    tests only   only tests name it, so its coverage measures nothing played
    self only    used inside its own .h and .cpp, which is encapsulation
    reachable    another file in src/ names it

    python docs/reachability.py                    # dead and tests only
    python docs/reachability.py --kind "self only"  # one kind
    python docs/reachability.py --name Creature     # one type

It reports and never gates: it exits 0 whatever it finds. Deleting a type is
a design decision, and a missing name is the evidence for it.

Example, on 2026-12-22, its one line wrapped here:

    $ python docs/reachability.py --name TrapState
      TrapState                    self only   src 0    tests 12   own pair 5
          Trap.h

The numbers are the files naming it in src/ and in tests/, then the uses in
its own two files. A caller other than main uses rows(source, tests), each
from read_folder(folder).

WHAT COUNTS AS A USE. Another file counts when it names the type in code, so
a comment and an #include do not count. In the type's own files its
declaration, its constructors and destructor and Name::member definitions are
left out, since every type has those.

FALSIFIED. 2026-09-30: a struct added to a header read dead, one use in that
header made it self only, and a test naming a dead class made it tests only.
2026-10-18: a type's constructor declaration and #include had counted as
uses, which hid three dead types. The examples below hold each kind.

WHAT IT CANNOT SEE. It reads names, not types: two types with one name count
as one, and a type only another dead type uses reads as reachable.
"""

import argparse
import pathlib
import re
import sys
from collections.abc import Mapping
from dataclasses import dataclass

from cpp_text import blank

ROOT = pathlib.Path(__file__).resolve().parent.parent

# Worst first, which is the order the report prints in.
KINDS = ("dead", "tests only", "self only", "reachable")
CODE_SUFFIXES = frozenset({".h", ".cpp"})
SUFFIXES = CODE_SUFFIXES | {".ps1", ".json"}

TYPE_WORD = r"(?:class|struct|enum\s+class|enum)"
# With its body, so a forward declaration is not one.
DECLARATION = re.compile(
    rf"^\s*{TYPE_WORD}\s+(\w+)\s*(?:final\s*)?(?::[^;{{]*)?\{{", re.MULTILINE
)


@dataclass(frozen=True)
class File:
    """One file: its text with only code left, and the words in it."""

    text: str
    words: frozenset[str]


@dataclass(frozen=True)
class Row:
    """One type: its kind, its counts and the header declaring it."""

    name: str
    kind: str
    source: int
    tests: int
    own: int
    header: str


def file_from(name: str, text: str) -> File:
    """Return the text as a File; C++ keeps only its code.

    Example:
        >>> sorted(file_from("A.h", "int a; // Trap").words)
        ['a', 'int']
        >>> sorted(file_from("a.json", '"Trap"').words)
        ['Trap']

    """
    is_code = pathlib.PurePath(name).suffix in CODE_SUFFIXES
    code = blank(text) if is_code else text
    return File(code, frozenset(re.findall(r"\w+", code)))


def read_folder(folder: pathlib.Path) -> dict[str, File]:
    """Return every file under the folder that may name a type, by its path.

    Example:
        >>> "Map.h" in read_folder(ROOT / "src")
        True

    """
    return {
        path.relative_to(folder).as_posix(): file_from(
            path.name, path.read_text(encoding="utf-8", errors="replace")
        )
        for path in sorted(folder.rglob("*"))
        if path.suffix in SUFFIXES
    }


def declared_types(source: Mapping[str, File]) -> dict[str, str]:
    """Return each type declared with a body in a header, and that header.

    Example:
        >>> header = file_from("Trap.h", "struct Trap { };  class Map;")
        >>> declared_types({"Trap.h": header})
        {'Trap': 'Trap.h'}
        >>> again = file_from("Web.h", "struct Trap final { };")
        >>> declared_types({"Web.h": again, "Trap.h": header})
        {'Trap': 'Web.h'}
        >>> declared_types({"Trap.cpp": header})
        {}

    """
    declared: dict[str, str] = {}
    for path, file in source.items():
        if path.endswith(".h"):
            for name in DECLARATION.findall(file.text):
                declared.setdefault(name, path)
    return declared


def uses_in(text: str, name: str) -> int:
    r"""Return how often text uses the type rather than declares it.

    Example:
        >>> uses_in("struct Trap\n{\n\tTrap();\n};\nTrap::Trap()", "Trap")
        0
        >>> uses_in("Trap::~Trap()", "Trap")
        0
        >>> uses_in("Trap trap{ make(Trap::Kind) };", "Trap")
        1

    """
    word = re.escape(name)
    # A constructor or destructor, with what may stand before it.
    special_member = (
        rf"^\s*(?:(?:explicit|constexpr|inline|virtual)\s+)*~?{word}\s*\("
    )
    not_uses = re.compile(rf"\b{TYPE_WORD}\s+{word}\b|{special_member}")
    # Name::Name( and Name::~Name( define members, so neither half is a use.
    use = re.compile(rf"(?<!\b{word}::)(?<!\b{word}::~)\b{word}\b(?!\s*::)")
    return sum(
        len(use.findall(line))
        for line in text.splitlines()
        if not not_uses.search(line)
    )


def classify(
    name: str,
    header: str,
    source: Mapping[str, File],
    tests: Mapping[str, File],
) -> Row:
    """Return the type's row.

    Example:
        >>> source = {"A.h": file_from("A.h", "struct A { };")}
        >>> tests = {"ATest.cpp": file_from("ATest.cpp", "A a;")}
        >>> classify("A", "A.h", source, {}).kind
        'dead'
        >>> classify("A", "A.h", source, tests).kind
        'tests only'
        >>> source["B.cpp"] = file_from("B.cpp", "A a;")
        >>> classify("A", "A.h", source, tests).kind
        'reachable'

    """
    own = (header, f"{header.removesuffix('.h')}.cpp")
    in_source = sum(
        name in file.words for path, file in source.items() if path not in own
    )
    in_tests = sum(name in file.words for file in tests.values())
    in_own = sum(
        uses_in(source[path].text, name) for path in own if path in source
    )
    if in_source:
        kind = "reachable"
    elif in_own:
        kind = "self only"
    elif in_tests:
        kind = "tests only"
    else:
        kind = "dead"
    return Row(name, kind, in_source, in_tests, in_own, header)


def rows(source: Mapping[str, File], tests: Mapping[str, File]) -> list[Row]:
    r"""Return one row a type, worst first.

    Example:
        >>> text = "struct A { };\nstruct B { A a; };"
        >>> found = rows({"A.h": file_from("A.h", text)}, {})
        >>> [(row.name, row.kind) for row in found]
        [('B', 'dead'), ('A', 'self only')]

    """
    found = [
        classify(name, header, source, tests)
        for name, header in declared_types(source).items()
    ]
    return sorted(
        found, key=lambda row: (KINDS.index(row.kind), row.source, row.name)
    )


def row_text(row: Row) -> str:
    """Return the row as the report prints it.

    Example:
        >>> row_text(Row("Trap", "dead", 0, 0, 0, "Trap.h")).split()
        ['Trap', 'dead', 'src', '0', 'tests', '0', 'own', 'pair', '0', \
'Trap.h']

    """
    return (
        f"  {row.name:<28} {row.kind:<11} src {row.source:<4} "
        f"tests {row.tests:<4} own pair {row.own:<4} {row.header}"
    )


def main() -> int:
    """Print the rows asked for and return 0.

    Example:
        >>> sys.argv = ["reachability.py", "--name", "NoSuchType"]
        >>> main()
        no type named NoSuchType is declared with a body in src/
        0

    """
    parser = argparse.ArgumentParser(
        description="Find types in src/ that production never uses."
    )
    parser.add_argument("--kind", choices=KINDS, help="only this kind")
    parser.add_argument("--name", help="ask about one type")
    arguments = parser.parse_args()
    collected = rows(read_folder(ROOT / "src"), read_folder(ROOT / "tests"))

    if arguments.name is not None:
        named = [row for row in collected if row.name == arguments.name]
        for row in named:
            print(row_text(row))
        if not named:
            print(
                f"no type named {arguments.name} is declared with a body in "
                "src/"
            )
        return 0

    shown = {arguments.kind} if arguments.kind else {"dead", "tests only"}
    for row in collected:
        if row.kind in shown:
            print(row_text(row))
    kinds = [row.kind for row in collected]
    print(
        f"\n{len(collected)} types declared in src/ headers: "
        f"{kinds.count('dead')} reached by nothing, "
        f"{kinds.count('tests only')} reached only by tests, "
        f"{kinds.count('self only')} used only inside their own file"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
