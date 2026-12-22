"""Supply what both generated documentation pages share.

build_index.py writes the page of files and api_surface.py the page of
declarations. Each supplies its own body; this module supplies the opening
tags, the stylesheet in doc_page.css, the strip of links, the closing tags and
the rendering of a comment.

Example:
    >>> stamp = source_stamp(Path("src"))
    >>> body = render_comment(segments_from_lines(["What it is."]), "none")
    >>> page = head("src index", "files", stamp) + body + foot("Generated.")
    >>> page.startswith("<!DOCTYPE html>"), page.endswith("</html>")
    (True, True)

Entry points for callers:
    head, foot            the tags above and below a page's own content
    navigation            the strip of links, which head includes
    source_stamp          the short hash that dates a page
    segments_from_lines   a comment as paragraphs and examples
    render_comment        those segments as HTML
    anchor_exists         whether the declarations page has a section to link

"""

import hashlib
import html
import textwrap
from collections.abc import Iterable, Sequence
from datetime import datetime
from pathlib import Path
from typing import NamedTuple

STYLESHEET = Path(__file__).with_name("doc_page.css")
CODE_INDENT = "  "


class Page(NamedTuple):
    """One generated page.

    Example:
        >>> PAGES[0]
        Page(key='files', filename='src_index.html', label='Files')

    """

    key: str
    filename: str
    label: str


class Segment(NamedTuple):
    """One run of a comment: kind is "prose" or "code".

    Example:
        >>> Segment("code", "call();").kind
        'code'

    """

    kind: str
    text: str


# In the order the strip shows them. Each generator writes its own file name.
PAGES = (
    Page("files", "src_index.html", "Files"),
    Page("api", "src_api.html", "Declarations"),
)


def anchor_exists(file_name: str) -> bool:
    """Return whether the declarations page always has a section for a file.

    A header does. A .cpp has one only when it holds file-local definitions,
    so nothing links to it.

    Example:
        >>> anchor_exists("Creature.h")
        True
        >>> anchor_exists("Creature.cpp")
        False

    """
    return file_name.endswith(".h")


def segments_from_lines(lines: Iterable[str]) -> list[Segment]:
    """Split comment lines into paragraphs and examples, in order.

    Two spaces of indentation mark an example, except on a line that carries
    on the sentence directly above it. A paragraph becomes one line; an
    example keeps its own lines and the blank ones inside it.

    Example:
        >>> lines = ["What it", "is.", "", "    call();"]
        >>> [segment.kind for segment in segments_from_lines(lines)]
        ['prose', 'code']
        >>> segments_from_lines(lines)[0].text
        'What it is.'
        >>> lines = ["Example:", "  if (a)", "    b();", "", "  c();"]
        >>> segments_from_lines(lines)[-1].text.splitlines()
        ['if (a)', '  b();', '', 'c();']
        >>> lines = ["- one item that", "  wraps"]
        >>> segments_from_lines(lines)[0].text
        '- one item that wraps'
        >>> segments_from_lines([])
        []

    Args:
        lines: comment lines with their markers removed and indentation kept.

    """
    segments: list[Segment] = []
    kind = "prose"
    run: list[str] = []
    for line in lines:
        # A blank line stays inside an example and ends a paragraph.
        if not line.strip():
            if kind == "code":
                run.append("")
            else:
                segments += joined_run(kind, run)
                run = []
            continue
        # A colon introduces an example; any other text may wrap.
        is_wrapped = kind == "prose" and run and not run[-1].endswith(":")
        is_code = line.startswith(CODE_INDENT) and not is_wrapped
        line_kind = "code" if is_code else "prose"
        if line_kind != kind:
            segments += joined_run(kind, run)
            run = []
            kind = line_kind
        run.append(line if kind == "code" else line.strip())
    return segments + joined_run(kind, run)


