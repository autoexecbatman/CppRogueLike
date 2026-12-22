"""Find lists kept in code: membership chains and repeated decisions.

Both shapes hold a list that every site has to be edited for when it grows,
and either can usually become data: a set, a table, a descriptor.

    python docs/dispatch_audit.py                # both reports, worst first
    python docs/dispatch_audit.py --file A.cpp   # that file instead of src/
    python docs/dispatch_audit.py --self-test    # the fixture's findings

It exits 1 when it finds anything and 0 when it finds nothing. It names a
site and does not judge it: a chain over four values can be the clearest code
there is.

MEMBERSHIP CHAIN. One statement comparing a single subject with == to 4 or
more values joined by ||, or with != joined by &&. Comparing different
subjects is a record comparison and no finding, however many there are:

    col == 0 || col == width || row == 0 || row == height

REPEATED DISPATCH. A class deciding on one subject in 3 or more of its
functions, by a switch on it or by an if-else ladder comparing it with == in
3 or more arms. A function belongs to the class in Class::name, or to the
class whose braces hold it. A free function belongs to none and never counts.

Example, on this script's own fixture, with long lines cut to fit:

    $ python docs/dispatch_audit.py --file docs/dispatch_audit_fixture.cpp.txt
    MEMBERSHIP CHAINS: one subject against 4 or more values
        5  dispatch_audit_fixture.cpp.txt:35  symbol == '#', '.', ',', '+', '~'
        4  dispatch_audit_fixture.cpp.txt:17  kind == Kind::A, Kind::B, Kind...
        4  dispatch_audit_fixture.cpp.txt:29  kind != Kind::A, Kind::B, Kind...
        4  dispatch_audit_fixture.cpp.txt:44  grid.at(index) == 1, 2, 3, 4
    REPEATED DISPATCH: one subject decided in 3 or more functions of a class
        4  Shape on kind: matches, name, sides, weight  (dispatch_audit_fixt...
    4 membership chains in 1 files
    1 repeated dispatches in 1 classes

A caller other than main uses find_chains(name, text) for one file and
find_dispatch(files) for several, keyed by name.

FALSIFIED, 2026-10-22. docs/dispatch_audit_fixture.cpp.txt marks each finding
it must give with an EXPECT comment, and --self-test fails on a missing or an
extra one. docs/dispatch_audit_mutations.json breaks each rule in turn
through mutate.py. On copies of real files, a chain cut to 3 terms stopped
reporting and a fifth class switch moved its class from 4 to 5.

WHAT IT CANNOT SEE. It reads text, not types, so x == A::B and y == A::B are
different subjects even when x and y hold one value. A chain split between a
helper and its caller, a switch inside a macro, and a decision in a free
function are invisible.
"""

import argparse
import collections
import pathlib
import re
import sys
from collections.abc import Iterator, Mapping, Sequence
from dataclasses import dataclass

from cpp_text import blank

DOCS = pathlib.Path(__file__).resolve().parent
ROOT = DOCS.parent
FIXTURE = DOCS / "dispatch_audit_fixture.cpp.txt"
LEAST_CHAIN_TERMS = 4
LEAST_DISPATCH_FUNCTIONS = 3
LEAST_LADDER_ARMS = 3

OPERAND_CHARACTER = re.compile(r"[A-Za-z0-9_.:\->\[\]]")
CONTROL_WORDS = frozenset(
    "if for while switch catch return sizeof decltype".split()
)
FUNCTION_TAIL = re.compile(
    r"\)(?:\s*(?:const|noexcept|override|final|&&|&|->\s*[\w:<>,\s*&]+))*\s*$"
)
CONSTRUCTOR_TAIL = re.compile(r"\)\s*(?:noexcept\s*)?:\s*[A-Za-z_]")
FUNCTION_NAME = re.compile(r"((?:\w+::)*)(~?\w+)\s*\(")
CLASS_HEAD = re.compile(r"\b(?:class|struct)\s+(\w+)\b[^()]*$")
# What a scan for decisions stops at: a brace, a statement's end, a decision.
EVENT = re.compile(r"[{};]|\b(?:switch|if)\s*\(")


@dataclass(frozen=True)
class Chain:
    """One membership chain: its place, its subject and the values."""

    file: str
    line: int
    subject: str
    operator: str
    values: tuple[str, ...]


@dataclass(frozen=True)
class ClassBody:
    """An open brace that holds the members of the class named."""

    name: str


@dataclass(frozen=True)
class Function:
    """A function and the class it belongs to, None for a free function."""

    owner: str | None
    name: str


@dataclass(frozen=True)
class Decision:
    """One decision a member function makes on a subject.

    An arm of an if-else ladder carries its ladder's number, counted from 1
    in each file. A switch carries None.
    """

    owner: str
    function: str
    subject: str
    ladder: int | None


