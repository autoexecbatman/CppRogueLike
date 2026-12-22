"""Find assumptions the code makes that nothing states.

An assertion nobody wrote cannot fail, which is a larger hole than one nobody
has watched fire. Three checks look for three shapes of it.

    python docs/missing_assertions.py                # all three
    python docs/missing_assertions.py --owned        # loops over owned items
    python docs/missing_assertions.py --documented   # preconditions in prose
    python docs/missing_assertions.py --pointers     # pointer parameters
    python docs/missing_assertions.py --root FOLDER  # that folder, not src/
    python docs/missing_assertions.py --self-test    # the fixture's loops

It reports and never gates: 0 whatever it finds, 2 when the folder does not
exist.

Example, over a folder holding only this script's fixture, copied to
trial/Loops.cpp:

    $ python docs/missing_assertions.py --owned --root trial
    missing assertions over 1 files in trial/

    OWNED ELEMENT REACHED WITH NEITHER ASSERT NOR CHECK: 6
      Loops.cpp:29  creature of *ctx.creatures
          creature->render(ctx); // REPORT
      Loops.cpp:40  item of *ctx.items
          item->use(ctx); // REPORT
      Loops.cpp:52  item of *ctx.items
          item->use(ctx); // REPORT
      Loops.cpp:63  creature of *ctx.creatures
          creature->render(ctx); // REPORT
      Loops.cpp:72  creature of creatures
          creature->render(); // REPORT
      Loops.cpp:81  creature of creatures
          creature->render(name); // REPORT

A caller other than main uses read_sources(folder), or source_from(name,
text), then owned_element_loops, documented_preconditions or
pointer_parameters. statement_at and joined_code read a wrapped statement.

OWNED ELEMENT. A range-based loop that reaches through an element with neither
an assert nor a check. An assert over the whole container just above the loop
counts. So does a guard, since somebody decided on it; pair_symmetry.py
--guards reports a thing guarded in one place and asserted in another.

DOCUMENTED PRECONDITION. A function whose own comment says the caller must do
something first and whose body asserts nothing. The contract sits on the
declaration in Thing.h and the body in Thing.cpp, so Thing::name is followed
across the two.

POINTER PARAMETER. A function reaching through a raw pointer parameter with
neither an assert nor a check.

FALSIFIED. Each check was driven from absent to present and back, 2026-10-01.
docs/missing_assertions_fixture.cpp.txt marks the loops that must report, and
docs/missing_assertions_mutations.json breaks the reading of asserts through
mutate.py. The examples below hold a case that reports and one that does not
for every rule.

WHAT IT CANNOT SEE. It reads text, not types, so a count can be wrong either
way. Too high: a check counts only when it opens the condition, so
if (item == nullptr) and if (ready && item) read as none. An assert counts
only up to its first closing parenthesis, so assert(ready(x) && item) misses
item. An assert inside a helper or a constructor is not read either.
Too low: one check of an item anywhere in the body excuses every use of it.
"""

import argparse
import pathlib
import re
import sys
from collections.abc import Iterable, Sequence
from dataclasses import dataclass

from cpp_text import blank

FIXTURE = (
    pathlib.Path(__file__).resolve().parent
    / "missing_assertions_fixture.cpp.txt"
)

# How far above a loop an assert over its container may stand.
LOOK_BACK = 6
# How many lines a body, and the comment above a function, are read for.
MAX_BODY = 160
MAX_COMMENT = 23
# A function on fewer lines than this is not read.
LEAST_BODY = 3

LOOP = re.compile(r"\bfor\s*\(")
# The element, or a binding's names in brackets, then the container. A
# double colon belongs to a type.
RANGE_FOR = re.compile(
    r"\bfor\s*\([^;()]*?[\s&*](\w+|\[[^\]]*\])\s*:(?!:)\s*([^)]+)\)"
)

# What may follow a parameter list before a body or a semicolon.
QUALIFIERS = r"(?:const\s*)?(?:noexcept\s*)?(?:override\s*)?"

# Qualifiers the formatter left on the line below a parameter list.
WRAPPED_QUALIFIERS = re.compile(r"\s*(?:const|noexcept|override|final)\b")

# A definition's opening line, which holds no semicolon.
DEFINITION = re.compile(
    r"^[A-Za-z_][\w:<>,&*\s\[\]]*?\b([A-Za-z_]\w*)\s*\(([^;{]*)\)\s*"
    + QUALIFIERS
    + r"\{?\s*$"
)