def joined_run(kind: str, run: Sequence[str]) -> list[Segment]:
    r"""Return the one segment a run of lines makes, or none for a blank run.

    Example:
        >>> joined_run("code", ["a();", "b();", ""])
        [Segment(kind='code', text='a();\nb();')]
        >>> joined_run("prose", [])
        []

    """
    end = len(run)
    while end and not run[end - 1].strip():
        end -= 1
    if not end:
        return []
    if kind == "code":
        return [Segment(kind, textwrap.dedent("\n".join(run[:end])))]
    return [Segment(kind, " ".join(run[:end]))]


def render_comment(segments: Iterable[Segment], empty_note: str) -> str:
    """Return a comment as HTML, each example in a block of its own.

    Example:
        >>> render_comment([Segment("prose", "a < b")], "no comment")
        '<p>a &lt; b</p>'
        >>> render_comment([Segment("code", "call();")], "no comment")
        '<pre><code>call();</code></pre>'
        >>> render_comment([], "no comment")
        '<span class="missing">no comment</span>'
        >>> render_comment([], "")
        ''

    Args:
        segments: what segments_from_lines returned.
        empty_note: what to say when there are none; empty says nothing.

    """
    parts = [
        f"<pre><code>{html.escape(segment.text)}</code></pre>"
        if segment.kind == "code"
        else f"<p>{html.escape(segment.text)}</p>"
        for segment in segments
    ]
    if not parts and empty_note:
        return f'<span class="missing">{html.escape(empty_note)}</span>'
    return "".join(parts)


def navigation(active: str) -> str:
    """Return the strip of links, the page being written shown as current.

    Example:
        >>> strip = navigation("files")
        >>> '<span class="current">Files</span>' in strip
        True
        >>> '<a href="src_api.html">Declarations</a>' in strip
        True

    Args:
        active: the key of the page being written, "files" or "api".

    """
    items = [
        f'<span class="current">{page.label}</span>'
        if page.key == active
        else f'<a href="{page.filename}">{page.label}</a>'
        for page in PAGES
    ]
    return (
        '<nav><div class="strip"><span class="brand">C++RogueLike</span>'
        f"{''.join(items)}</div></nav>"
    )


def source_stamp(source_directory: Path) -> str:
    """Return a short hash of the files in a directory, and the time.

    Two pages with the same hash were built from the same files. It covers
    names, sizes and modification times, so touching a file changes it.

    Example:
        >>> digest, _, taken = source_stamp(Path("src")).partition(" - ")
        >>> len(digest), len(taken)
        (8, 16)

    """
    digest = hashlib.sha256()
    # Sorted, so the order the file system lists them in does not matter.
    for path in sorted(source_directory.glob("*.*")):
        status = path.stat()
        entry = f"{path.name}:{status.st_size}:{int(status.st_mtime)}"
        digest.update(entry.encode("utf-8"))
    return f"{digest.hexdigest()[:8]} - {datetime.now():%Y-%m-%d %H:%M}"


def head(title: str, active: str, stamp: str) -> str:
    """Return everything above a page's content, through the main tag.

    Example:
        >>> top = head("src index", "files", "a41c9f02 - 2026-08-21 21:58")
        >>> top.endswith("source a41c9f02 - 2026-08-21 21:58</p>")
        True
        >>> head("src index", "files", "").endswith("<main>")
        True

    Args:
        title: what the browser tab says.
        active: the key of the page being written, "files" or "api".
        stamp: what source_stamp returned, or empty to print none.

    """
    banner = f'<p class="stamp">source {html.escape(stamp)}</p>'
    return (
        '<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">'
        '<meta name="viewport" content="width=device-width, initial-scale=1">'
        f"<title>{html.escape(title)}</title>"
        f"<style>{STYLESHEET.read_text(encoding='utf-8')}</style></head><body>"
        f"{navigation(active)}<main>{banner if stamp else ''}"
    )


def foot(note: str) -> str:
    """Return the closing tags, under one line of small print.

    Example:
        >>> foot("Presence only.")
        '<p class="meta">Presence only.</p></main></body></html>'

    """
    return f'<p class="meta">{html.escape(note)}</p></main></body></html>'