@dataclass(frozen=True)
class Dispatch:
    """One subject a class decides on in several functions."""

    owner: str
    subject: str
    functions: tuple[str, ...]
    files: tuple[str, ...]


def line_of(text: str, offset: int) -> int:
    r"""Return the line, counted from 1, that holds the offset.

    Example:
        >>> line_of("a\nb", 2)
        2

    """
    return text.count("\n", 0, offset) + 1


def statements(text: str) -> Iterator[tuple[int, int]]:
    r"""Yield each statement's (start, end), split at ; { and }.

    Example:
        >>> list(statements("a;\n  b{"))
        [(0, 1), (5, 6)]

    """
    start = 0
    for match in re.finditer(r"[;{}]", text):
        segment = text[start : match.start()]
        leading = len(segment) - len(segment.lstrip())
        if segment.strip():
            yield start + leading, match.start()
        start = match.end()


def subject_before(text: str, end: int) -> str:
    """Return the operand that ends at end: a name, a member, a call.

    Example:
        >>> subject_before("if (grid.at(index) == 1", 19)
        'grid.at(index)'
        >>> subject_before("(-1) == 1", 1)  # nothing before it
        ''

    """
    index = end
    while index > 0 and text[index - 1].isspace():
        index -= 1
    stop = index
    depth = 0
    while index > 0:
        character = text[index - 1]
        if character == ")":
            depth += 1
        elif character == "(":
            if depth == 0:
                break
            depth -= 1
        elif depth == 0 and not OPERAND_CHARACTER.match(character):
            break
        index -= 1
    return "".join(text[index:stop].split())


def value_after(blanked: str, original: str, start: int) -> str:
    """Return the operand that starts at start.

    It is measured in the blanked text and read from the original, so a
    literal keeps its value.

    Example:
        >>> value_after("x == ' '", "x == '#'", 4)
        "'#'"
        >>> value_after("x == Kind::A)", "x == Kind::A)", 4)
        'Kind::A'

    """
    index = start
    while index < len(blanked) and blanked[index].isspace():
        index += 1
    begin = index
    if index < len(blanked) and blanked[index] in "'\"":
        closing = blanked.find(blanked[index], index + 1)
        index = len(blanked) if closing == -1 else closing + 1
        return original[begin:index]
    depth = 0
    while index < len(blanked):
        character = blanked[index]
        if character == "(":
            depth += 1
        elif character == ")":
            if depth == 0:
                break
            depth -= 1
        elif depth == 0 and not OPERAND_CHARACTER.match(character):
            break
        index += 1
    return " ".join(original[begin:index].split())


def chain_order(chain: Chain) -> tuple[int, str, int]:
    """Return the key that sorts chains by length, longest first.

    Example:
        >>> chain_order(Chain("a.cpp", 3, "k", "==", ("A", "B")))
        (-2, 'a.cpp', 3)

    """
    return -len(chain.values), chain.file, chain.line


def find_chains(name: str, text: str) -> list[Chain]:
    """Return every membership chain in one file, longest first.

    Example:
        >>> text = "return k == A || k == B || k == C || k == D;"
        >>> [chain.values for chain in find_chains("a.cpp", text)]
        [('A', 'B', 'C', 'D')]
        >>> find_chains("a.cpp", text.replace("||", "&&"))
        []

    """
    blanked = blank(text)
    found = []
    for start, end in statements(blanked):
        segment = blanked[start:end]
        original = text[start:end]
        for operator, joiner in (("==", "||"), ("!=", "&&")):
            # With the other joiner the comparisons are facts, not a list.
            if joiner not in segment:
                continue
            groups: dict[str, list[str]] = {}
            for match in re.finditer(re.escape(operator), segment):
                subject = subject_before(segment, match.start())
                if subject:
                    value = value_after(segment, original, match.end())
                    groups.setdefault(subject, []).append(value)
            line = line_of(blanked, start)
            for subject, values in groups.items():
                if len(values) >= LEAST_CHAIN_TERMS:
                    chain = Chain(name, line, subject, operator, tuple(values))
                    found.append(chain)
    return sorted(found, key=chain_order)


def function_opened_by(
    statement: str, enclosing: ClassBody | Function | None
) -> Function | None:
    """Return the function whose body a brace after statement opens, or None.

    enclosing is what the innermost open brace holds, None for a plain block.

    Example:
        >>> function_opened_by("int Shape::sides() const", None)
        Function(owner='Shape', name='sides')
        >>> function_opened_by("int sides() const", ClassBody("Shape"))
        Function(owner='Shape', name='sides')
        >>> function_opened_by("int sides()", None)
        Function(owner=None, name='sides')
        >>> function_opened_by("if (ready)", None)

    """
    has_tail = FUNCTION_TAIL.search(statement)
    if not has_tail and not CONSTRUCTOR_TAIL.search(statement):
        return None
    match = FUNCTION_NAME.search(statement)
    if not match or match.group(2) in CONTROL_WORDS:
        return None
    qualifiers = [part for part in match.group(1).split("::") if part]
    if qualifiers:
        return Function(qualifiers[-1], match.group(2))
    if isinstance(enclosing, ClassBody):
        return Function(enclosing.name, match.group(2))
    return Function(None, match.group(2))


