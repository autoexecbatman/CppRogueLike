"""Find halves of pairs that are missing, and readers that disagree.

The other scripts here measure what exists. This one looks for what should
exist beside it: the loader of a saver, the assert one reader has and another
replaced with a check.

    python docs/pair_symmetry.py                 # both checks
    python docs/pair_symmetry.py --verbs         # only the unpaired verbs
    python docs/pair_symmetry.py --guards        # only the disagreements
    python docs/pair_symmetry.py --min-guards 3  # needs 3 checks, not 2
    python docs/pair_symmetry.py --root FOLDER   # that folder, not src/
    python docs/pair_symmetry.py --self-test     # the fixtures' findings

It reports and never gates: 0 whatever it finds, 2 when the folder does not
exist. A finding is a question, and reading the code answers it.

Example, over a folder holding only this script's fixture, copied to
trial/Panel.cpp:

    $ python docs/pair_symmetry.py --guards --root trial
    pair symmetry over 1 files in trial/

    READERS DISAGREE: 2 members asserted at some sites and guarded at others
      widgetSlot  asserted 2x, guarded 2x
          asserts: Panel.cpp:9, Panel.cpp:15
          guards:  Panel.cpp:31, Panel.cpp:45
      gadgetSlot  asserted 1x, guarded 2x
          asserts: Panel.cpp:23
          guards:  Panel.cpp:35, Panel.cpp:49

A caller other than main reads files with missing_assertions.read_sources,
then uses unpaired_verbs(sources) or disagreeing_readers(sources, guards).

UNPAIRED VERB. A function named for one half of a pair in VERB_PAIRS, where
nothing in the tree carries the other half. It asks one way only: data
written and never read back is a defect, while a reader with no writer is
ordinarily reference data. A function whose header declarations all show it
cannot write is a query whose name starts with a noun, as in
lock_pick_failed_at_level, and is left out.

READERS DISAGREE. A member that some sites assert and others check for null.
One that every site checks is legitimately optional and is not reported.

TRIED AND REMOVED. Verb pairs whose every hit was noise, 2026-10-01:
create/destroy, since RAII leaves nothing here a destroy; acquire/release,
enter/exit, open/close, push/pop, show/hide and begin/end, which mean other
things here. Reporting a member checked everywhere and asserted nowhere was
tried too: any unrelated assert(item) hid every other item.

EXPECTED FINDINGS. save_bonus_against, where "save" is the saving throw, takes
a GameContext& it could write through. register_key binds once at the start.
save_to_json has its reader, load_from_json; the names do not pair.

FALSIFIED. Both checks were driven from absent to present and back,
2026-10-01, and the rule for queries in a copy of src/, 2026-10-21.
docs/pair_symmetry_fixture.cpp.txt and docs/pair_symmetry_fixture.h.txt hold
each shape, and docs/pair_symmetry_mutations.json breaks their reading through
mutate.py.

WHAT IT CANNOT SEE. A counterpart nobody ever named. It reads text, so two
members of different classes with one name count as one, and a check whose
condition wraps before the member is not read.
"""

import argparse
import collections
import pathlib
import re
import sys
from collections.abc import Iterable, Sequence
from dataclasses import dataclass

from missing_assertions import (
    Source,
    head_at,
    read_sources,
    source_from,
    statement_at,
)

DOCS = pathlib.Path(__file__).resolve().parent


@dataclass(frozen=True)
class VerbPair:
    """The verb that writes something, and the one that reads it back."""

    writer: str
    reader: str


@dataclass(frozen=True)
class Place:
    """A line of a file."""

    file: str
    line: int


@dataclass(frozen=True)
class Declaration:
    """A header's declaration: what stands before, in and after its list."""

    before: str
    parameters: str
    after: str


@dataclass(frozen=True)
class UnpairedVerb:
    """A writer, the reader nothing names, and where the writer is."""

    writer: str
    reader: str
    place: Place


