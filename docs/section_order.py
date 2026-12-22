"""Find classes whose access sections are out of the house order.

The house order is private, then protected, then public. A class is reported
when a label steps back down that order, such as a `private:` after a
`public:`. Repeating a label is no finding. A struct's members before its
first label are public, so they count as an implicit public section, shown
in parentheses.

    python docs/section_order.py              # every .h and .cpp in src/
    python docs/section_order.py src/Trap.h   # just the files named
    python docs/section_order.py --check      # exit 1 on a finding

Without --check it exits 0 whatever it finds. Each finding is one line: where
the label steps back, the class, and its labels in order.

    src/GameLoopCoordinator.h:24  GameLoopCoordinator  public -> private
    src/ItemEnhancements.h:131  ItemEnhancement  (public) -> private

A caller other than main uses findings_in(path) for a file, or
findings_in_text(text) for text already read.

HOW IT READS. Comments and literals are blanked first. A `{` opens a class
body when the text since the last `;`, `{` or `}` names a class or struct,
with no `enum` before it and no parenthesis after it. Every other `{` is a
plain block. A label counts only at the top of its own class body.

FALSIFIED. GameLoopCoordinator.h and ItemEnhancements.h as they stood before
their repairs were each reported at the `private:` line and not after,
2026-10-17 and 2026-10-19. The examples below hold the harder shapes: a
nested struct, an enum class, a template and an implicit public section.

WHAT IT CANNOT SEE. A class's members before its first label are private, the
lowest rank, so they are never out of order and are not read. Macros that
expand to labels or class heads are invisible.
"""

import argparse
import pathlib
import re
import sys
from collections.abc import Sequence
from dataclasses import dataclass

from cpp_text import blank

ROOT = pathlib.Path(__file__).resolve().parent.parent

# A struct's members before its first label form a section of this name.
IMPLICIT_PUBLIC = "(public)"
LABEL = re.compile(r"\b(public|protected|private)\s*:(?!:)")
CLASS_HEAD = re.compile(r"\b(enum\s+)?(class|struct)\s+([A-Za-z_]\w*)")


@dataclass(frozen=True)
class ClassHead:
    """What opens a class body: its name, and `class` or `struct`."""

    name: str
    keyword: str


@dataclass(frozen=True)
class Section:
    """One access label in a class body, and its line."""

    label: str
    line: int


@dataclass(frozen=True)
class Scope:
    """One open brace: its class, None for a plain block, and its sections."""

    head: ClassHead | None
    sections: list[Section]


@dataclass(frozen=True)
class Finding:
    """One class out of order, at the line of the label that steps back."""

    line: int
    name: str
    labels: tuple[str, ...]


def class_opened_by(statement: str) -> ClassHead | None:
    """Return the class a `{` after statement opens, or None for a block.

    Example:
        >>> class_opened_by("class Trap : public TileFeature")
        ClassHead(name='Trap', keyword='class')
        >>> class_opened_by("template <class T> struct Box")
        ClassHead(name='Box', keyword='struct')
        >>> class_opened_by("enum class TrapType")
        >>> class_opened_by("struct Box make_box()")

    """
    heads = list(CLASS_HEAD.finditer(statement))
    if not heads:
        return None
    # The brace belongs to the last head; an earlier one is a parameter.
    last = heads[-1]
    enum_keyword, keyword, name = last.groups()
    # A parenthesis after the name means a function naming a class.
    if enum_keyword or "(" in statement[last.end() :]:
        return None
    return ClassHead(name, keyword)


def out_of_order(name: str, sections: Sequence[Section]) -> list[Finding]:
    """Return the first step down the house order in one class, or nothing.

    Example:
        >>> public, private = Section("public", 3), Section("private", 9)
        >>> out_of_order("Box", [public, private])
        [Finding(line=9, name='Box', labels=('public', 'private'))]
        >>> out_of_order("Box", [private, private, public])
        []

    """
    rank = {"private": 0, "protected": 1, "public": 2, IMPLICIT_PUBLIC: 2}
    highest = -1
    for section in sections:
        if rank[section.label] < highest:
            labels = tuple(each.label for each in sections)
            return [Finding(section.line, name, labels)]
        highest = max(highest, rank[section.label])
    return []


