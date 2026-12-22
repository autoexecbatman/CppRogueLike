"""Index every C++ file in a directory by the comment block it opens with.

A file here opens with a comment saying what it is and how to use it. This
puts those blocks on one page, and lists the files that have none.

    python docs/build_index.py                   writes docs/src_index.html
    python docs/build_index.py --out other.html  writes it elsewhere
    python docs/build_index.py --check           reports, writes nothing
    python docs/build_index.py --source other    reads another directory

Exit codes: 0 every file has a block, 1 one has none or there is nothing to
read.

Example, a directory of two files:

    $ python docs/build_index.py --check --source trial
      Loot.cpp                         no documentation block
    1 of 2 documented, 1 show usage

Entry points for callers:
    extract_block   the opening block of one file's text, markers removed
    source_files    the C++ files a page covers, which api_surface shares
    collect         every file with its block
    render          the page

WHAT IT CANNOT SEE. Presence is all it measures: a block with a wrong example
counts the same as a good one.
"""

import argparse
import html
import sys
from collections.abc import Iterable, Sequence
from dataclasses import dataclass
from pathlib import Path

import doc_page

EMPTY_NOTE = "no documentation block"


@dataclass(frozen=True)
class SourceFile:
    """One file and its opening block, comment markers removed.

    Example:
        >>> file = SourceFile("Map.h", 40, ("What it is.", "Usage:"))
        >>> file.has_usage
        True

    """

    name: str
    line_count: int
    block: tuple[str, ...]

    @property
    def has_usage(self) -> bool:
        """Whether a line of the block opens with Usage or Example.

        Example:
            >>> SourceFile("Map.h", 9, ("Usage, from Game.cpp:",)).has_usage
            True
            >>> SourceFile("Map.h", 9, ("What it is.",)).has_usage
            False

        """
        return any(
            line.startswith(("Usage", "Example")) for line in self.block
        )


@dataclass(frozen=True)
class Module:
    """A header and the .cpp of the same name, None when there is none.

    Example:
        >>> Module(SourceFile("Map.h", 9, ()), None).source is None
        True

    """

    header: SourceFile
    source: SourceFile | None


def is_skippable(line: str) -> bool:
    """Return whether a line may stand above the opening block.

    Blank lines and preprocessor lines may. Anything else is code.

    Example:
        >>> is_skippable("#pragma once"), is_skippable("")
        (True, True)
        >>> is_skippable("class Foo;")
        False

    """
    stripped = line.strip()
    return not stripped or stripped.startswith("#")


def strip_marker(line: str) -> str:
    """Return a // comment line without its marker, indentation kept.

    Example:
        >>> strip_marker("// What it is.")
        'What it is.'
        >>> strip_marker("//     call();")
        '    call();'

    """
    return line.removeprefix("//").removeprefix(" ").rstrip()


def extract_block(text: str) -> list[str]:
    r"""Return the lines of a file's opening comment, or none.

    It is the first run of // lines starting in the first column, with no
    code above it. An indented comment belongs to code, so it is not one.

    Example:
        >>> extract_block("#pragma once\n\n// What.\n// More.\nclass Foo;")
        ['What.', 'More.']
        >>> extract_block("// What.\n\n// About Foo.\nclass Foo;")
        ['What.']
        >>> extract_block("class Foo;\n// Too late.")
        []

    """
    block: list[str] = []
    for line in text.splitlines():
        if line.startswith("//"):
            block.append(strip_marker(line))
        elif block or not is_skippable(line):
            break
    return block


def source_files(source_directory: Path, suffix: str) -> list[Path]:
    """Return the files with a suffix, sorted, at any depth.

    Leaves out Visual Studio's Debug output and .test.cpp files, which no
    build compiles.

    Example:
        >>> import tempfile
        >>> with tempfile.TemporaryDirectory() as folder:
        ...     (Path(folder) / "Debug").mkdir()
        ...     for name in ("b.cpp", "a.cpp", "a.test.cpp", "Debug/c.cpp"):
        ...         (Path(folder) / name).touch()
        ...     [path.name for path in source_files(Path(folder), ".cpp")]
        ['a.cpp', 'b.cpp']

    """
    return [
        path
        for path in sorted(source_directory.rglob(f"*{suffix}"))
        if "Debug" not in path.parts and not path.name.endswith(".test.cpp")
    ]


def collect(source_directory: Path) -> list[SourceFile]:
    """Return every header, then every .cpp, with its opening block.

    Example:
        >>> files = collect(Path("src"))
        >>> next(file.name for file in files if file.name == "Map.h")
        'Map.h'

    """
    files = []
    for suffix in (".h", ".cpp"):
        for path in source_files(source_directory, suffix):
            # Some files open with a byte order mark, which utf-8-sig drops.
            text = path.read_text(encoding="utf-8-sig")
            block = tuple(extract_block(text))
            files.append(SourceFile(path.name, len(text.splitlines()), block))
    return files


def pair_up(
    files: Sequence[SourceFile],
) -> tuple[list[Module], list[SourceFile]]:
    """Return the modules, and the .cpp files that have no header.

    Example:
        >>> names = ("Map.h", "Map.cpp", "main.cpp")
        >>> modules, programs = pair_up([SourceFile(n, 1, ()) for n in names])
        >>> [(m.header.name, m.source.name) for m in modules]
        [('Map.h', 'Map.cpp')]
        >>> [file.name for file in programs]
        ['main.cpp']

    """
    sources = {
        file.name.removesuffix(".cpp"): file
        for file in files
        if file.name.endswith(".cpp")
    }
    modules = [
        Module(file, sources.pop(file.name.removesuffix(".h"), None))
        for file in files
        if file.name.endswith(".h")
    ]
    return modules, list(sources.values())