# A member's declaration in a header: the same shape, ending in a semicolon.
DECLARATION = re.compile(
    r"^\s*(?:\[\[nodiscard\]\]\s*)?[\w:<>,&*\s\[\]]*?\b(\w+)\s*\(([^;{]*)\)\s*"
    + QUALIFIERS
    + r";\s*$"
)

POINTER_PARAMETER = re.compile(
    r"(?:^|,)\s*(?:const\s+)?[A-Za-z_]\w*(?:::\w+)*\s*\*\s*(\w+)\s*(?:,|$)"
)

# Prose stating a precondition. "only after" needs a call as its subject:
# "call this only after load()" binds the caller, while "shows the label only
# after the save" describes the function.
PRECONDITION = re.compile(
    r"\b(must be called|must have|must be set|must already|caller must"
    r"|requires that|only valid|before any|has to be called|expects a"
    r"|expects the|call(?:ed|ing)?\b[^.;]{0,30}?\bonly after)\b",
    re.IGNORECASE,
)

# A dereferencing star opens an expression; a multiplying one follows a value.
STAR_OPENS = r"(?:^|[=,(\[;{}&|!?:<>+\-*/%]|\breturn\b)\s*"


@dataclass(frozen=True)
class Source:
    """One file: its lines, and the same lines with only code left."""

    name: str
    lines: tuple[str, ...]
    code: tuple[str, ...]


@dataclass(frozen=True)
class OwnedElement:
    """A loop's element reached with neither an assert nor a check."""

    file: str
    line: int
    element: str
    container: str
    text: str


@dataclass(frozen=True, order=True)
class Precondition:
    """A function whose comment asks for something its body never asserts."""

    file: str
    line: int
    function: str
    comment: str


@dataclass(frozen=True)
class PointerParameter:
    """A pointer parameter reached with neither an assert nor a check."""

    file: str
    line: int
    function: str
    parameter: str


def source_from(name: str, text: str) -> Source:
    r"""Return the text as a Source of that name.

    Example:
        >>> source_from("A.cpp", "f(); // a call").code
        ('f();          ',)

    """
    return Source(
        name, tuple(text.split("\n")), tuple(blank(text).split("\n"))
    )


def read_sources(folder: pathlib.Path) -> list[Source]:
    """Return every .cpp then every .h directly in the folder, sorted.

    Example:
        >>> sources = read_sources(FIXTURE.parent.parent / "src")
        >>> "Map.cpp" in [source.name for source in sources]
        True

    """
    paths = [*sorted(folder.glob("*.cpp")), *sorted(folder.glob("*.h"))]
    return [
        source_from(path.name, path.read_text(encoding="utf-8"))
        for path in paths
    ]


def body_range(code: Sequence[str], start: int) -> range:
    """Return the lines of the braced body that opens at or after start.

    A body that has not closed after MAX_BODY lines is cut there.

    Example:
        >>> body_range(["void f()", "{", "}", "int x;"], 0)
        range(0, 3)

    """
    limit = min(start + MAX_BODY, len(code))
    depth = 0
    is_open = False
    for index in range(start, limit):
        depth += code[index].count("{") - code[index].count("}")
        is_open = is_open or "{" in code[index]
        if is_open and depth <= 0:
            return range(start, index + 1)
    return range(start, limit)


def text_of(code: Sequence[str], lines: range) -> str:
    r"""Return those lines of the code as one text.

    Example:
        >>> text_of(["a", "b", "c"], range(1, 3))
        'b\nc'

    """
    return "\n".join(code[index] for index in lines)


def end_of(code: Sequence[str], index: int) -> int:
    """Return the line after the one closing the brackets index opens.

    Example:
        >>> end_of(["f(", "a);", "g();"], 0)
        2
        >>> end_of(["f(", "a);", "g();"], 2)
        3

    """
    depth = 0
    for end in range(index, len(code)):
        depth += code[end].count("(") - code[end].count(")")
        if depth <= 0:
            return end + 1
    return len(code)


def joined_code(code: Sequence[str], index: int) -> str:
    """Return the line at index, joined through the one closing its brackets.

    The formatter wraps a long call or declaration over several lines.

    Example:
        >>> joined_code(["f(", "a,", "b);", "g();"], 0)
        'f( a, b);'
        >>> joined_code(["g();", "h();"], 0)
        'g();'

    """
    return " ".join(code[index : end_of(code, index)])


