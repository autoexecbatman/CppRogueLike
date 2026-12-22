"""Refuse lines a diff adds that break the 80-column rules.

The formatter holds code to 80 columns; this holds what the formatter cannot.
Only lines the diff adds are read, in .cpp and .h files under src/ and
tests/, so an old long comment waits until its line is touched.

    python docs/comment_width_check.py --staged       # before a commit
    python docs/comment_width_check.py --range A..B   # git diff A..B, in CI
    python docs/comment_width_check.py --self-test    # the fixture's lines

It exits 1 when it refuses a line, 0 when it refuses none, and 2 when git
fails.

The rules, the first three on one line and the last on two adjacent ones:

    comment   it holds a // comment and is wider than 80, a tab being 4
    padded    it is indented with spaces, after tabs or alone
    list      it ends in a comma inside a { it leaves open, the shape the
              formatter gives a wrapped braced list with no trailing comma
    stranded  it breaks after "=" and the next added line carries "; //",
              the shape the formatter gives a declaration whose trailing
              comment no longer fits; clang then loses the comment

Example, over one old commit:

    $ python docs/comment_width_check.py --range 95923ce0^..95923ce0
    src/Creature.h:451  comment (85 columns)
    src/Pickable.cpp:521  padded (69 columns)
    tests/Actor/ItemNameMessageTest.cpp:52  comment (97 columns)
    tests/Actor/ItemNameMessageTest.cpp:116  comment (104 columns)
    4 refused

A caller other than main uses findings(diff_text), which applies every rule.
added_lines reads the diff, columns measures a line, and line_rules names the
one-line rules a line breaks: is_wide_comment, is_padded and is_open_list.
is_stranded_comment is the rule on two lines.

FALSIFIED. --self-test reads docs/comment_width_check_fixture.diff.txt with
LF and with CRLF endings and requires exactly its findings. A findings() that
returned nothing missed them all, 2026-10-23. Each rule is broken in turn by
docs/comment_width_check_mutations.json through mutate.py. On the tree, the
stranded rule gave exactly the 7 sites of the namespace-indentation diff,
2026-10-31.

WHAT IT CANNOT SEE. The width of a /* */ block's lines; a list wrapped by
hand in an unformatted file; a raw string spanning lines, whose inner lines
read as code. A long code line with no comment is the formatter's business.
A comment line moved without change shows in a diff as added, and is refused.
"""

import argparse
import pathlib
import re
import subprocess
import sys
from collections.abc import Iterator
from dataclasses import dataclass

from cpp_text import blank, blank_literals

LIMIT = 80
TAB = 4

FIXTURE = (
    pathlib.Path(__file__).resolve().parent
    / "comment_width_check_fixture.diff.txt"
)
FIXTURE_FINDINGS = frozenset(
    {
        ("src/Fixture.cpp", 11, "comment"),
        ("src/Fixture.cpp", 40, "comment"),
        ("src/Fixture.cpp", 42, "comment"),
        ("src/Fixture.cpp", 44, "comment"),
        ("src/Fixture.cpp", 46, "padded"),
        ("src/Fixture.cpp", 48, "padded"),
        ("src/Fixture.cpp", 49, "list"),
        ("src/Fixture.cpp", 56, "list"),
        ("src/Fixture.cpp", 58, "comment"),
        ("tests/Fixture.h", 1, "comment"),
        ("src/Last.cpp", 6, "padded"),
        ("src/Stranded.cpp", 1, "stranded"),
    }
)

CHECKED_PATH = re.compile(r"(?:src|tests)/.*\.(?:cpp|h)")
HUNK = re.compile(r"@@ -\d+(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")
PADDED = re.compile(r"(?:\t+ +| +)\S")


@dataclass(frozen=True)
class AddedLine:
    """One line a diff adds: its file, its number there, and its text."""

    path: str
    line: int
    text: str


@dataclass(frozen=True)
class Finding:
    """One refused line: where it is, which rule, and its width."""

    path: str
    line: int
    rule: str
    columns: int


