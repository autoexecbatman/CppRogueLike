"""Blank out what is not code in C++ text, so that a scan reads code only.

A brace in a string or a name in a comment misleads a script that reads
text. These functions put spaces in their place, so every line and column
stays where it was.

    from cpp_text import blank, blank_literals

    blank('open("{"); // a { here')           # strings and comments blanked
    # -> 'open(" ");            '
    blank_literals('open("{"); // a { here')  # the // comment is kept
    # -> 'open(" "); // a { here'

The quotes themselves are kept. A string left open ends at its line's end.
"""

import re

# A number whole, since the ' in 1'000 separates digits.
NUMBER = re.compile(r"(?<!\w)\d(?:'?\w)*")


def spaced(text: str) -> str:
    r"""Return the text with all but its line breaks as spaces.

    Example:
        >>> spaced("a {\nb")
        '   \n '

    """
    return re.sub(r"[^\n]", " ", text)


def blank_literals(text: str) -> str:
    r"""Return the text with its literals and /* */ comments blanked.

    Literals are string, character and raw string literals.

    Example:
        >>> blank_literals("a = '{'; /* { */ // {")
        "a = ' ';         // {"
        >>> blank_literals("// it's {")  # its quote opens nothing
        "// it's {"
        >>> blank_literals("#error don't\nint a;")  # left open
        "#error don' \nint a;"
        >>> blank_literals("f(1'000); // {")  # a digit separator
        "f(1'000); // {"
        >>> blank_literals("u8'a' {")  # a prefix, not a number
        "u8' ' {"
        >>> blank_literals('R"x({")x" + b')
        'R"      " + b'

    """
    out = []
    index = 0
    length = len(text)
    while index < length:
        char = text[index]
        # A line comment is copied whole, so a quote in it opens nothing.
        if text.startswith("//", index):
            end = text.find("\n", index)
            end = length if end == -1 else end
            out.append(text[index:end])
            index = end
        elif text.startswith("/*", index):
            end = text.find("*/", index + 2)
            end = length if end == -1 else end + 2
            out.append(spaced(text[index:end]))
            index = end
        # A raw string ends only at its own delimiter.
        elif char == "R" and index + 1 < length and text[index + 1] == '"':
            opener = text.find("(", index + 2)
            delimiter = text[index + 2 : opener]
            closing = text.find(")" + delimiter + '"', opener)
            is_closed = closing != -1
            end = closing + len(delimiter) + 1 if is_closed else length
            out.append('R"' + spaced(text[index + 2 : end]))
            out.append('"' if is_closed else "")
            index = end + 1
        elif char in "\"'":
            end = index + 1
            while end < length and text[end] != char and text[end] != "\n":
                end += 2 if text[end] == "\\" else 1
            # A quote left open stops before the line break.
            is_closed = text[end : end + 1] == char
            out.append(char + spaced(text[index + 1 : end]))
            out.append(char if is_closed else "")
            index = end + 1 if is_closed else end
        elif number := NUMBER.match(text, index):
            out.append(number.group())
            index = number.end()
        else:
            out.append(char)
            index += 1
    return "".join(out)


def blank(text: str) -> str:
    """Return the text with literals and both kinds of comment blanked.

    Example:
        >>> blank("a == 1 // b == 2")
        'a == 1          '

    """
    return re.sub(
        r"//[^\n]*",
        lambda comment: " " * len(comment.group()),
        blank_literals(text),
    )