def block_html(file: SourceFile) -> str:
    """Return a file's block as HTML, or the note that it has none.

    Example:
        >>> block_html(SourceFile("Map.h", 9, ("What it is.",)))
        '<p>What it is.</p>'
        >>> block_html(SourceFile("Map.h", 9, ()))
        '<span class="missing">no documentation block</span>'

    """
    return doc_page.render_comment(
        doc_page.segments_from_lines(file.block), EMPTY_NOTE
    )


def side(file: SourceFile | None, role: str) -> str:
    """Return one half of a module as HTML.

    A missing file still gets its half, which says so.

    Example:
        >>> 'href="src_api.html#Map.h"' in side(
        ...     SourceFile("Map.h", 9, ()), "header")
        True
        >>> "the header stands alone" in side(None, "implementation")
        True

    Args:
        file: the file, or None when it does not exist.
        role: what to label the half, "header" or "implementation".

    """
    if file is None:
        return (
            f'<div class="side empty"><div class="role">{role}</div>'
            '<p class="missing">none - the header stands alone</p></div>'
        )
    name = html.escape(file.name)
    label = f"<code>{name}</code>"
    if doc_page.anchor_exists(file.name):
        label = f'<a href="src_api.html#{name}">{label}</a>'
    usage = ' <span class="tag">usage</span>' if file.has_usage else ""
    return (
        f'<div class="side"><div class="role">{role}</div>'
        f'<div class="filename">{label}'
        f'<span class="num">{file.line_count} lines</span>{usage}</div>'
        f"<div>{block_html(file)}</div></div>"
    )


def programs_table(files: Iterable[SourceFile]) -> str:
    """Return the table of .cpp files that have no header.

    Example:
        >>> table = programs_table([SourceFile("main.cpp", 80, ("Usage",))])
        >>> "<code>main.cpp</code>" in table, ">yes</td>" in table
        (True, True)

    """
    rows = "\n".join(
        f"<tr><td><code>{html.escape(file.name)}</code></td>"
        f"<td>{block_html(file)}</td>"
        f'<td class="num">{file.line_count}</td>'
        f'<td class="num">{"yes" if file.has_usage else "-"}</td></tr>'
        for file in files
    )
    return (
        '<div class="scroll"><table><thead><tr>'
        "<th>File</th><th>What it is</th><th>Lines</th><th>Usage</th>"
        f"</tr></thead><tbody>\n{rows}\n</tbody></table></div>"
    )


def render(files: Sequence[SourceFile], label: str, stamp: str) -> str:
    """Return the whole page.

    Example:
        >>> page = render([SourceFile("Map.h", 9, ("What.",))], "src", "")
        >>> "1 files. 1 carry a documentation block, 0 show usage." in page
        True
        >>> "<h2>Programs" in page
        False

    Args:
        files: what collect returned.
        label: what the heading calls the directory.
        stamp: what doc_page.source_stamp returned, or empty.

    """
    documented = sum(1 for file in files if file.block)
    with_usage = sum(1 for file in files if file.has_usage)
    modules, programs = pair_up(files)
    parts = [
        doc_page.head(f"{label} index", "files", stamp),
        f"<h1>{html.escape(label)}</h1>",
        f'<p class="sub">{len(files)} files. {documented} carry a '
        f"documentation block, {with_usage} show usage. Generated - "
        "regenerate rather than edit.</p>",
        f'<h2>Modules <span class="meta">({len(modules)})</span></h2>',
        '<p class="meta">Header and implementation together: what the module '
        "promises, and how it keeps the promise. Every header name links to "
        "its declarations.</p>",
    ]
    for module in modules:
        header = side(module.header, "header")
        source = side(module.source, "implementation")
        parts.append(f'<div class="pair">\n{header}\n{source}\n</div>')
    if programs:
        count = f'<span class="meta">({len(programs)})</span>'
        parts.append(f"<h2>Programs {count}</h2>")
        parts.append(programs_table(programs))
    parts.append(
        doc_page.foot(
            "Presence is all this measures. Whether a block is any good is "
            "settled by reading it. Header names link to what they declare."
        )
    )
    return "\n".join(parts)


def main() -> int:
    """Write the page unless only checking, and return the exit code.

    Example:
        >>> sys.argv = ["build_index.py", "--source", "no_such_directory"]
        >>> main()
        no such directory: no_such_directory
        1

    """
    parser = argparse.ArgumentParser(
        description="Index C++ files by the comment block they open with."
    )
    parser.add_argument("--source", default="src", help="directory to index")
    parser.add_argument(
        "--out", default="docs/src_index.html", help="page to write"
    )
    parser.add_argument(
        "--check", action="store_true", help="report, write nothing"
    )
    arguments = parser.parse_args()

    source_directory = Path(arguments.source)
    if not source_directory.is_dir():
        print(f"no such directory: {arguments.source}")
        return 1
    files = collect(source_directory)
    if not files:
        print(f"no sources found in {arguments.source}")
        return 1

    # The findings come first, so the summary line cannot hide them.
    bare = [file.name for file in files if not file.block]
    for name in bare:
        print(f"  {name:<32} {EMPTY_NOTE}")

    if not arguments.check:
        stamp = doc_page.source_stamp(source_directory)
        out_path = Path(arguments.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        page = render(files, arguments.source, stamp)
        out_path.write_text(page, encoding="utf-8", newline="\r\n")
        print(f"wrote {arguments.out}")

    with_usage = sum(1 for file in files if file.has_usage)
    print(
        f"{len(files) - len(bare)} of {len(files)} documented, "
        f"{with_usage} show usage"
    )
    return 1 if bare else 0


if __name__ == "__main__":
    sys.exit(main())
