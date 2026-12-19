"""Every Text::fmt call gives exactly the values its text has {placeholders} for.

Text::fmt asserts on a value too many or too few, and our builds (the Windows
tester build too) keep asserts on, so a mismatch closes the game the first
time that line is drawn. It happened to the line a run ends on: no test draws
the HUD. This reads the source instead, so it needs no window.

Calls whose key is picked at run time (Text::fmt(key, ...)) are not checked.

Run: python3 tests/test_text_calls.py
"""

import pathlib
import re
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
CALL = re.compile(r"\bfmt\(")


def load_keys():
    table = (ROOT / "include/TextKeys.def").read_text(encoding="utf-8")
    return dict(re.findall(r'^TEXT_KEY\(\s*(\w+)\s*,\s*"([^"]+)"', table, re.M))


def load_placeholders():
    out = {}
    for line in (ROOT / "assets/text/en.txt").read_text(encoding="utf-8").splitlines():
        m = re.match(r"([\w.]+) = (.*)", line)
        if m:
            out[m[1]] = set(re.findall(r"\{(\w+)\}", m[2]))
    return out


def arguments(source, start):
    """The text of a call from its opening bracket to the matching one."""
    depth, quoted, i = 0, False, start
    while i < len(source):
        c = source[i]
        if quoted:
            if c == "\\":
                i += 1
            elif c == '"':
                quoted = False
        elif c == '"':
            quoted = True
        elif c in "({":
            depth += 1
        elif c in ")}":
            depth -= 1
            if depth == 0:
                return source[start : i + 1]
        i += 1
    return source[start:]


def check(source, keys, placeholders):
    """(calls checked, problems) for one file's source."""
    checked, problems = 0, []
    for m in CALL.finditer(source):
        call = arguments(source, m.end() - 1)
        head, brace, tail = call.partition("{{")
        ids = re.findall(r"\bId::(\w+)", head)
        if not ids:
            continue
        checked += 1
        given = set(re.findall(r'\{\s*"(\w+)"\s*,', brace + tail))
        line = source.count("\n", 0, m.start()) + 1
        for name in ids:
            wanted = placeholders.get(keys.get(name, ""))
            if wanted is None:
                problems.append(f"line {line}: {name} has no text")
            elif wanted != given:
                problems.append(
                    f"line {line}: {name} has {sorted(wanted)}, given {sorted(given)}"
                )
    return checked, problems


class TextCalls(unittest.TestCase):
    def test_every_call_matches_its_text(self):
        keys, placeholders = load_keys(), load_placeholders()
        total, problems = 0, []
        for folder, pattern in (("src", "*.cpp"), ("include", "*.h")):
            for path in sorted((ROOT / folder).rglob(pattern)):
                checked, found = check(
                    path.read_text(encoding="utf-8"), keys, placeholders
                )
                total += checked
                problems += [f"{path.relative_to(ROOT)} {p}" for p in found]
        self.assertGreater(total, 100, "the scan found too few calls to trust")
        self.assertEqual(problems, [], "\n" + "\n".join(problems))

    def test_the_scan_sees_a_mismatch(self):
        keys = {"Done": "done", "Live": "live"}
        texts = {"done": {"time"}, "live": {"place", "time"}}
        bad = 'Text::fmt(won ? Text::Id::Done : Text::Id::Live, {{"place", f(a)}, {"time", b}})'
        self.assertEqual(len(check(bad, keys, texts)[1]), 1)
        good = 'Text::fmt(Text::Id::Done, {{"time", b}})'
        self.assertEqual(check(good, keys, texts), (1, []))


if __name__ == "__main__":
    sys.exit(unittest.main())