def head_at(code: Sequence[str], index: int) -> str:
    """Return joined_code, with qualifiers wrapped below it.

    Example:
        >>> head_at(["int size(", "int a)", "const", "{"], 0)
        'int size( int a) const'
        >>> head_at(["int size()", "{"], 0)
        'int size()'

    """
    end = end_of(code, index)
    if end < len(code) and WRAPPED_QUALIFIERS.match(code[end]):
        end += 1
    return " ".join(code[index:end])


def statement_at(code: Sequence[str], index: int) -> str:
    """Return the line at index, joined to its end when it opens an assert.

    A wrapped assert names its subject after the line that opens it.

    Example:
        >>> statement_at(["assert(", "creature);"], 0)
        'assert( creature);'
        >>> statement_at(["draw(", "creature);"], 0)
        'draw('

    """
    if re.match(r"\s*assert\s*\(", code[index]):
        return joined_code(code, index)
    return code[index]


def is_dereferenced(code: str, name: str) -> bool:
    """Return whether code reaches through name, or through its member.

    Example:
        >>> is_dereferenced("item->use();", "item")
        True
        >>> is_dereferenced("draw(*entry.owner);", "entry")
        True
        >>> is_dereferenced("entry.owner->use();", "entry")
        True
        >>> is_dereferenced("area = width * height;", "height")
        False

    """
    word = re.escape(name)
    arrow = rf"\b{word}(?:\.\w+)?\s*->"
    star = rf"{STAR_OPENS}\*\s*{word}\b"
    return bool(re.search(f"{arrow}|{star}", code))


def is_asserted(code: str, name: str) -> bool:
    """Return whether an assert in code names name.

    Example:
        >>> is_asserted("assert(item);", "item")
        True
        >>> is_asserted("static_assert(item);", "item")
        False

    """
    word = re.escape(name)
    return bool(re.search(rf"(?<![A-Za-z_])assert\s*\([^)]*\b{word}\b", code))


def is_guarded(code: str, name: str) -> bool:
    """Return whether an if in code opens by testing name, or its member.

    Example:
        >>> is_guarded("if (!item) { return; }", "item")
        True
        >>> is_guarded("if (item->is_new()) { return; }", "item")
        False

    """
    word = re.escape(name)
    return bool(
        re.search(rf"\bif\s*\(\s*!?\s*{word}(\.\w+)?\s*(\)|&&|\|\|)", code)
    )


def is_container_asserted(
    code: Sequence[str], loop: int, container: str
) -> bool:
    """Return whether an assert just above the loop covers its container.

    Example:
        >>> code = ["assert(all_set(items));", "for (auto& item : items)"]
        >>> is_container_asserted(code, 1, "items")
        True
        >>> is_container_asserted(code, 1, "rooms")
        False
        >>> is_container_asserted(code, 1, "all.it")  # inside items
        False
        >>> is_container_asserted(["sort(items);", code[1]], 1, "items")
        False

    """
    above = text_of(code, range(max(0, loop - LOOK_BACK), loop))
    whole = container.lstrip("*").strip()
    member = re.split(r"->|\.", whole)[-1]
    # A name of one or two letters turns up inside other words.
    is_named = whole in above or (len(member) > 2 and member in above)
    return "assert" in above and is_named


def first_bare_use(code: Sequence[str], body: range, name: str) -> int | None:
    """Return the first line in body reaching through name, or None.

    It is None too when an assert on name comes before that line.

    Example:
        >>> code = ["for (auto& item : items)", "{", "item->use();", "}"]
        >>> first_bare_use(code, range(4), "item")
        2
        >>> code[1] = "{ assert(item);"
        >>> first_bare_use(code, range(4), "item")

    """
    for index in body[1:]:
        statement = statement_at(code, index)
        if is_asserted(statement, name):
            return None
        if is_dereferenced(statement, name):
            return index
    return None


def owned_element_loops(sources: Iterable[Source]) -> list[OwnedElement]:
    r"""Return each loop reaching its element with no assert and no check.

    Example:
        >>> loop = "for (auto& item : items)\n{\n\titem->use();\n}"
        >>> [found.line for found in owned_element_loops(
        ...     [source_from("A.cpp", loop)])]
        [3]
        >>> checked = loop.replace("item->", "if (item) item->")
        >>> owned_element_loops([source_from("A.cpp", checked)])
        []

    """
    found = []
    for source in sources:
        for index, line in enumerate(source.code):
            if not LOOP.search(line):
                continue
            match = RANGE_FOR.search(joined_code(source.code, index))
            if not match:
                continue
            container = match.group(2).strip()
            if is_container_asserted(source.code, index, container):
                continue
            body = body_range(source.code, index)
            for element in re.findall(r"\w+", match.group(1)):
                if is_guarded(text_of(source.code, body), element):
                    continue
                use = first_bare_use(source.code, body, element)
                if use is None:
                    continue
                text = source.lines[use].strip()[:78]
                found.append(
                    OwnedElement(
                        source.name, use + 1, element, container, text
                    )
                )
    return found