@dataclass(frozen=True)
class Disagreement:
    """A member, the sites asserting it, and the sites checking it."""

    member: str
    asserts: tuple[Place, ...]
    guards: tuple[Place, ...]


VERB_PAIRS = (
    VerbPair("save", "load"),
    VerbPair("serialize", "deserialize"),
    VerbPair("encode", "parse"),
    VerbPair("register", "unregister"),
    VerbPair("attach", "detach"),
    VerbPair("lock", "unlock"),
)

# A name used as a call, and not on another object.
FUNCTION_NAME = re.compile(r"(?<![\w.>])([a-z_][a-z0-9_]{2,})\s*\(")

# A name with the members it is reached by, as in ctx.map->rooms.
EXPRESSION = r"[A-Za-z_][\w.]*(?:->[\w.]+)*"

# The four shapes a null check takes in this tree.
GUARDS = (
    re.compile(rf"if\s*\(\s*!\s*({EXPRESSION})\s*[)&|]"),
    re.compile(rf"if\s*\(\s*({EXPRESSION})\s*&&"),
    re.compile(rf"if\s*\(\s*({EXPRESSION})\s*==\s*nullptr\s*\)"),
    re.compile(rf"if\s*\(\s*({EXPRESSION})\s*!=\s*nullptr\s*\)"),
)

# A member's name shorter than this says too little to compare sites by.
LEAST_NAME = 3

# What each fixture must report: a member's assert and check sites, and the
# writers with no reader.
FIXTURE = DOCS / "pair_symmetry_fixture.cpp.txt"
FIXTURE_READERS = {"widgetSlot": (2, 2), "gadgetSlot": (1, 2)}
FIXTURE_HEADER = DOCS / "pair_symmetry_fixture.h.txt"
FIXTURE_WRITERS = {"save_report_card"}


def function_names(sources: Iterable[Source]) -> dict[str, Place]:
    r"""Return every name used as a call, and where it is first seen.

    Example:
        >>> text = "\nsave_map(a);\nsave_map(b);"
        >>> function_names([source_from("A.cpp", text)])
        {'save_map': Place(file='A.cpp', line=2)}
        >>> function_names([source_from("A.cpp", "map.save_map(out);")])
        {}

    """
    seen: dict[str, Place] = {}
    for source in sources:
        for number, line in enumerate(source.code, start=1):
            for name in FUNCTION_NAME.findall(line):
                seen.setdefault(name, Place(source.name, number))
    return seen


def header_declarations(
    sources: Iterable[Source], name: str
) -> list[Declaration]:
    r"""Return each declaration of name in a header.

    The parameters may wrap and the body's brace may sit on the next line.

    Example:
        >>> header = source_from("A.h", "bool save_a(\n\tint a) const\n{")
        >>> header_declarations([header], "save_a")
        [Declaration(before='bool ', parameters=' \tint a', after='const')]
        >>> header_declarations([header], "save_b")
        []
        >>> body = source_from("A.cpp", "bool save_a(int a) const")
        >>> header_declarations([body], "save_a")
        []

    """
    word = re.escape(name)
    opens = re.compile(rf"\b{word}\s*\(")
    shape = re.compile(
        r"^\s*(?:\[\[nodiscard\]\]\s*)?([^;(){}]*?)\b"
        + word
        + r"\s*\(([^)]*)\)\s*([^;{]*)(?:[;{]|$)"
    )
    found = []
    for source in sources:
        if not source.name.endswith(".h"):
            continue
        for index, line in enumerate(source.code):
            if not opens.search(line):
                continue
            match = shape.match(head_at(source.code, index))
            if match:
                before, parameters, after = match.groups()
                found.append(Declaration(before, parameters, after.strip()))
    return found


