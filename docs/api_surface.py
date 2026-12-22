"""List what every C++ file declares, with the comment above each declaration.

libclang parses the files, so templates, access and deleted members come from
the compiler. A header gives its public declarations. A .cpp gives only what
nothing outside it can reach: its static and unnamed-namespace definitions.
A declaration with no comment is a finding. A forward declaration is left
out, because its comment stands where the type is defined.

Run it from the repository root:

    python docs/api_surface.py                    writes docs/src_api.html
    python docs/api_surface.py --check            reports, writes no page
    python docs/api_surface.py --only Creature.h  prints one file, ! for a gap
    python docs/api_surface.py --source other     reads another directory

Exit codes: 0 every declaration has a comment, 1 one has none, 2 libclang
cannot be loaded (pip install libclang), there is nothing to read, or a file
does not compile.

Example, a directory of two files:

    $ python docs/api_surface.py --check --source trial
      Loot.h                     Loot::gems                     no comment
    2 of 3 required declarations documented, 2 files parsed

Entry points for callers:
    collect   every file with its declarations, as coverage_gaps uses it
    render    the page

A run keeps its results in build/api_surface_cache.json and parses again only
the files that changed. A first run takes minutes.

WHAT IT CANNOT SEE. Presence is all it measures: a comment that says nothing
counts. A file is parsed again when it changes itself, so a type renamed in a
header it includes shows its old name until the cache file is deleted.

DO NOT USE clang -ast-dump=json for this. It wrote 6.35 GB for one header
that pulls in a large library.
"""

import argparse
import hashlib
import html
import json
import sys
from collections.abc import Iterable, Iterator, Sequence
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any

import build_index
import doc_page
from doc_page import Segment

# Visual Studio's libclang. The one bundled with the Python package is older
# than this standard library accepts and stops on error STL1000.
LIBCLANG = Path(
    "C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/Llvm/"
    "x64/bin/libclang.dll"
)

# src, and vcpkg for raylib and nlohmann_json. -fparse-all-comments attaches
# the plain // comments this project writes.
CLANG_ARGUMENTS = (
    "-std=c++23",
    "-x",
    "c++",
    "-fparse-all-comments",
    "-w",
    "-Isrc",
    "-IE:/dev/vcpkg/installed/x64-windows/include",
)

TYPE_KINDS = frozenset(
    {"STRUCT_DECL", "CLASS_DECL", "ENUM_DECL", "CLASS_TEMPLATE"}
)
METHOD_KINDS = frozenset({"CXX_METHOD", "CONSTRUCTOR"})
VARIABLE_KINDS = frozenset({"FIELD_DECL", "VAR_DECL"})
LISTED_KINDS = (
    TYPE_KINDS
    | METHOD_KINDS
    | VARIABLE_KINDS
    | {"FUNCTION_DECL", "FUNCTION_TEMPLATE"}
)
CLASS_KINDS = TYPE_KINDS - {"ENUM_DECL"}
# A declaration anywhere else is a local of a function.
SCOPE_KINDS = CLASS_KINDS | {"TRANSLATION_UNIT", "NAMESPACE"}
HIDDEN = frozenset({"PRIVATE", "PROTECTED"})

COMMENT_MARKERS = ("///", "//!", "//", "/**", "/*", "*/", "*")
CACHE_PATH = Path("build/api_surface_cache.json")
NO_COMMENT = "no comment"


@dataclass(frozen=True)
class Declaration:
    """One declaration and its comment.

    Example:
        >>> gold = Declaration("gold", "int", "Loot", False, "// Coins.")
        >>> gold.qualified_name, gold.is_undocumented
        ('Loot::gold', False)

    """

    name: str
    signature: str
    enclosing: str
    is_deleted: bool
    comment: str

    @property
    def qualified_name(self) -> str:
        """The name, after the class it is a member of.

        Example:
            >>> Declaration("roll", "int ()", "", False, "").qualified_name
            'roll'

        """
        return (
            f"{self.enclosing}::{self.name}" if self.enclosing else self.name
        )

    @property
    def segments(self) -> list[Segment]:
        r"""The comment as paragraphs and examples.

        Example:
            >>> text = "// Example:\n//   add();"
            >>> gold = Declaration("gold", "int", "", False, text)
            >>> [segment.text for segment in gold.segments]
            ['Example:', 'add();']

        """
        return doc_page.segments_from_lines(comment_lines(self.comment))

    @property
    def is_undocumented(self) -> bool:
        """Whether a comment is required and holds no prose.

        A deleted member needs none: one comment covers the group it is in.

        Example:
            >>> Declaration("Map", "", "Map", True, "").is_undocumented
            False
            >>> only_code = "//   add();"
            >>> Declaration("a", "", "", False, only_code).is_undocumented
            True

        """
        return not self.is_deleted and not any(
            segment.kind == "prose" for segment in self.segments
        )


