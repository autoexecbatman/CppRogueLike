"""Refuse mutation-plan entries whose mutated text holds a token no edit meant.

A repair that moves an anchor can drop the space between two tokens:
`return true` becomes `returntrue`, and `{ 18, 51 }` becomes `{ 18,5 1 }`.
Such a mutant does not compile, and a sweep reads a failed build as a caught
mutant. This reads the plans and the sources only, and builds nothing.

    python docs/fused_tokens.py               # every plan in the tree
    python docs/fused_tokens.py --plans DIR   # the plans under DIR instead
    python docs/fused_tokens.py --self-test   # the fixture's findings

It exits 1 when it refuses an entry and 0 when it refuses none. Only entries
on .cpp and .h files are read. The rules, on the entry's mutated text with
literals and comments blanked:

    unknown   an identifier that no source in src/ or tests/ holds, that the
              entry's original does not hold, and that it does not declare
    split     two numbers with only whitespace between them
    stale     a name in the entry's "introduces" list the text does not hold

A mutant that brings in a new name on purpose declares it in its entry:
"introduces": ["anyBuff"]. mutate.py and MutationPlanTest ignore the field.

Example, over a folder holding only this script's fixture, copied to
trial/docs/trial_mutations.json:

    $ python docs/fused_tokens.py --plans trial
    docs/trial_mutations.json #1  unknown 'returntrue'
    docs/trial_mutations.json #2  split '5 1'
    docs/trial_mutations.json #3  unknown 'conststd'
    docs/trial_mutations.json #4  stale 'anyBuff'
    docs/trial_mutations.json #13  unknown 'total2'
    13 entries, 5 refused

A caller other than main uses findings(plans_root, known), with known from
source_identifiers(root). entry_findings reads one entry, plan_entries one
plan, plan_paths lists the plans, and identifiers reads the names in a text.

FALSIFIED. --self-test reads docs/fused_tokens_fixture.json against two
fixture sources and requires exactly its findings. An entry_findings that
returned nothing missed them all, 2026-10-23. Each rule is broken in turn by
docs/fused_tokens_mutations.json through mutate.py.

WHAT IT CANNOT SEE. A space lost inside a string literal, which only a
compare against the plans before the repair finds. A fusion that happens to
form a name the sources hold. A mutant on a file that is not C++.
"""

import argparse
import json
import pathlib
import re
import sys
import tempfile
from collections.abc import Set as AbstractSet
from dataclasses import dataclass
from typing import NotRequired, TypedDict, cast

from cpp_text import blank

DOCS = pathlib.Path(__file__).resolve().parent
ROOT = DOCS.parent
FIXTURE_PLAN = DOCS / "fused_tokens_fixture.json"
FIXTURE_SOURCE = DOCS / "fused_tokens_fixture.cpp.txt"
FIXTURE_TEST_SOURCE = DOCS / "fused_tokens_fixture_test.cpp.txt"
FIXTURE_FINDINGS = frozenset(
    {
        (1, "unknown", "returntrue"),
        (2, "split", "5 1"),
        (3, "unknown", "conststd"),
        (4, "stale", "anyBuff"),
        (13, "unknown", "total2"),
    }
)

IDENTIFIER = re.compile(r"\b[A-Za-z_]\w*\b")
SPLIT_NUMBER = re.compile(r"\b\d+\s+\d+\b")
CODE_FILE = re.compile(r".*\.(?:cpp|h)")


class Entry(TypedDict):
    """The fields of one plan entry that this script reads."""

    file: str
    original: str
    mutated: str
    introduces: NotRequired[list[str]]


@dataclass(frozen=True)
class Refusal:
    """Why one entry is refused: the rule and the token that broke it."""

    rule: str
    token: str


@dataclass(frozen=True)
class Finding:
    """One refused entry: its plan, its number from 1, and why."""

    plan: str
    number: int
    refusal: Refusal


def identifiers(text: str) -> set[str]:
    """Return the identifiers in text, literals and comments blanked first.

    Example:
        >>> identifiers('log("returntrue"); // conststd')
        {'log'}

    """
    return set(IDENTIFIER.findall(blank(text)))


def source_identifiers(root: pathlib.Path) -> set[str]:
    """Return every identifier in the C++ files under root's src/ and tests/.

    Example:
        >>> known = source_identifiers(ROOT)
        >>> "Creature" in known, "returntrue" in known
        (True, False)

    """
    known: set[str] = set()
    for folder in ("src", "tests"):
        for path in sorted((root / folder).rglob("*")):
            if CODE_FILE.fullmatch(path.name):
                known |= identifiers(path.read_text(encoding="utf-8"))
    return known