def balanced_parentheses(text: str, opening: int) -> str:
    """Return the text inside the parentheses that open at opening.

    Example:
        >>> balanced_parentheses("switch (at(1)) {", 7)
        'at(1)'

    """
    depth = 0
    for index in range(opening, len(text)):
        if text[index] == "(":
            depth += 1
        elif text[index] == ")":
            depth -= 1
            if depth == 0:
                return text[opening + 1 : index]
    return text[opening + 1 :]


def decisions(text: str) -> Iterator[Decision]:
    """Yield every decision a member function makes, in order.

    Example:
        >>> list(decisions("int A::f() { switch (k) { } }"))
        [Decision(owner='A', function='f', subject='k', ladder=None)]
        >>> list(decisions("int A::f() { if (k == B) { } }"))
        [Decision(owner='A', function='f', subject='k', ladder=1)]
        >>> list(decisions("int f() { switch (k) { } }"))
        []

    """
    blanked = blank(text)
    # What each open brace holds, None for a plain block.
    scopes: list[ClassBody | Function | None] = []
    # The ladder last seen at each depth of braces.
    ladders: dict[int, int] = {}
    ladder_count = 0
    statement_start = 0
    for event in EVENT.finditer(blanked):
        position = event.start()
        # The outermost one, so a lambda's body continues it.
        function = next(
            (scope for scope in scopes if isinstance(scope, Function)), None
        )
        if event.group() in "{};":
            statement = blanked[statement_start:position]
            statement_start = position + 1
            if event.group() == "{":
                enclosing = scopes[-1] if scopes else None
                opened = function_opened_by(statement, enclosing)
                head = CLASS_HEAD.search(statement)
                if opened:
                    scopes.append(opened)
                elif head and "enum" not in statement:
                    scopes.append(ClassBody(head.group(1)))
                else:
                    scopes.append(None)
            elif event.group() == "}" and scopes:
                scopes.pop()
            continue
        if function is None or function.owner is None:
            continue
        inside = balanced_parentheses(blanked, event.end() - 1)
        if event.group().startswith("switch"):
            subject = "".join(inside.split())
            yield Decision(function.owner, function.name, subject, None)
            continue
        # An else-if continues the ladder at its depth; any other if opens one.
        is_else = blanked[:position].rstrip().endswith("else")
        depth = len(scopes)
        if not is_else or depth not in ladders:
            ladder_count += 1
            ladders[depth] = ladder_count
        before, comparison, _ = inside.partition("==")
        subject = subject_before(before, len(before)) if comparison else ""
        if subject:
            ladder = ladders[depth]
            yield Decision(function.owner, function.name, subject, ladder)


def dispatch_order(dispatch: Dispatch) -> tuple[int, str, str]:
    """Return the key that sorts findings by functions, most first.

    Example:
        >>> dispatch_order(Dispatch("A", "k", ("f", "g", "h"), ("a.cpp",)))
        (-3, 'A', 'k')

    """
    return -len(dispatch.functions), dispatch.owner, dispatch.subject


def find_dispatch(files: Mapping[str, str]) -> list[Dispatch]:
    """Return every class deciding on one subject in 3 or more functions.

    files maps each file's name to its text, since a class may span several.

    Example:
        >>> body = "() { switch (kind) { } } "
        >>> text = "".join("int A::" + name + body for name in "fgh")
        >>> [each.functions for each in find_dispatch({"a.cpp": text})]
        [('f', 'g', 'h')]
        >>> find_dispatch({"a.cpp": "int A::f" + body})
        []

    """
    counts = collections.Counter(
        (name, decision)
        for name, text in files.items()
        for decision in decisions(text)
    )
    # For each class and subject, the files each deciding function is in.
    deciders: dict[tuple[str, str], dict[str, set[str]]] = {}
    for (name, decision), count in counts.items():
        # A ladder decides from its third arm; two are an if and an else.
        if decision.ladder is None or count >= LEAST_LADDER_ARMS:
            key = (decision.owner, decision.subject)
            functions = deciders.setdefault(key, {})
            functions.setdefault(decision.function, set()).add(name)
    found = [
        Dispatch(
            owner,
            subject,
            tuple(sorted(functions)),
            tuple(sorted(set().union(*functions.values()))),
        )
        for (owner, subject), functions in deciders.items()
        if len(functions) >= LEAST_DISPATCH_FUNCTIONS
    ]
    return sorted(found, key=dispatch_order)