@dataclass(frozen=True)
class ParsedFile:
    """One file, its opening block and what it declares.

    Example:
        >>> ParsedFile("Map.cpp", (), ()).is_internal
        True

    """

    name: str
    block: tuple[Segment, ...]
    declarations: tuple[Declaration, ...]

    @property
    def is_internal(self) -> bool:
        """Whether nothing outside the file can reach what it lists.

        Example:
            >>> ParsedFile("Map.h", (), ()).is_internal
            False

        """
        return self.name.endswith(".cpp")

    @property
    def is_folded(self) -> bool:
        """Whether the page folds it under its header.

        Example:
            >>> ParsedFile("main.cpp", (), ()).is_folded
            False

        """
        return self.is_internal and bool(self.declarations)


def load_clang() -> Any:
    """Return clang.cindex, set to use Visual Studio's library when present.

    Example:
        >>> load_clang().CursorKind.from_id(4).name
        'CLASS_DECL'
        >>> from unittest import mock
        >>> broken = ImportError("not a library")
        >>> with mock.patch(f"{__name__}.open_library", side_effect=broken):
        ...     load_clang()
        Traceback (most recent call last):
        ImportError: not a library

    Raises:
        ImportError: the package is not installed, or its library fails.

    """
    import clang.cindex as cindex  # type: ignore[import-untyped]

    if not cindex.Config.loaded and LIBCLANG.exists():
        cindex.Config.set_library_file(str(LIBCLANG))
    open_library(cindex, cindex.conf)
    accept_new_kinds(cindex)
    return cindex


def open_library(cindex: Any, config: Any) -> None:
    """Load the library a configuration names.

    Example:
        >>> cindex = load_clang()
        >>> config = cindex.Config()
        >>> config.get_filename = lambda: "docs/doc_page.css"
        >>> try:
        ...     open_library(cindex, config)
        ... except ImportError:
        ...     "refused"
        'refused'

    Raises:
        ImportError: the file is missing or is no libclang.

    """
    try:
        config.lib
    except cindex.LibclangError as error:
        raise ImportError(str(error)) from error


def accept_new_kinds(cindex: Any) -> None:
    """Make the package accept enum values newer than itself.

    The package is older than the library, so the library reports kinds it
    does not know. Each becomes a member named UNKNOWN_ and its number, which
    is in no list here and so is skipped.

    Example:
        >>> load_clang().CursorKind.from_id(155).name
        'UNKNOWN_155'

        A second call changes nothing.

        >>> first = load_clang().BaseEnumeration.from_id.__func__
        >>> load_clang().BaseEnumeration.from_id.__func__ is first
        True

    """
    base = cindex.BaseEnumeration
    original = base.from_id.__func__
    if original.__name__ == "from_any_id":
        return

    def from_any_id(cls: Any, number: int) -> Any:
        try:
            return original(cls, number)
        except ValueError:
            # The constructor refuses a value outside the package's table.
            member = cls.__new__(cls)
            member.value = number
            missing = number + 1 - len(cls._kinds)
            cls._kinds.extend([None] * missing)
            cls._kinds[number] = member
            setattr(cls, f"UNKNOWN_{number}", member)
            # The package rebuilds this table of names when it is None.
            cls._name_map = None
            return member

    base.from_id = classmethod(from_any_id)