def comment_above(lines: Sequence[str], index: int) -> str:
    """Return the // lines directly above index as one text.

    Example:
        >>> comment_above(["// Needs a map.", "// Call once.", "f();"], 2)
        'Needs a map. Call once.'
        >>> comment_above(["// Far away.", "", "f();"], 2)
        ''

    """
    said: list[str] = []
    for line in reversed(lines[max(0, index - MAX_COMMENT) : index]):
        if not line.strip().startswith("//"):
            break
        said.append(line.strip().lstrip("/ "))
    return " ".join(reversed(said))


def member_body(source: Source, name: str) -> str | None:
    r"""Return the code of Class::name in Class.cpp, None when it has none.

    src/ holds one class a file, so the file's stem is the class's name.

    Example:
        >>> source = source_from("Map.cpp", "void Map::load()\n{\n}\n")
        >>> member_body(source, "load")
        'void Map::load()\n{\n}'
        >>> member_body(source, "save")

    """
    owner = re.escape(pathlib.PurePath(source.name).stem)
    opener = re.compile(
        rf"^[A-Za-z_][\w:<>,&*\s\[\]]*?\b{owner}::{re.escape(name)}\s*\("
    )
    for index, line in enumerate(source.code):
        if opener.match(line):
            return text_of(source.code, body_range(source.code, index))
    return None


def documented_preconditions(sources: Sequence[Source]) -> list[Precondition]:
    r"""Return functions whose comment states a precondition nothing asserts.

    A declaration whose body is not in its own .cpp is left out. A contract
    on both the declaration and the definition is one finding, the header's.

    Example:
        >>> header = source_from(
        ...     "Map.h", "// Must be set first.\nvoid load(int a)\n\tconst;")
        >>> body = "// Must be set.\nvoid Map::load()\n{\n\tready();\n}"
        >>> sources = [header, source_from("Map.cpp", body)]
        >>> [(found.file, found.function)
        ...     for found in documented_preconditions(sources)]
        [('Map.h', 'load')]
        >>> [found.file
        ...     for found in documented_preconditions(sources[::-1])]
        ['Map.h']
        >>> plain = body.replace("Must be set", "Loads the level")
        >>> documented_preconditions([source_from("Map.cpp", plain)])
        []
        >>> body = body.replace("ready", "assert")
        >>> documented_preconditions([header, source_from("Map.cpp", body)])
        []

    """
    by_name = {source.name: source for source in sources}
    found: dict[tuple[str, str], Precondition] = {}
    for source in sources:
        stem = pathlib.PurePath(source.name).stem
        for index in range(len(source.code)):
            head = head_at(source.code, index)
            is_declaration = head.rstrip().endswith(";")
            shape = DECLARATION if is_declaration else DEFINITION
            match = shape.match(head)
            if not match:
                continue
            name = match.group(1)
            comment = comment_above(source.lines, index)
            if not PRECONDITION.search(comment):
                continue
            if is_declaration:
                sibling = by_name.get(f"{stem}.cpp")
                body = member_body(sibling, name) if sibling else None
            else:
                lines = body_range(source.code, index)
                is_long = len(lines) >= LEAST_BODY
                body = text_of(source.code, lines) if is_long else None
            if body is None or "assert" in body:
                continue
            if (stem, name) not in found or source.name.endswith(".h"):
                found[stem, name] = Precondition(
                    source.name, index + 1, name, comment[:100]
                )
    return sorted(found.values())