def expected_chains(text: str) -> set[tuple[int, str, int]]:
    """Return the (line, subject, terms) of each EXPECT CHAIN marker.

    Example:
        >>> expected_chains("return a == 1 || // EXPECT CHAIN a 4")
        {(1, 'a', 4)}

    """
    return {
        (line_of(text, match.start()), match.group(1), int(match.group(2)))
        for match in re.finditer(r"EXPECT CHAIN (\S+) (\d+)", text)
    }


def expected_dispatch(text: str) -> set[tuple[str, str, int]]:
    """Return the (class, subject, functions) of each EXPECT DISPATCH marker.

    Example:
        >>> expected_dispatch("// EXPECT DISPATCH Shape kind 3")
        {('Shape', 'kind', 3)}

    """
    return {
        (match.group(1), match.group(2), int(match.group(3)))
        for match in re.finditer(r"EXPECT DISPATCH (\w+) (\S+) (\d+)", text)
    }


def self_test() -> int:
    """Return 0 when the fixture gives exactly what it marks, else 1.

    Example:
        >>> self_test()
        self-test: 4 chains and 1 dispatches, none missed, none extra
        0

    """
    text = FIXTURE.read_text(encoding="utf-8")
    chains = {
        (chain.line, chain.subject, len(chain.values))
        for chain in find_chains(FIXTURE.name, text)
    }
    dispatches = {
        (dispatch.owner, dispatch.subject, len(dispatch.functions))
        for dispatch in find_dispatch({FIXTURE.name: text})
    }
    missed = [
        *sorted(expected_chains(text) - chains),
        *sorted(expected_dispatch(text) - dispatches),
    ]
    extra = [
        *sorted(chains - expected_chains(text)),
        *sorted(dispatches - expected_dispatch(text)),
    ]
    if missed or extra:
        print(f"self-test FAILED: missed {missed}, extra {extra}")
        return 1
    print(
        f"self-test: {len(chains)} chains and {len(dispatches)} dispatches, "
        "none missed, none extra"
    )
    return 0


def print_report(
    chains: Sequence[Chain], dispatches: Sequence[Dispatch]
) -> None:
    """Print both sections, then the two totals.

    Example:
        >>> print_report([Chain("a.cpp", 3, "k", "==", tuple("ABCD"))], [])
        MEMBERSHIP CHAINS: one subject against 4 or more values
            4  a.cpp:3  k == A, B, C, D
        REPEATED DISPATCH: one subject decided in 3 or more functions of a \
class
        1 membership chains in 1 files
        0 repeated dispatches in 0 classes

    """
    print(
        f"MEMBERSHIP CHAINS: one subject against {LEAST_CHAIN_TERMS} "
        "or more values"
    )
    for chain in chains:
        print(
            f"  {len(chain.values):3}  {chain.file}:{chain.line}  "
            f"{chain.subject} {chain.operator} {', '.join(chain.values)}"
        )
    print(
        f"REPEATED DISPATCH: one subject decided in "
        f"{LEAST_DISPATCH_FUNCTIONS} or more functions of a class"
    )
    for dispatch in dispatches:
        print(
            f"  {len(dispatch.functions):3}  {dispatch.owner} on "
            f"{dispatch.subject}: {', '.join(dispatch.functions)}  "
            f"({', '.join(dispatch.files)})"
        )
    chain_files = len({chain.file for chain in chains})
    classes = len({dispatch.owner for dispatch in dispatches})
    print(f"{len(chains)} membership chains in {chain_files} files")
    print(f"{len(dispatches)} repeated dispatches in {classes} classes")


def source_files() -> list[pathlib.Path]:
    """Return every .cpp and .h file directly in src/, sorted.

    Example:
        >>> ROOT / "src" / "Map.cpp" in source_files()
        True

    """
    source = ROOT / "src"
    return sorted([*source.glob("*.cpp"), *source.glob("*.h")])


def main() -> int:
    """Report on src/, or on the files named, and return the exit code.

    Example:
        >>> sys.argv = ["dispatch_audit.py", "--self-test"]
        >>> main()
        self-test: 4 chains and 1 dispatches, none missed, none extra
        0

    """
    parser = argparse.ArgumentParser(
        description="Find membership chains and repeated decisions."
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
        help="check the fixture's exact findings",
    )
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()

    files = {
        path.name: path.read_text(encoding="utf-8")
        for path in arguments.file or source_files()
    }
    chains = [
        chain
        for name, text in files.items()
        for chain in find_chains(name, text)
    ]
    chains.sort(key=chain_order)
    dispatches = find_dispatch(files)
    print_report(chains, dispatches)
    return 1 if chains or dispatches else 0


if __name__ == "__main__":
    sys.exit(main())