def is_query(declaration: Declaration) -> bool:
    """Return whether the declaration shows a function that cannot write.

    It is const or static, and takes no non-const reference or pointer.

    Example:
        >>> is_query(Declaration("bool ", "int level", "const"))
        True
        >>> is_query(Declaration("static bool ", "const Map& map", ""))
        True
        >>> is_query(Declaration("static void ", "json& out", ""))
        False
        >>> is_query(Declaration("void ", "Map* map", "const"))
        False

    """
    is_bound = (
        "const" in declaration.after.split()
        or "static" in declaration.before.split()
    )
    return is_bound and not any(
        ("&" in parameter or "*" in parameter)
        and not parameter.strip().startswith("const ")
        for parameter in declaration.parameters.split(",")
    )


def unpaired_verbs(sources: Sequence[Source]) -> list[UnpairedVerb]:
    """Return the writers whose reader nothing names, sorted by name.

    Example:
        >>> source = source_from("A.cpp", "void save_map(json& out)")
        >>> [found.reader for found in unpaired_verbs([source])]
        ['load_map']
        >>> reader = source_from("B.cpp", "void load_map(const json& in)")
        >>> unpaired_verbs([source, reader])
        []

    """
    names = function_names(sources)
    found = []
    for pair in VERB_PAIRS:
        for name, place in names.items():
            verb, _, stem = name.partition("_")
            reader = f"{pair.reader}_{stem}"
            if verb != pair.writer or not stem or reader in names:
                continue
            declarations = header_declarations(sources, name)
            # With no declaration there is no evidence, so it may write.
            if declarations and all(map(is_query, declarations)):
                continue
            found.append(UnpairedVerb(name, reader, place))
    return sorted(found, key=lambda each: each.writer)


def member_of(expression: str) -> str:
    """Return the last name in an expression.

    Example:
        >>> member_of("ctx.map->rooms")
        'rooms'

    """
    return re.split(r"\.|->", expression)[-1]


def is_assert(code: str) -> bool:
    """Return whether the line opens an assert.

    Example:
        >>> is_assert("assert(item);")
        True
        >>> is_assert("if (item)")
        False

    """
    return bool(re.match(r"\s*assert\s*\(", code))


def disagreeing_readers(
    sources: Iterable[Source], least_guards: int
) -> list[Disagreement]:
    r"""Return members both asserted and checked, the most sites first.

    A member needs least_guards checks, and an arrow somewhere, since a plain
    flag is tested as a pointer is.

    Example:
        >>> text = "assert(a.item);\nif (!item) {}\nitem->use();"
        >>> [found.member for found in disagreeing_readers(
        ...     [source_from("A.cpp", text)], 1)]
        ['item']
        >>> more = text + "\nif (!map) {}\nassert(map);\nmap->draw(map->a);"
        >>> more += "\nassert(map);"
        >>> [found.member for found in disagreeing_readers(
        ...     [source_from("A.cpp", more)], 1)]
        ['map', 'item']
        >>> disagreeing_readers([source_from("A.cpp", text)], 2)
        []

    """
    asserts = collections.defaultdict(list)
    guards = collections.defaultdict(list)
    pointers = set()
    for source in sources:
        for index, line in enumerate(source.code):
            place = Place(source.name, index + 1)
            pointers.update(re.findall(r"\b(\w+)\s*->", line))
            if is_assert(line):
                statement = statement_at(source.code, index)
                for expression in re.findall(EXPRESSION, statement):
                    asserts[member_of(expression)].append(place)
                continue
            for guard in GUARDS:
                for expression in guard.findall(line):
                    guards[member_of(expression)].append(place)
    found = [
        Disagreement(member, tuple(asserts[member]), tuple(places))
        for member, places in guards.items()
        if len(member) >= LEAST_NAME
        and member in asserts
        and member in pointers
        and len(places) >= least_guards
    ]
    return sorted(
        found,
        key=lambda each: (len(each.asserts) + len(each.guards), each.member),
        reverse=True,
    )