def columns(text: str) -> int:
    r"""Return the width of text, a tab advancing to the next multiple of 4.

    Example:
        >>> columns("\tab")
        6
        >>> columns("ab\tc")  # the tab fills columns 3 and 4
        5

    """
    width = 0
    for character in text:
        if character == "\t":
            width += TAB - width % TAB
        else:
            width += 1
    return width


def added_lines(diff_text: str) -> Iterator[AddedLine]:
    r"""Yield each added line of a checked file, without its line ending.

    Example:
        >>> diff = "+++ b/src/A.cpp\n@@ -0,0 +7,1 @@\n+\tint x;\n"
        >>> list(added_lines(diff))
        [AddedLine(path='src/A.cpp', line=7, text='\tint x;')]
        >>> list(added_lines(diff.replace("src", "docs")))  # not checked
        []

    """
    path = None
    line = 0
    old_left = new_left = 0
    for raw in diff_text.split("\n"):
        text = raw.removesuffix("\r")
        # Inside a hunk its counts decide, so an added "++x" is no header.
        if old_left or new_left:
            if text.startswith("+"):
                new_left -= 1
                if path:
                    yield AddedLine(path, line, text[1:])
                line += 1
            elif text.startswith("-"):
                old_left -= 1
            elif text.startswith(" "):
                old_left -= 1
                new_left -= 1
                line += 1
            continue
        if text.startswith("+++ "):
            name = text[4:].removeprefix("b/")
            path = name if CHECKED_PATH.fullmatch(name) else None
            continue
        header = HUNK.match(text)
        if header:
            # Git leaves a count of 1 out of the header.
            old_left = int(header.group(1) or 1)
            line = int(header.group(2))
            new_left = int(header.group(3) or 1)


def is_wide_comment(text: str) -> bool:
    r"""Return whether the line holds a // comment and is wider than 80.

    Example:
        >>> is_wide_comment("\t// " + "x" * 74)  # 81 columns
        True
        >>> is_wide_comment('\ts = "http://' + "x" * 80 + '";')
        False

    """
    return "//" in blank_literals(text) and columns(text) > LIMIT


def is_padded(text: str) -> bool:
    r"""Return whether the line is indented with spaces, after tabs or alone.

    Example:
        >>> is_padded("\t\t    value);")
        True
        >>> is_padded("\t\tvalue);")
        False

    """
    return PADDED.match(text) is not None


def is_open_list(text: str) -> bool:
    r"""Return whether the line ends in a comma inside a { it leaves open.

    Example:
        >>> is_open_list("\tconst Pair pair = Pair{ first,")
        True
        >>> is_open_list("\tcall(Pair{ first, second },")
        False
        >>> is_open_list("\tconst Pair pair = Pair{")  # no comma
        False

    """
    code = blank(text).rstrip()
    if not code.endswith(","):
        return False
    # A } that closes an earlier line's { leaves nothing open here.
    depth = 0
    for character in code:
        if character == "{":
            depth += 1
        elif character == "}" and depth:
            depth -= 1
    return depth > 0


def is_stranded_comment(text: str, following: str) -> bool:
    r"""Return whether text breaks after "=" and following carries "; //".

    Example:
        >>> is_stranded_comment("\tint n =", "\t\t2; // two")
        True
        >>> is_stranded_comment("\tint n =", "\t\t2;")
        False
        >>> is_stranded_comment("\tbool same = a ==", "\t\tb; // x")
        False

    """
    head = blank(text).rstrip()
    # A line ending in ==, !=, <= or >= breaks a comparison.
    if not head.endswith("=") or head[-2:-1] in ("=", "!", "<", ">"):
        return False
    return "; //" in blank_literals(following)


def line_rules(text: str) -> list[str]:
    r"""Return the name of every one-line rule the text breaks.

    Example:
        >>> line_rules("    call(Pair{ first,")
        ['padded', 'list']
        >>> line_rules("\tvalue);")
        []

    """
    rules = (
        ("comment", is_wide_comment),
        ("padded", is_padded),
        ("list", is_open_list),
    )
    return [name for name, is_refused in rules if is_refused(text)]