def findings_in_text(source: str) -> list[Finding]:
    r"""Return each class in the source whose sections are out of order.

    Example:
        >>> inner = "enum class Kind : int { ONE }; struct In { int a; };"
        >>> outer = "class A\n{\npublic:\n" + inner + "\nprivate:\n};"
        >>> findings_in_text(outer)
        [Finding(line=5, name='A', labels=('public', 'private'))]
        >>> implicit = "template <class T> struct B {\nint a;\nprivate:};"
        >>> findings_in_text(implicit)
        [Finding(line=3, name='B', labels=('(public)', 'private'))]
        >>> findings_in_text("class C { private: int a; public: int b; };")
        []

    """
    text = blank(source)
    scopes: list[Scope] = []
    found: list[Finding] = []
    statement_start = 0
    index = 0
    line = 1
    while index < len(text):
        character = text[index]
        if character == "\n":
            line += 1
        elif character == "{":
            head = class_opened_by(text[statement_start:index])
            scopes.append(Scope(head, []))
            statement_start = index + 1
        elif character == "}":
            closed = scopes.pop() if scopes else None
            if closed and closed.head:
                found += out_of_order(closed.head.name, closed.sections)
            statement_start = index + 1
        elif character == ";":
            statement_start = index + 1
        elif scopes and scopes[-1].head and not character.isspace():
            sections = scopes[-1].sections
            # The pattern's \b keeps it from matching inside a longer name.
            label = LABEL.match(text, index)
            if label:
                sections.append(Section(label.group(1), line))
                line += label.group().count("\n")
                index = label.end()
                continue
            # A struct's first member, before any label, is public.
            if scopes[-1].head.keyword == "struct" and not sections:
                sections.append(Section(IMPLICIT_PUBLIC, line))
        index += 1
    return found


def findings_in(path: pathlib.Path) -> list[Finding]:
    """Return each class in the file whose sections are out of order.

    A missing file raises FileNotFoundError.

    Example:
        >>> findings_in(ROOT / "src" / "Trap.h")
        []

    """
    return findings_in_text(path.read_text(encoding="utf-8"))


def source_files() -> list[pathlib.Path]:
    """Return every .h and .cpp file directly in src/, sorted.

    Example:
        >>> ROOT / "src" / "Trap.h" in source_files()
        True

    """
    source = ROOT / "src"
    return sorted([*source.glob("*.h"), *source.glob("*.cpp")])


def main() -> int:
    """Print the findings in the files named, then the total.

    Example:
        >>> sys.argv = ["section_order.py", str(ROOT / "src" / "Trap.h")]
        >>> main()
        0 classes out of order in 1 file
        0

    """
    parser = argparse.ArgumentParser(
        description="Find classes whose access sections are out of order."
    )
    parser.add_argument(
        "paths",
        nargs="*",
        type=pathlib.Path,
        help="files to read; every .h and .cpp in src/ when none are named",
    )
    parser.add_argument(
        "--check", action="store_true", help="exit 1 when anything is reported"
    )
    arguments = parser.parse_args()

    paths = arguments.paths or source_files()
    total = 0
    for path in paths:
        shown = path.relative_to(ROOT) if path.is_relative_to(ROOT) else path
        for finding in findings_in(path):
            labels = " -> ".join(finding.labels)
            print(
                f"{shown.as_posix()}:{finding.line}  {finding.name}  {labels}"
            )
            total += 1
    class_word = "class" if total == 1 else "classes"
    file_word = "file" if len(paths) == 1 else "files"
    print(f"{total} {class_word} out of order in {len(paths)} {file_word}")
    return 1 if arguments.check and total else 0


if __name__ == "__main__":
    sys.exit(main())