class Parser:
    r"""Parses files with one libclang index, loaded on first use.

    Example:
        >>> text = "class Map;\n// Gold.\ninline int gold;"
        >>> found = Parser().declarations(Path("Loot.h"), text)
        >>> [(entry.name, entry.signature) for entry in found]
        [('gold', 'int')]

    """

    def __init__(self) -> None:
        """Start with no index.

        Example:
            >>> Parser().index is None
            True

        """
        self.index: Any = None

    def declarations(
        self, path: Path, text: str | None
    ) -> tuple[Declaration, ...]:
        r"""Return what a file declares, in order.

        Example:
            >>> text = "namespace {\nint twice(int a) { return a; }\n}\n"
            >>> source = text + "int shown() { return 1; }"
            >>> found = Parser().declarations(Path("Loot.cpp"), source)
            >>> [entry.name for entry in found]
            ['twice']
            >>> Parser().declarations(Path("Loot.h"), '#include "no.h"')
            Traceback (most recent call last):
            RuntimeError: cannot parse Loot.h: 'no.h' file not found
            >>> Parser().declarations(Path("Loot.h"), "Missing gold;")
            Traceback (most recent call last):
            RuntimeError: cannot parse Loot.h: unknown type name 'Missing'

        Args:
            path: the file; a .cpp lists only its file-local definitions.
            text: what to read in its place, or None to read the file.

        Raises:
            RuntimeError: the file does not compile.

        """
        if self.index is None:
            self.index = load_clang().Index.create()
        unsaved = None if text is None else [(str(path), text)]
        unit = self.index.parse(
            str(path), args=list(CLANG_ARGUMENTS), unsaved_files=unsaved
        )
        # After an error clang guesses: it reads an unknown type as int.
        for problem in unit.diagnostics:
            if problem.severity >= problem.Error:
                raise RuntimeError(f"cannot parse {path}: {problem.spelling}")
        is_wanted = is_internal if path.suffix == ".cpp" else is_public
        return tuple(
            declaration_of(cursor)
            for cursor in listed_cursors(unit, path.name)
            if is_wanted(cursor)
        )


def listed_cursors(unit: Any, file_name: str) -> Iterator[Any]:
    r"""Yield the listed declarations a file makes itself, outside functions.

    Example:
        >>> index = load_clang().Index.create()
        >>> text = '#include "src/AttackRate.h"\nstruct A { int : 3; };\n'
        >>> text += "int f() { int local; return 1; }"
        >>> files = [("a.cpp", text)]
        >>> unit = index.parse("a.cpp", unsaved_files=files)
        >>> [cursor.spelling for cursor in listed_cursors(unit, "a.cpp")]
        ['A', 'f']

    """
    for cursor in unit.cursor.walk_preorder():
        origin = cursor.location.file
        if origin is None or Path(origin.name).name != file_name:
            continue
        if cursor.kind.name not in LISTED_KINDS or not cursor.spelling:
            continue
        # A guide restates a constructor of the class it is for.
        if cursor.spelling.startswith("<deduction guide"):
            continue
        parent = cursor.semantic_parent
        if parent is not None and parent.kind.name in SCOPE_KINDS:
            yield cursor


def scopes_of(cursor: Any) -> Iterator[Any]:
    """Yield the scopes around a cursor, innermost first.

    Example:
        >>> index = load_clang().Index.create()
        >>> source = [("a.h", "namespace n { struct Map { int a; }; }")]
        >>> unit = index.parse("a.h", args=["-xc++"], unsaved_files=source)
        >>> member = list(listed_cursors(unit, "a.h"))[1]
        >>> [scope.spelling for scope in scopes_of(member)]
        ['Map', 'n', 'a.h']

    """
    scope = cursor.semantic_parent
    while scope is not None:
        yield scope
        scope = scope.semantic_parent


def is_public(cursor: Any) -> bool:
    r"""Return whether code outside can use a header's declaration.

    A member is hidden by any private type around it. A type declared here
    and defined elsewhere is refused.

    Example:
        >>> text = "class A {\n struct B { struct C { int d; }; };\n"
        >>> text += "public:\n int e;\n};\nclass F;"
        >>> found = Parser().declarations(Path("Loot.h"), text)
        >>> [entry.name for entry in found]
        ['A', 'e']
        >>> text = "template <class T> struct Box { T held; };\n"
        >>> text += "template <class T> Box(T) -> Box<T>;\n"
        >>> text += "template <class T> T twice(T a);"
        >>> found = Parser().declarations(Path("Loot.h"), text)
        >>> [entry.qualified_name for entry in found]
        ['Box', 'Box::held', 'twice']

    """
    if cursor.kind.name in TYPE_KINDS and not cursor.is_definition():
        return False
    return not any(
        scope.access_specifier.name in HIDDEN
        for scope in (cursor, *scopes_of(cursor))
    )


