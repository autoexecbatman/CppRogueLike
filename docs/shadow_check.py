"""Report Clang -Wshadow warnings in src/, compiled as the web build does.

A rename that compiles can still change behaviour by name hiding: a renamed
member hides, or is hidden by, a local or a parameter. Comparing this report
on the touched files before and after a rename shows that none was added.

    python docs/shadow_check.py src/MenuSell.cpp   # those files only
    python docs/shadow_check.py --all              # every src/*.cpp
    python docs/shadow_check.py --self-test        # one planted shadow

It needs a configured build-web-warn/ and the emsdk on PATH, so source
emsdk_env.sh first. Each file is compiled with its own command from
build-web-warn/compile_commands.json, checking syntax only, so nothing is
written. Each warning under src/ prints once, then the total. It exits 0
whatever it finds; --self-test exits 1 on a wrong count. A file missing from
the database, or one that does not compile, stops it with an error.

Example, on a file with no shadow:

    $ python docs/shadow_check.py src/MenuSell.cpp
    0 -Wshadow warnings under src/ across 1 unit

A warning prints as the compiler words it. The one --self-test plants
reads, on one line and after its folder:

    shadow_probe.cpp:29:16: warning: declaration shadows a local
    variable [-Wshadow]

A caller other than main uses report(entries), with the entries from
named_entries(names) or source_entries().

FALSIFIED. --self-test plants `const int record` in a copy of a file whose
function has a parameter named record, and requires exactly that warning.
With a planted name that shadows nothing, and with the function missing, it
failed, 2026-10-31.
"""

import argparse
import json
import pathlib
import shlex
import subprocess
import sys
import tempfile
from collections.abc import Sequence
from dataclasses import dataclass
from typing import TypedDict, cast

ROOT = pathlib.Path(__file__).resolve().parent.parent
DATABASE = ROOT / "build-web-warn" / "compile_commands.json"
SHADOW_ONLY = ("-fsyntax-only", "-Wno-everything", "-Wshadow")

# The self-test's file, the function in it, and the line planted there.
PROBE_SOURCE = "src/TileRefJson.cpp"
PROBE_SIGNATURE = "TileRef parse_tile(const nlohmann::json& record)"
PROBE_LINE = "{ const int record = 0; (void)record; } // planted"


class Entry(TypedDict):
    """The fields of one compile database entry that this script reads."""

    directory: str
    file: str
    command: str


@dataclass(frozen=True)
class PlantedProbe:
    """A source text with PROBE_LINE planted in it, and that line's number."""

    text: str
    line: int


def planted_copy(original: str) -> PlantedProbe | None:
    r"""Return original with PROBE_LINE opening PROBE_SIGNATURE's body.

    Returns None unless the signature is on exactly one line and the body's
    brace is alone on the next.

    Example:
        >>> body = PROBE_SIGNATURE + "\n{\n}\n"
        >>> planted_copy(body).line
        3
        >>> planted_copy("int unrelated();\n")

    """
    newline = "\r\n" if "\r\n" in original else "\n"
    lines = original.split(newline)
    # The formatter owns the indent, so the signature is matched without it.
    sites = [
        index
        for index, line in enumerate(lines)
        if line.strip() == PROBE_SIGNATURE
    ]
    if len(sites) != 1:
        return None
    brace_index = sites[0] + 1
    if brace_index >= len(lines) or lines[brace_index].strip() != "{":
        return None
    indent = lines[brace_index].split("{")[0] + "\t"
    lines.insert(brace_index + 1, indent + PROBE_LINE)
    # Lines are numbered from 1, so the inserted index is one short.
    return PlantedProbe(newline.join(lines), brace_index + 2)


def normalise(path: str | pathlib.Path) -> str:
    r"""Return a path in lower case with forward slashes, for comparing.

    Example:
        >>> normalise("E:\\repo\\Src\\A.cpp")
        'e:/repo/src/a.cpp'

    """
    return str(path).replace("\\", "/").lower()


def compiler_arguments(command: str) -> list[str]:
    r"""Return a database command's arguments, without -o and its file.

    Example:
        >>> compiler_arguments('"C:\\em++" -c a.cpp -o a.o')
        ['C:\\em++', '-c', 'a.cpp']

    """
    # POSIX splitting would read a Windows path's backslashes as escapes.
    arguments = [part.strip('"') for part in shlex.split(command, posix=False)]
    if "-o" in arguments:
        output = arguments.index("-o")
        del arguments[output : output + 2]
    return arguments