def entry_findings(entry: Entry, known: AbstractSet[str]) -> list[Refusal]:
    r"""Return each way one entry's mutated text is refused.

    Example:
        >>> entry = Entry(
        ...     file="src/A.cpp",
        ...     original="\treturn false;",
        ...     mutated="\treturntrue;",
        ... )
        >>> entry_findings(entry, {"return", "true", "false"})
        [Refusal(rule='unknown', token='returntrue')]
        >>> entry["introduces"] = ["returntrue"]  # declared on purpose
        >>> entry_findings(entry, {"return", "true", "false"})
        []

    """
    if not CODE_FILE.fullmatch(entry["file"]):
        return []
    declared = entry.get("introduces", [])
    mutated_code = blank(entry["mutated"])
    mutated_names = identifiers(entry["mutated"])
    allowed = known | identifiers(entry["original"]) | set(declared)
    unknown = sorted(mutated_names - allowed)
    split = SPLIT_NUMBER.findall(mutated_code)
    # A declaration must name something the mutant still introduces.
    stale = [name for name in declared if name not in mutated_names]
    return [
        Refusal(rule, token)
        for rule, tokens in (
            ("unknown", unknown),
            ("split", split),
            ("stale", stale),
        )
        for token in tokens
    ]


def plan_paths(root: pathlib.Path) -> list[pathlib.Path]:
    """Return every mutation plan under root's tests/ and docs/, sorted.

    Example:
        >>> DOCS / "fused_tokens_mutations.json" in plan_paths(ROOT)
        True
        >>> plan_paths(DOCS)  # no tests/ or docs/ inside docs/
        []

    """
    return sorted(
        [
            *(root / "tests").rglob("*_mutations.json"),
            *(root / "docs").glob("*_mutations.json"),
        ]
    )


def plan_entries(path: pathlib.Path) -> list[Entry]:
    r"""Return the entries of a plan; one with no list raises KeyError.

    Example:
        >>> plan_entries(FIXTURE_PLAN)[0]["mutated"]
        '\treturntrue;'

    """
    plan = json.loads(path.read_text(encoding="utf-8"))
    return cast("list[Entry]", plan["mutations"])


def findings(
    plans_root: pathlib.Path, known: AbstractSet[str]
) -> list[Finding]:
    """Return every refused entry in the plans under plans_root.

    Example:
        >>> findings(ROOT, source_identifiers(ROOT))
        []

    """
    return [
        Finding(path.relative_to(plans_root).as_posix(), number, refusal)
        for path in plan_paths(plans_root)
        for number, entry in enumerate(plan_entries(path), start=1)
        for refusal in entry_findings(entry, known)
    ]


def self_test() -> int:
    """Return 0 when the fixture gives exactly FIXTURE_FINDINGS, else 1.

    Example:
        >>> self_test()
        self-test: 5 of 5 findings, none missed, none extra
        0

    """
    # The known names come from a small tree made here, never the checkout.
    with tempfile.TemporaryDirectory() as folder:
        root = pathlib.Path(folder)
        (root / "src").mkdir()
        (root / "tests").mkdir()
        (root / "src" / "Fixture.cpp").write_bytes(FIXTURE_SOURCE.read_bytes())
        (root / "tests" / "FixtureTest.cpp").write_bytes(
            FIXTURE_TEST_SOURCE.read_bytes()
        )
        # A note is not C++, so the names in it must stay unknown.
        (root / "src" / "notes.md").write_bytes(b"returntrue conststd\n")
        known = source_identifiers(root)
    reported = {
        (number, refusal.rule, refusal.token)
        for number, entry in enumerate(plan_entries(FIXTURE_PLAN), start=1)
        for refusal in entry_findings(entry, known)
    }
    missed = sorted(FIXTURE_FINDINGS - reported)
    extra = sorted(reported - FIXTURE_FINDINGS)
    if missed or extra:
        print(f"self-test FAILED: missed {missed}, extra {extra}")
        return 1
    count = len(FIXTURE_FINDINGS)
    print(f"self-test: {count} of {count} findings, none missed, none extra")
    return 0


def main() -> int:
    """Check the plans the command line names and return the exit code.

    Example:
        >>> sys.argv = ["fused_tokens.py", "--plans", str(DOCS)]
        >>> main()  # docs/ holds no tests/ or docs/ folder of its own
        0 entries, 0 refused
        0

    """
    parser = argparse.ArgumentParser(
        description="Refuse plan entries holding a token no edit meant."
    )
    parser.add_argument("--plans", help="read the plans under this folder")
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="check the fixture's exact findings",
    )
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()

    plans_root = pathlib.Path(arguments.plans) if arguments.plans else ROOT
    found = findings(plans_root, source_identifiers(ROOT))
    for finding in found:
        print(
            f"{finding.plan} #{finding.number}  {finding.refusal.rule} "
            f"{finding.refusal.token!r}"
        )
    entries = sum(len(plan_entries(path)) for path in plan_paths(plans_root))
    # An entry that breaks two rules is one refused entry.
    refused = len({(finding.plan, finding.number) for finding in found})
    print(f"{entries} entries, {refused} refused")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