def is_internal(cursor: Any) -> bool:
    r"""Return whether a .cpp's definition is unreachable from outside.

    It is when it is static or sits in an unnamed namespace.

    Example:
        >>> text = "static int a;\nint b;\nnamespace { int c; }\n"
        >>> text += "static int declared_only();"
        >>> found = Parser().declarations(Path("Loot.cpp"), text)
        >>> [entry.name for entry in found]
        ['a', 'c']

    """
    if not cursor.is_definition():
        return False
    storage = cursor.storage_class
    if storage is not None and storage.name == "STATIC":
        return True
    return any(
        scope.kind.name == "NAMESPACE" and not scope.spelling
        for scope in scopes_of(cursor)
    )


def declaration_of(cursor: Any) -> Declaration:
    r"""Return one cursor as a Declaration.

    Example:
        >>> text = "struct Map {\n // Copies.\n Map(const Map&) = delete;\n"
        >>> text += " Map();\n};"
        >>> found = Parser().declarations(Path("Loot.h"), text)
        >>> found[1].qualified_name, found[1].is_deleted, found[1].comment
        ('Map::Map', True, '// Copies.')
        >>> found[2].is_deleted, found[2].comment
        (False, '')

    """
    parent = cursor.semantic_parent
    is_member = parent is not None and parent.kind.name in CLASS_KINDS
    return Declaration(
        name=cursor.spelling,
        signature=signature_of(cursor),
        enclosing=parent.spelling if is_member else "",
        is_deleted=cursor.kind.name in METHOD_KINDS
        and cursor.is_deleted_method(),
        comment=cursor.raw_comment or "",
    )


def signature_of(cursor: Any) -> str:
    r"""Return a declaration's type, with constexpr where the source has it.

    Clang gives the type of a constexpr variable as const.

    Example:
        >>> text = "constexpr int CELL = 22;\n"
        >>> text += "const int ROW = []{ constexpr int a = 1; return a; }();"
        >>> found = Parser().declarations(Path("Loot.h"), text)
        >>> [entry.signature for entry in found]
        ['constexpr int', 'const int']
        >>> text = "constexpr const char* NAMES[] = {nullptr};\n"
        >>> text += "constexpr const int& CELL = 1;"
        >>> found = Parser().declarations(Path("Loot.h"), text)
        >>> [entry.signature for entry in found]
        ['constexpr const char *[1]', 'constexpr const int &']

    """
    spelling: str = cursor.type.spelling
    if cursor.kind.name not in VARIABLE_KINDS:
        return spelling
    for token in cursor.get_tokens():
        if token.spelling == "constexpr":
            return f"constexpr {without_own_const(cursor.type)}"
        # What follows the name is its value.
        if token.spelling == cursor.spelling:
            break
    return spelling


def without_own_const(kind: Any) -> str:
    r"""Return a type's text without the const on the variable itself.

    A const on what a pointer or a reference leads to stays.

    Example:
        >>> text = "const char* const A = 0; const int& B = 1;\n"
        >>> text += "typedef char* Text; const Text C = 0;\n"
        >>> text += "template <class T> struct Box {};\n"
        >>> text += "const Box<char* const> D{};"
        >>> index = load_clang().Index.create()
        >>> source = [("a.h", text)]
        >>> unit = index.parse("a.h", args=["-xc++"], unsaved_files=source)
        >>> cursors = listed_cursors(unit, "a.h")
        >>> found = [without_own_const(cursor.type) for cursor in cursors]
        >>> found[0], found[1], found[2], found[4]
        ('const char *', 'const int &', 'Text', 'Box<char *const>')

    """
    text: str = kind.spelling
    element = kind.get_canonical()
    while element.kind.name == "CONSTANTARRAY":
        element = element.element_type
    if "REFERENCE" in element.kind.name:
        return text
    # A pointer's own const follows its star, before any array size.
    if element.kind.name == "POINTER" and "*const" in text:
        before, _, after = text.rpartition("*const")
        return f"{before}*{after}"
    return text.removeprefix("const ")


def comment_lines(raw: str) -> list[str]:
    r"""Return a comment's lines without markers, indentation kept.

    Example:
        >>> comment_lines("// Sum.\n//\n//   add();")
        ['Sum.', '', '  add();']
        >>> comment_lines("")
        []

    """
    lines = []
    for line in raw.splitlines():
        text = line.lstrip()
        for marker in COMMENT_MARKERS:
            if text.startswith(marker):
                text = text.removeprefix(marker)
                break
        # One space separates the marker from the text.
        lines.append(text.removeprefix(" ").rstrip())
    return lines