def findings(diff_text: str) -> list[Finding]:
    r"""Return every refused line, in the order the diff lists them.

    A line that breaks several rules is reported once for each. A stranded
    comment is reported at the line that breaks after "=".

    Example:
        >>> findings("+++ b/src/A.cpp\n@@ -0,0 +3,1 @@\n+  value);\n")
        [Finding(path='src/A.cpp', line=3, rule='padded', columns=9)]
        >>> findings("+++ b/src/A.cpp\n@@ -0,0 +3,1 @@\n+\tvalue);\n")
        []

    """
    found = []
    previous = AddedLine("", 0, "")
    for added in added_lines(diff_text):
        # The stranded rule needs both of its lines added and adjacent.
        place = (previous.path, previous.line + 1)
        is_continuation = place == (added.path, added.line)
        if is_continuation and is_stranded_comment(previous.text, added.text):
            width = columns(previous.text)
            found.append(Finding(added.path, previous.line, "stranded", width))
        width = columns(added.text)
        for rule in line_rules(added.text):
            found.append(Finding(added.path, added.line, rule, width))
        previous = added
    return found


def git_diff(selection: str) -> str:
    """Return the diff that selection names: "--cached", or a range A..B.

    Exits the program with 2 when git fails.

    Example:
        >>> git_diff("HEAD..HEAD")
        ''
        >>> git_diff("nosuchref..HEAD")
        Traceback (most recent call last):
        ...
        SystemExit: 2

    """
    command = ["git", "diff", "-U0", "--no-color", "--no-ext-diff", selection]
    # Git writes UTF-8 whatever the console's code page is.
    finished = subprocess.run(
        command, capture_output=True, encoding="utf-8", check=False
    )
    if finished.returncode != 0:
        # Standard error, so the reason never reads as a report.
        print(
            f"git failed: {' '.join(command)}\n{finished.stderr}",
            file=sys.stderr,
        )
        sys.exit(2)
    return finished.stdout


def self_test() -> int:
    """Return 0 when the fixture gives exactly FIXTURE_FINDINGS, else 1.

    Example:
        >>> self_test()
        self-test: 12 of 12 findings with LF and with CRLF, none missed, \
none extra
        0

    """
    text = FIXTURE.read_bytes().decode("utf-8").replace("\r\n", "\n")
    has_failed = False
    # A checkout may hold the fixture with either ending, so both are made.
    for ending in ("\n", "\r\n"):
        reported = {
            (finding.path, finding.line, finding.rule)
            for finding in findings(text.replace("\n", ending))
        }
        missed = sorted(FIXTURE_FINDINGS - reported)
        extra = sorted(reported - FIXTURE_FINDINGS)
        if missed or extra:
            print(
                f"self-test FAILED with {ending!r} endings: "
                f"missed {missed}, extra {extra}"
            )
            has_failed = True
    if has_failed:
        return 1
    count = len(FIXTURE_FINDINGS)
    print(
        f"self-test: {count} of {count} findings with LF and with CRLF, "
        "none missed, none extra"
    )
    return 0


def main() -> int:
    """Check the diff the command line names and return the exit code.

    Example:
        >>> sys.argv = ["comment_width_check.py", "--range", "HEAD..HEAD"]
        >>> main()
        0 refused
        0

    """
    parser = argparse.ArgumentParser(
        description="Refuse added lines that break the 80-column rules."
    )
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument(
        "--staged", action="store_true", help="check the staged diff"
    )
    source.add_argument("--range", help="check git diff over A..B")
    source.add_argument(
        "--self-test",
        action="store_true",
        help="check the fixture's exact findings",
    )
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()

    found = findings(
        git_diff("--cached" if arguments.staged else arguments.range)
    )
    for finding in found:
        print(
            f"{finding.path}:{finding.line}  {finding.rule} "
            f"({finding.columns} columns)"
        )
    print(f"{len(found)} refused")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
