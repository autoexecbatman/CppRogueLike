"""Report every character above 127 in the project's source and console text.

The project rule is ASCII source, comments included. Such a character prints
as garbage on a console using the system code page, and the game's font has
no glyph for it.

    python docs/non_ascii.py                    # the whole project
    python docs/non_ascii.py --file Thing.cpp   # that file instead
    python docs/non_ascii.py --self-test        # the fixture's exact hits

It exits 1 on any hit and 0 on none. A file that is not UTF-8 is a hit. It
reads the files SCANNED names: the game's source, the tables in src/json/,
the tests with their scripts and plans, the scripts in docs/, and data/.

Example, on this script's own fixture:

    $ python docs/non_ascii.py --file docs/non_ascii_fixture.cpp.txt
    docs/non_ascii_fixture.cpp.txt:1:1  U+FEFF  ZERO WIDTH NO-BREAK SPACE
    docs/non_ascii_fixture.cpp.txt:3:15  U+2014  EM DASH
    docs/non_ascii_fixture.cpp.txt:4:24  U+2192  RIGHTWARDS ARROW
    3 characters above 127 in 1 file

A caller other than main uses hits_in(text), or file_report(path) for the
lines to print about one file. scanned_files() lists the project's files.

FALSIFIED, 2026-10-18. --self-test requires exactly the three hits of
docs/non_ascii_fixture.cpp.txt: a byte order mark, an em dash in a comment
and an arrow after code. An em dash put into a src/ comment was reported at
its line and column.
"""

import argparse
import pathlib
import sys
import unicodedata
from typing import NamedTuple

DOCS = pathlib.Path(__file__).resolve().parent
ROOT = DOCS.parent

# Each folder under the root, and the patterns read in it.
SCANNED = (
    ("src", ("*.cpp", "*.h")),
    ("src/json", ("*.json",)),
    ("tests", ("**/*.cpp", "**/*.h", "**/*.ps1", "**/*.json")),
    ("docs", ("*.py",)),
    ("data", ("**/*.json",)),
)


class Hit(NamedTuple):
    """One character above 127, its line and column counted from 1."""

    line: int
    column: int
    codepoint: int


FIXTURE = DOCS / "non_ascii_fixture.cpp.txt"
FIXTURE_HITS = frozenset(
    {
        Hit(1, 1, 0xFEFF),
        Hit(3, 15, 0x2014),
        Hit(4, 24, 0x2192),
    }
)


def hits_in(text: str) -> list[Hit]:
    r"""Return every character above 127, in reading order.

    A byte order mark counts as the first character of line 1.

    Example:
        >>> hits_in("a\n// x \u2014 y")
        [Hit(line=2, column=6, codepoint=8212)]
        >>> hits_in("plain")
        []

    """
    return [
        Hit(line_number, column, ord(character))
        for line_number, line in enumerate(text.split("\n"), start=1)
        for column, character in enumerate(line, start=1)
        if ord(character) > 127
    ]


def scanned_files() -> list[pathlib.Path]:
    """Return every file the rule covers, sorted, each once.

    Example:
        >>> ROOT / "src" / "Map.cpp" in scanned_files()
        True

    """
    return sorted(
        {
            path
            for folder, patterns in SCANNED
            for pattern in patterns
            for path in (ROOT / folder).glob(pattern)
            if path.is_file()
        }
    )


def shown_path(path: pathlib.Path) -> str:
    """Return the path to print, relative to the project when inside it.

    Example:
        >>> shown_path(ROOT / "src" / "Map.cpp")
        'src/Map.cpp'
        >>> shown_path(pathlib.Path("Thing.cpp"))
        'Thing.cpp'

    """
    if path.is_relative_to(ROOT):
        return path.relative_to(ROOT).as_posix()
    return path.as_posix()


def file_report(path: pathlib.Path) -> list[str]:
    """Return one line for each hit in the file, or one when it is not UTF-8.

    A missing file raises FileNotFoundError.

    Example:
        >>> file_report(FIXTURE)[1]
        'docs/non_ascii_fixture.cpp.txt:3:15  U+2014  EM DASH'
        >>> file_report(ROOT / "src" / "Map.h")
        []

    """
    shown = shown_path(path)
    try:
        text = path.read_bytes().decode("utf-8")
    except UnicodeDecodeError as error:
        reason = f"{error.reason} at byte {error.start}"
        return [f"{shown}: not UTF-8 ({reason})"]
    return [
        f"{shown}:{hit.line}:{hit.column}  U+{hit.codepoint:04X}  "
        f"{unicodedata.name(chr(hit.codepoint), 'UNNAMED')}"
        for hit in hits_in(text)
    ]


def self_test() -> int:
    """Return 0 when the fixture gives exactly FIXTURE_HITS, else 1.

    Example:
        >>> self_test()
        self-test: 3 of 3 hits, none missed, none extra
        0

    """
    reported = set(hits_in(FIXTURE.read_bytes().decode("utf-8")))
    missed = sorted(FIXTURE_HITS - reported)
    extra = sorted(reported - FIXTURE_HITS)
    if missed or extra:
        print(f"self-test FAILED: missed {missed}, extra {extra}")
        return 1
    count = len(FIXTURE_HITS)
    print(f"self-test: {count} of {count} hits, none missed, none extra")
    return 0


def main() -> int:
    """Print the hits in the files named, then the total.

    Example:
        >>> sys.argv = ["non_ascii.py", "--file", str(ROOT / "src/Map.h")]
        >>> main()
        0 characters above 127 in 0 files
        0

    """
    parser = argparse.ArgumentParser(
        description="Report every character above 127 in the project."
    )
    parser.add_argument(
        "--file",
        action="append",
        type=pathlib.Path,
        help="read this file instead of the project; may be repeated",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="check the fixture's exact hits",
    )
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()

    reports = [file_report(path) for path in arguments.file or scanned_files()]
    for report in reports:
        for line in report:
            print(line)
    total = sum(len(report) for report in reports)
    files = sum(1 for report in reports if report)
    character_word = "character" if total == 1 else "characters"
    file_word = "file" if files == 1 else "files"
    print(f"{total} {character_word} above 127 in {files} {file_word}")
    return 1 if total else 0


if __name__ == "__main__":
    sys.exit(main())