class Cache:
    """The results of earlier runs, kept in a file.

    Example:
        >>> cache = Cache(Path("no_such_file.json"))
        >>> cache.find(Path("src/Map.h")) is None
        True
        >>> cache.store(Path("src/Map.h"), ())
        >>> cache.find(Path("src/Map.h"))
        ()

    """

    def __init__(self, path: Path) -> None:
        """Read the file; one that is missing or damaged counts as empty.

        Example:
            >>> Cache(Path("no_such_file.json")).entries
            {}
            >>> import tempfile
            >>> with tempfile.TemporaryDirectory() as folder:
            ...     damaged = Path(folder) / "cache.json"
            ...     _ = damaged.write_text("[]")
            ...     Cache(damaged).entries
            {}

        """
        self.path = path
        # Changing what this script looks for makes every old result stale.
        code = Path(__file__).read_bytes()
        self.reader = hashlib.sha256(code).hexdigest()[:12]
        self.entries: dict[str, Any] = {}
        try:
            stored = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return
        if isinstance(stored, dict):
            self.entries = stored

    def key(self, source: Path) -> str:
        """Return what identifies a file's contents and the code reading it.

        Example:
            >>> cache = Cache(Path("no_such_file.json"))
            >>> cache.key(Path("src/Map.h")).startswith(cache.reader)
            True

        """
        status = source.stat()
        return f"{self.reader}:{status.st_size}:{status.st_mtime_ns}"

    def find(self, source: Path) -> tuple[Declaration, ...] | None:
        """Return a file's stored declarations, or None when none are current.

        Example:
            >>> cache = Cache(Path("no_such_file.json"))
            >>> cache.store(Path("src/Map.h"), ())
            >>> cache.reader = "changed"
            >>> cache.find(Path("src/Map.h")) is None
            True

        """
        entry = self.entries.get(source.resolve().as_posix())
        if entry is None or entry["key"] != self.key(source):
            return None
        return tuple(Declaration(**stored) for stored in entry["declarations"])

    def store(self, source: Path, found: Iterable[Declaration]) -> None:
        """Keep a file's declarations for the next run.

        Example:
            >>> cache = Cache(Path("no_such_file.json"))
            >>> cache.store(Path("src/Map.h"), ())
            >>> [Path(name).name for name in cache.entries]
            ['Map.h']

        """
        self.entries[source.resolve().as_posix()] = {
            "key": self.key(source),
            "declarations": [asdict(declaration) for declaration in found],
        }

    def save(self) -> None:
        """Write the results back, without files that no longer exist.

        Example:
            >>> import tempfile
            >>> with tempfile.TemporaryDirectory() as folder:
            ...     cache = Cache(Path(folder) / "build" / "cache.json")
            ...     cache.store(Path("src/Map.h"), ())
            ...     cache.entries["src/Gone.h"] = {}
            ...     cache.save()
            ...     [Path(name).name for name in Cache(cache.path).entries]
            ['Map.h']

        """
        kept = {
            name: entry
            for name, entry in self.entries.items()
            if Path(name).exists()
        }
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.path.write_text(json.dumps(kept), encoding="utf-8")


def file_block(path: Path) -> tuple[Segment, ...]:
    """Return a file's opening block, empty when it has none.

    Example:
        >>> file_block(Path("src/AttackRate.h"))[0].kind
        'prose'

    """
    lines = build_index.extract_block(path.read_text(encoding="utf-8-sig"))
    return tuple(doc_page.segments_from_lines(lines))


def collect(source_directory: Path, cache_path: Path) -> list[ParsedFile]:
    """Return every file with its declarations, a .cpp after its header.

    Reading src with nothing saved from an earlier run takes minutes. What
    was read is saved even when a later file cannot be.

    Example:
        >>> import tempfile
        >>> with tempfile.TemporaryDirectory() as folder:
        ...     header = Path(folder) / "Loot.h"
        ...     _ = header.write_text("int gold;")
        ...     _ = (Path(folder) / "Zoo.h").write_text('#include "no.h"')
        ...     saved = Path(folder) / "cache.json"
        ...     try:
        ...         collect(Path(folder), saved)
        ...     except RuntimeError:
        ...         Cache(saved).find(header)[0].name
        'gold'
        >>> collect(Path("no_such_directory"), CACHE_PATH)
        []

    Args:
        source_directory: what to read, at any depth.
        cache_path: where results are kept between runs.

    Raises:
        RuntimeError: a file could not be parsed.
        ImportError: libclang is needed and cannot be loaded.

    """
    cache = Cache(cache_path)
    parser = Parser()
    parsed = []
    paths = [
        path
        for suffix in (".h", ".cpp")
        for path in build_index.source_files(source_directory, suffix)
    ]
    try:
        for path in paths:
            found = cache.find(path)
            if found is None:
                found = parser.declarations(path, None)
                cache.store(path, found)
            parsed.append(ParsedFile(path.name, file_block(path), found))
    finally:
        if parsed:
            cache.save()
    return sorted(
        parsed, key=lambda file: (Path(file.name).stem, file.is_internal)
    )