def pointer_parameters(sources: Iterable[Source]) -> list[PointerParameter]:
    r"""Return pointer parameters reached with no assert and no check.

    A function that also takes a smart pointer is left out. The parameters
    may wrap.

    Example:
        >>> text = "void f(\n\tItem* item)\n{\n\titem->use();\n}"
        >>> [found.parameter for found in pointer_parameters(
        ...     [source_from("A.cpp", text)])]
        ['item']
        >>> for old, new in (("{", "{ assert(item);"),
        ...                  ("{", "{ if (!item) { return; }"),
        ...                  ("Item*", "std::unique_ptr<Map> map, Item*")):
        ...     source = source_from("A.cpp", text.replace(old, new))
        ...     print(pointer_parameters([source]))
        []
        []
        []

    """
    found = []
    for source in sources:
        for index in range(len(source.code)):
            match = DEFINITION.match(joined_code(source.code, index))
            if not match:
                continue
            function, parameters = match.groups()
            body = body_range(source.code, index)
            is_smart = re.search("unique_ptr|shared_ptr", parameters)
            if is_smart or len(body) < LEAST_BODY:
                continue
            text = text_of(source.code, body)
            for parameter in POINTER_PARAMETER.findall(parameters):
                if is_asserted(text, parameter) or is_guarded(text, parameter):
                    continue
                # Line by line, since a star may open one.
                if any(
                    is_dereferenced(source.code[inner], parameter)
                    for inner in body
                ):
                    found.append(
                        PointerParameter(
                            source.name, index + 1, function, parameter
                        )
                    )
    return found


def self_test() -> int:
    """Return 0 when the fixture's REPORT lines are what reports, else 1.

    Example:
        >>> self_test()
        self-test: 6 of 6 loops, none missed, none extra
        0

    """
    source = source_from(FIXTURE.name, FIXTURE.read_text(encoding="utf-8"))
    wanted = {
        number
        for number, line in enumerate(source.lines, start=1)
        if line.rstrip().endswith("// REPORT")
    }
    reported = {found.line for found in owned_element_loops([source])}
    missed = sorted(wanted - reported)
    extra = sorted(reported - wanted)
    if missed or extra:
        print(f"self-test FAILED: missed lines {missed}, extra lines {extra}")
        return 1
    print(
        f"self-test: {len(reported)} of {len(wanted)} loops, "
        "none missed, none extra"
    )
    return 0


def print_owned(sources: Sequence[Source]) -> None:
    """Print the owned-element findings.

    Example:
        >>> print_owned([])
        <BLANKLINE>
        OWNED ELEMENT REACHED WITH NEITHER ASSERT NOR CHECK: 0

    """
    elements = owned_element_loops(sources)
    print("\nOWNED ELEMENT REACHED WITH NEITHER ASSERT NOR CHECK:", end=" ")
    print(len(elements))
    for each in elements:
        print(f"  {each.file}:{each.line}  {each.element} of {each.container}")
        print(f"      {each.text}")


def print_documented(sources: Sequence[Source]) -> None:
    """Print the documented-precondition findings.

    Example:
        >>> print_documented([])
        <BLANKLINE>
        PRECONDITION STATED IN PROSE AND NOT ASSERTED: 0

    """
    preconditions = documented_preconditions(sources)
    print("\nPRECONDITION STATED IN PROSE AND NOT ASSERTED:", end=" ")
    print(len(preconditions))
    for each in preconditions:
        print(f"  {each.file}:{each.line}  {each.function}")
        print(f'      "{each.comment}"')


def print_pointers(sources: Sequence[Source]) -> None:
    """Print the pointer-parameter findings.

    Example:
        >>> print_pointers([])
        <BLANKLINE>
        POINTER PARAMETER REACHED WITHOUT ASSERT OR CHECK: 0

    """
    pointers = pointer_parameters(sources)
    print("\nPOINTER PARAMETER REACHED WITHOUT ASSERT OR CHECK:", end=" ")
    print(len(pointers))
    for each in pointers:
        print(
            f"  {each.file}:{each.line}  {each.function}  reaches through  "
            f"{each.parameter}"
        )


def main() -> int:
    """Print the checks asked for, all three when none is named.

    Example:
        >>> sys.argv = ["missing_assertions.py", "--self-test"]
        >>> main()
        self-test: 6 of 6 loops, none missed, none extra
        0

    """
    parser = argparse.ArgumentParser(
        description="Find assumptions the code makes that nothing states."
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="check the fixture's exact findings",
    )
    parser.add_argument(
        "--owned", action="store_true", help="only the owned-element check"
    )
    parser.add_argument(
        "--documented",
        action="store_true",
        help="only the documented-precondition check",
    )
    parser.add_argument(
        "--pointers",
        action="store_true",
        help="only the pointer-parameter check",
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
    print(f"missing assertions over {len(sources)} files in {arguments.root}/")
    is_all = not (
        arguments.owned or arguments.documented or arguments.pointers
    )
    if arguments.owned or is_all:
        print_owned(sources)
    if arguments.documented or is_all:
        print_documented(sources)
    if arguments.pointers or is_all:
        print_pointers(sources)
    return 0


if __name__ == "__main__":
    sys.exit(main())