def self_test() -> int:
    """Return 0 when the fixtures give exactly what they must, else 1.

    Example:
        >>> self_test()
        self-test: 2 of 2 members, counts exact; 1 of 1 writers
        0

    """
    source = source_from(FIXTURE.name, FIXTURE.read_text(encoding="utf-8"))
    readers = {
        found.member: (len(found.asserts), len(found.guards))
        for found in disagreeing_readers([source], 2)
    }
    # Only a .h is read for declarations, so the fixture is named as one.
    header = source_from(
        "pair_symmetry_fixture.h", FIXTURE_HEADER.read_text(encoding="utf-8")
    )
    writers = {found.writer for found in unpaired_verbs([header])}
    if readers != FIXTURE_READERS or writers != FIXTURE_WRITERS:
        print(
            f"self-test FAILED: wanted {FIXTURE_READERS} and "
            f"{FIXTURE_WRITERS}, reported {readers} and {writers}"
        )
        return 1
    print(
        f"self-test: {len(readers)} of {len(FIXTURE_READERS)} members, "
        f"counts exact; {len(writers)} of {len(FIXTURE_WRITERS)} writers"
    )
    return 0


def places_text(places: Sequence[Place]) -> str:
    """Return the first four places, then ... when there are more.

    Example:
        >>> places_text([Place("A.cpp", 3)])
        'A.cpp:3'
        >>> places_text([Place("A.cpp", 3)] * 5)
        'A.cpp:3, A.cpp:3, A.cpp:3, A.cpp:3 ...'

    """
    first = ", ".join(f"{place.file}:{place.line}" for place in places[:4])
    return f"{first} ..." if len(places) > 4 else first


def print_verbs(sources: Sequence[Source]) -> None:
    """Print the unpaired verbs.

    Example:
        >>> print_verbs([source_from("A.cpp", "save_map(out);")])
        <BLANKLINE>
        UNPAIRED VERB: 1
          A.cpp:1  save_map  has no  load_map

    """
    verbs = unpaired_verbs(sources)
    print(f"\nUNPAIRED VERB: {len(verbs)}")
    for each in verbs:
        print(
            f"  {each.place.file}:{each.place.line}  {each.writer}  has no  "
            f"{each.reader}"
        )


def print_guards(sources: Sequence[Source], least_guards: int) -> None:
    """Print the members whose readers disagree.

    Example:
        >>> print_guards([], 2)
        <BLANKLINE>
        READERS DISAGREE: 0 members asserted at some sites and guarded at \
others

    """
    disagreements = disagreeing_readers(sources, least_guards)
    print(
        f"\nREADERS DISAGREE: {len(disagreements)} members asserted at some "
        "sites and guarded at others"
    )
    for each in disagreements:
        print(
            f"  {each.member}  asserted {len(each.asserts)}x, "
            f"guarded {len(each.guards)}x"
        )
        print(f"      asserts: {places_text(each.asserts)}")
        print(f"      guards:  {places_text(each.guards)}")


def main() -> int:
    """Print the checks asked for, both when none is named.

    Example:
        >>> sys.argv = ["pair_symmetry.py", "--self-test"]
        >>> main()
        self-test: 2 of 2 members, counts exact; 1 of 1 writers
        0

    """
    parser = argparse.ArgumentParser(
        description="Find missing halves of pairs, and readers that disagree."
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="check the fixtures' exact findings",
    )
    parser.add_argument(
        "--verbs", action="store_true", help="only the unpaired-verb check"
    )
    parser.add_argument(
        "--guards",
        action="store_true",
        help="only the disagreeing-readers check",
    )
    parser.add_argument(
        "--min-guards",
        type=int,
        default=2,
        help="checks a member needs before it is reported (default 2)",
    )
    parser.add_argument(
        "--root",
        type=pathlib.Path,
        default=pathlib.Path("src"),
        help="folder to read (default src)",
    )
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()
    if not arguments.root.is_dir():
        print(f"no such directory: {arguments.root}", file=sys.stderr)
        return 2

    sources = read_sources(arguments.root)
    print(f"pair symmetry over {len(sources)} files in {arguments.root}/")
    if arguments.verbs or not arguments.guards:
        print_verbs(sources)
    if arguments.guards or not arguments.verbs:
        print_guards(sources, arguments.min_guards)
    return 0


if __name__ == "__main__":
    sys.exit(main())