def declaration_row(declaration: Declaration) -> str:
    """Return one declaration as a table row.

    Example:
        >>> gone = Declaration("Map", "void ()", "Map", True, "")
        >>> '<span class="tag">deleted</span>' in declaration_row(gone)
        True
        >>> "no comment" in declaration_row(gone)
        False
        >>> held = Declaration("held", "std::vector<int>", "", False, "")
        >>> "std::vector&lt;int&gt;" in declaration_row(held)
        True

    """
    owner = ""
    if declaration.enclosing:
        owner = html.escape(declaration.enclosing)
        owner = f'<span class="owner">{owner}::</span>'
    said = '<span class="tag">deleted</span>' if declaration.is_deleted else ""
    said += doc_page.render_comment(
        declaration.segments, "" if declaration.is_deleted else NO_COMMENT
    )
    return (
        f"<tr><td><code>{owner}{html.escape(declaration.name)}</code></td>"
        f"<td><code>{html.escape(declaration.signature)}</code></td>"
        f"<td>{said}</td></tr>"
    )


def section(file: ParsedFile) -> str:
    """Return one file's part of the page, folded shut.

    Example:
        >>> gold = Declaration("gold", "int", "", False, "")
        >>> html_text = section(ParsedFile("Loot.h", (), (gold,)))
        >>> '<span class="tag">1 declaration</span>' in html_text
        True

    """
    name = html.escape(file.name)
    count = len(file.declarations)
    if file.is_folded:
        parts = [
            f'<details class="internal" id="{name}"><summary>{name}'
            f'<span class="tag">{count} file-local</span></summary>'
        ]
    else:
        plural = "" if count == 1 else "s"
        tag = f'<span class="tag">{count} declaration{plural}</span>'
        parts = [
            f'<details class="file" id="{name}"><summary>{name}'
            f"{tag if count else ''}"
            '<a class="back" href="src_index.html">what it is for</a>'
            "</summary>"
        ]
    if file.block:
        block = doc_page.render_comment(file.block, "")
        parts.append(f'<div class="fileblock">\n{block}\n</div>')
    if count:
        parts.append(
            '<div class="scroll"><table class="decls"><thead><tr>\n'
            "<th>Declaration</th><th>Type</th><th>What it is</th>\n"
            "</tr></thead><tbody>"
        )
        parts.extend(map(declaration_row, file.declarations))
        parts.append("</tbody></table></div>")
    return "\n".join([*parts, "</details>"])


def render(parsed: Sequence[ParsedFile], stamp: str) -> str:
    """Return the whole page.

    Example:
        >>> gold = Declaration("gold", "int", "", False, "")
        >>> page = render([ParsedFile("Loot.h", (), (gold,))], "")
        >>> "1 declarations across 1 files. 0 of 1 carry a comment." in page
        True

    Args:
        parsed: what collect returned.
        stamp: what doc_page.source_stamp returned, or empty.

    """
    total = sum(len(file.declarations) for file in parsed)
    documented, required = coverage(parsed)
    # A file with neither a declaration nor a block has nothing to show.
    listed = [file for file in parsed if file.declarations or file.block]
    names = [html.escape(file.name) for file in listed if not file.is_folded]
    parts = [
        doc_page.head("src api surface", "api", stamp),
        "<h1>src, declaration by declaration</h1>",
        f'<p class="sub">{total} declarations across {len(parsed)} files. '
        f"{documented} of {required} carry a comment. Headers give the API "
        "surface; a .cpp gives only its internal-linkage definitions, which "
        "nothing outside the file can call and whose contract is nowhere "
        "else. Parsed by libclang, not by pattern matching. Generated - "
        "regenerate rather than edit.</p>",
        '<div class="jump">',
        *(f'<a href="#{name}">{name}</a>' for name in names),
        "</div>",
        *map(section, listed),
        doc_page.foot(
            "Presence is all this measures. Whether a comment says anything "
            "worth reading is settled by reading it."
        ),
    ]
    return "\n".join(parts)