def compiler_output(entry: Entry, source: pathlib.Path) -> str:
    """Return what the compiler prints for source, compiled as the entry is.

    A compile that fails raises RuntimeError, since it reported nothing.

    Example:
        >>> entry = named_entries(["src/MenuSell.cpp"])[0]
        >>> compiler_output(entry, ROOT / "src" / "MenuSell.cpp")
        ''

    """
    arguments = [
        str(source)
        if normalise(argument) == normalise(entry["file"])
        else argument
        for argument in compiler_arguments(entry["command"])
    ]
    # A copy lying outside src/ still finds the headers it includes.
    arguments += ["-iquote", str(ROOT / "src"), *SHADOW_ONLY]
    finished = subprocess.run(
        arguments,
        cwd=entry["directory"],
        capture_output=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    if finished.returncode != 0:
        raise RuntimeError(
            f"compile failed ({finished.returncode}) for {source}:\n"
            f"{finished.stderr[-2000:]}"
        )
    return finished.stderr


def shadow_warnings(printed: str, wanted: str) -> list[str]:
    r"""Return the shadow warnings whose line names the wanted path part.

    Example:
        >>> line = "C:\\src\\A.cpp:3:5: warning: hides x [-Wshadow]"
        >>> shadow_warnings(line, "/src/")
        ['C:/src/A.cpp:3:5: warning: hides x [-Wshadow]']
        >>> shadow_warnings(line, "/tests/")
        []

    """
    return [
        line.replace("\\", "/")
        for line in printed.splitlines()
        if "warning:" in line
        and "[-Wshadow" in line
        and normalise(wanted) in normalise(line)
    ]


def database_entries() -> list[Entry]:
    """Return every entry of the web build's compile database.

    A tree with no configured build-web-warn/ raises FileNotFoundError.

    Example:
        >>> sorted(database_entries()[0])
        ['command', 'directory', 'file', 'output']

    """
    return cast(
        "list[Entry]", json.loads(DATABASE.read_text(encoding="utf-8"))
    )


def source_entries() -> list[Entry]:
    """Return the database entry of every .cpp file under src/.

    Example:
        >>> all("src" in entry["file"] for entry in source_entries())
        True

    """
    return [
        entry
        for entry in database_entries()
        if "/src/" in normalise(entry["file"])
        and normalise(entry["file"]).endswith(".cpp")
    ]


def named_entries(names: Sequence[str]) -> list[Entry]:
    """Return the database entry of each file named, relative to the project.

    Exits with an error on a name the database does not hold, so a misspelt
    file cannot read as clean.

    Example:
        >>> len(named_entries(["src/MenuSell.cpp"]))
        1
        >>> named_entries(["src/Nope.cpp"])
        Traceback (most recent call last):
        ...
        SystemExit: src/Nope.cpp: 0 entries in the database, expected 1

    """
    entries = database_entries()
    chosen = []
    for name in names:
        wanted = normalise(ROOT / name)
        matches = [
            entry for entry in entries if normalise(entry["file"]) == wanted
        ]
        if len(matches) != 1:
            raise SystemExit(
                f"{name}: {len(matches)} entries in the database, expected 1"
            )
        chosen += matches
    return chosen


def report(entries: Sequence[Entry]) -> None:
    """Print each warning under src/ once, then the total.

    A shadow in a header is seen from several files and still prints once.

    Example:
        >>> report(named_entries(["src/MenuSell.cpp"]))
        0 -Wshadow warnings under src/ across 1 unit

    """
    seen = set()
    for entry in entries:
        printed = compiler_output(entry, pathlib.Path(entry["file"]))
        for warning in shadow_warnings(printed, "/src/"):
            if warning not in seen:
                seen.add(warning)
                print(warning)
    warning_word = "warning" if len(seen) == 1 else "warnings"
    unit_word = "unit" if len(entries) == 1 else "units"
    print(
        f"{len(seen)} -Wshadow {warning_word} under src/ "
        f"across {len(entries)} {unit_word}"
    )


def self_test() -> int:
    """Return 0 when one planted shadow gives exactly its warning, else 1.

    Example:
        >>> self_test()
        self-test: 1 warning, at the planted line
        0

    """
    original = (ROOT / PROBE_SOURCE).read_bytes().decode("utf-8")
    probe = planted_copy(original)
    if probe is None:
        print(
            f"self-test FAILED: {PROBE_SOURCE} has no single "
            f"'{PROBE_SIGNATURE}' with its body's brace on the next line"
        )
        return 1

    with tempfile.TemporaryDirectory() as folder:
        copy = pathlib.Path(folder) / "shadow_probe.cpp"
        copy.write_bytes(probe.text.encode("utf-8"))
        printed = compiler_output(named_entries([PROBE_SOURCE])[0], copy)

    # The copy lies outside src/, so its warnings are found by its name.
    warnings = shadow_warnings(printed, copy.name)
    place = f"{copy.name}:{probe.line}:"
    if len(warnings) != 1 or place not in warnings[0]:
        print(
            f"self-test FAILED: expected one warning at line {probe.line}, "
            f"got {warnings}"
        )
        return 1
    print("self-test: 1 warning, at the planted line")
    return 0


def main() -> int:
    """Report on the files the command line names; exit 2 when it names none.

    Example:
        >>> sys.argv = ["shadow_check.py", "src/MenuSell.cpp"]
        >>> main()
        0 -Wshadow warnings under src/ across 1 unit
        0

    """
    parser = argparse.ArgumentParser(
        description="Report Clang -Wshadow warnings in src/."
    )
    parser.add_argument(
        "files", nargs="*", help="files to check, such as src/MenuSell.cpp"
    )
    parser.add_argument(
        "--all", action="store_true", help="check every src/*.cpp"
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="plant one shadow and require exactly it",
    )
    options = parser.parse_args()
    if options.self_test:
        return self_test()
    if not options.all and not options.files:
        parser.error("name src/ files, or pass --all or --self-test")
    report(source_entries() if options.all else named_entries(options.files))
    return 0


if __name__ == "__main__":
    sys.exit(main())