def coverage(parsed: Iterable[ParsedFile]) -> tuple[int, int]:
    """Return how many declarations have a comment, and how many need one.

    Example:
        >>> gold = Declaration("gold", "int", "", False, "")
        >>> gone = Declaration("Map", "void ()", "Map", True, "")
        >>> coverage([ParsedFile("Loot.h", (), (gold, gone))])
        (0, 1)

    """
    needed = [
        declaration
        for file in parsed
        for declaration in file.declarations
        if not declaration.is_deleted
    ]
    bare = sum(1 for declaration in needed if declaration.is_undocumented)
    return len(needed) - bare, len(needed)


def print_one(source_directory: Path, name: str) -> int:
    """Print one file's declarations, and return the exit code.

    Example:
        >>> print_one(Path("src"), "NoSuchFile.h")
        no file named NoSuchFile.h in src
        2
        >>> import tempfile
        >>> with tempfile.TemporaryDirectory() as folder:
        ...     _ = (Path(folder) / "Loot.h").write_text("int gold;")
        ...     print_one(Path(folder), "Loot.h")
        ! gold                               int
        1

    """
    paths = [
        path
        for path in build_index.source_files(
            source_directory, Path(name).suffix
        )
        if path.name == name
    ]
    if not paths:
        print(f"no file named {name} in {source_directory}")
        return 2
    found = Parser().declarations(paths[0], None)
    for declaration in found:
        mark = "!" if declaration.is_undocumented else " "
        label = declaration.qualified_name
        print(f"{mark} {label:<34} {declaration.signature}".rstrip())
    return int(any(declaration.is_undocumented for declaration in found))


def report(parsed: Sequence[ParsedFile]) -> int:
    """Print the gaps and then the totals, and return the exit code.

    Example:
        >>> gold = Declaration("gold", "int", "Loot", False, "")
        >>> report([ParsedFile("Loot.h", (), (gold,))])
          Loot.h                     Loot::gold                     no comment
        0 of 1 required declarations documented, 1 files parsed
        1

    """
    for file in parsed:
        for declaration in file.declarations:
            if declaration.is_undocumented:
                name = declaration.qualified_name
                print(f"  {file.name:<26} {name:<30} {NO_COMMENT}")
    documented, required = coverage(parsed)
    print(
        f"{documented} of {required} required declarations documented, "
        f"{len(parsed)} files parsed"
    )
    return int(documented < required)


def main() -> int:
    """Report the gaps, write the page unless only checking.

    Example:
        >>> sys.argv = ["api_surface.py", "--source", "no_such_directory"]
        >>> main()
        no sources found in no_such_directory
        2
        >>> from unittest import mock
        >>> sys.argv = ["api_surface.py", "--only", "Map.h"]
        >>> broken = ImportError("no library")
        >>> with mock.patch(f"{__name__}.load_clang", side_effect=broken):
        ...     main()
        libclang cannot be loaded: no library
        2

    """
    parser = argparse.ArgumentParser(
        description="List C++ declarations and the comment above each."
    )
    parser.add_argument("--source", default="src", help="directory to read")
    parser.add_argument(
        "--out", default="docs/src_api.html", help="page to write"
    )
    parser.add_argument(
        "--check", action="store_true", help="report, write no page"
    )
    parser.add_argument("--only", help="print one file, named without a path")
    arguments = parser.parse_args()

    source_directory = Path(arguments.source)
    try:
        if arguments.only:
            return print_one(source_directory, arguments.only)
        parsed = collect(source_directory, CACHE_PATH)
    except ImportError as error:
        print(f"libclang cannot be loaded: {error}")
        return 2
    except (RuntimeError, OSError) as error:
        print(error)
        return 2
    if not parsed:
        print(f"no sources found in {arguments.source}")
        return 2

    exit_code = report(parsed)
    if not arguments.check:
        out_path = Path(arguments.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        page = render(parsed, doc_page.source_stamp(source_directory))
        out_path.write_text(page, encoding="utf-8", newline="\r\n")
        print(f"wrote {arguments.out}")
    return exit_code


if __name__ == "__main__":
    sys.exit(main())
