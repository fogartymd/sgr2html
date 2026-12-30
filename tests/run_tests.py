#!/usr/bin/env python3
"""Tests for the converter. Standard library only.

    python3 tests/run_tests.py [--bin PATH]            run the tests
    python3 tests/run_tests.py [--bin PATH] --update   rewrite expected output

Each tests/cases/NAME.ansi is converted with --fragment and compared with
NAME.html. After --update, read the diff before committing it: these files only
catch changes, they don't prove the output is right. The other tests here check
behavior directly.
"""
import argparse
import html
import os
import random
import re
import subprocess
import sys
import tempfile
import unittest
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CASES = ROOT / "tests" / "cases"
BINARY = ROOT / ("sgr2html.exe" if os.name == "nt" else "sgr2html")


def run(*args, data=b"", cwd=None):
    return subprocess.run([str(BINARY), *args], input=data, cwd=cwd,
                          capture_output=True, timeout=30)


def fragment(data, *args):
    result = run("--fragment", *args, "-", data=data)
    assert result.returncode == 0, (result.returncode, result.stderr)
    return result.stdout


def body(data, *args):
    """The converted text without the surrounding <pre>."""
    out = fragment(data, *args).decode("utf-8", "replace")
    return out[out.index(">\n") + 2:out.rindex("</pre>")]


class Checker(HTMLParser):
    """Collects the visible text and checks that tags nest properly."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.stack, self.text, self.errors = [], [], []

    def handle_starttag(self, tag, attrs):
        if tag == "meta":
            return
        if tag == "span" and self.stack[-1:] != ["pre"]:
            self.errors.append("span outside pre, or nested")
        self.stack.append(tag)

    def handle_endtag(self, tag):
        if not self.stack or self.stack.pop() != tag:
            self.errors.append(f"unbalanced </{tag}>")

    def handle_data(self, data):
        self.text.append(data)


def parse(document):
    checker = Checker()
    checker.feed(document)
    checker.close()
    return checker


class GoldenFiles(unittest.TestCase):
    def test_cases(self):
        cases = sorted(CASES.glob("*.ansi"))
        self.assertTrue(cases, "no test cases found")
        for case in cases:
            with self.subTest(case.stem):
                expected = case.with_suffix(".html").read_bytes()
                self.assertEqual(fragment(case.read_bytes()), expected)


class Behavior(unittest.TestCase):
    def test_no_text_is_lost_around_colors(self):
        data = b"a \x1b[31mb\x1b[0m c \x1b[32md\x1b[0m e\n"
        self.assertEqual("".join(parse(f"<pre>{body(data)}</pre>").text),
                         "a b c d e\n")

    def test_markup_in_input_is_escaped(self):
        out = body(b"<script>&\x1b[31m</pre>\x1b[0m\n")
        self.assertNotIn("<script", out)
        self.assertNotIn("</pre>", out)
        self.assertIn("&lt;script&gt;&amp;", out)

    def test_style_persists_until_reset(self):
        out = body(b"\x1b[31mone\ntwo\x1b[0m\nthree\n")
        self.assertEqual(out.count("color:#a30000"), 2)
        self.assertTrue(out.endswith("</span>\nthree\n"))

    def test_no_empty_spans(self):
        self.assertEqual(body(b"\x1b[31m\x1b[1m\x1b[0mplain"), "plain")

    def test_long_line_is_not_split(self):
        data = b"\x1b[31m" + b"x" * 100_000 + b"\x1b[0m"
        self.assertEqual(
            body(data), '<span style="color:#a30000;">' + "x" * 100_000
            + "</span>")

    def test_carriage_return_overwrites(self):
        self.assertEqual(body(b"12345\rab\n"), "ab345\n")
        self.assertEqual(body(b"old\r\nnew\r\r\n"), "old\nnew\n")

    def test_overwritten_text_takes_the_new_style(self):
        self.assertEqual(body(b"\x1b[31mxxxx\x1b[0m\ryy"),
                         'yy<span style="color:#a30000;">xx</span>')

    def test_erase_in_line(self):
        self.assertEqual(body(b"abcdef\r\x1b[2C\x1b[K"), "ab")
        self.assertEqual(body(b"abcdef\r\x1b[2C\x1b[1K"), "   def")
        self.assertEqual(body(b"abcdef\x1b[2Kx"), "      x")

    def test_cursor_movement(self):
        self.assertEqual(body(b"one\ntwo\n\x1b[2AONE\x1b[2B\rthree"),
                         "ONE\ntwo\nthree")
        self.assertEqual(body(b"abc\x1b[2DX\x1b[5GY"), "aXc Y")
        self.assertEqual(body(b"one\ntwo\x1b[1F\x1b[J"), "")

    def test_clearing_the_screen_keeps_history(self):
        self.assertEqual(body(b"kept\n\x1b[H\x1b[2Jnext"), "kept\nnext")

    def test_tabs(self):
        self.assertEqual(body(b"a\tb"), "a\tb")
        self.assertEqual(body(b"a\tb\rxy"), "xy      b")
        self.assertEqual(body(b"abcdefghij\r\tX"), "abcdefghXj")

    def test_wide_and_combining_characters(self):
        def redraw(text):
            return body(text.encode())
        self.assertEqual(redraw("\u4e00\u4e8c\rab"), "ab\u4e8c")
        self.assertEqual(redraw("\u4e00x\ra"), "a x")
        self.assertEqual(redraw("e\u0301f\rxy"), "xy")
        self.assertEqual(redraw("ab\be\u0301"), "ae\u0301")

    def test_invalid_utf8_passes_through(self):
        data = b"\xff\xc3(\x80 \xe2\x82\n"
        self.assertIn(data, fragment(data))

    def test_lines_beyond_the_window_are_final(self):
        data = b"".join(b"%d\n" % i for i in range(3000))
        out = body(data + b"\x1b[5000Fchanged").split("\n")
        self.assertEqual(out[1999:2002], ["1999", "2000", "changed"])
        self.assertEqual(len(out), 3001)

    def test_huge_cursor_moves_are_limited(self):
        self.assertLess(len(body(b"\x1b[99999999Cx\x1b[99999999Gy")), 1100)

    def test_dark_theme(self):
        self.assertIn(b"background-color:#1e1e1e", fragment(b"x", "--dark"))

    def test_basic_colors_are_readable_on_the_light_background(self):
        def luminance(rgb):
            def channel(v):
                v /= 255
                return v / 12.92 if v <= 0.04045 else ((v + .055) / 1.055) ** 2.4
            r, g, b = (channel(int(rgb[i:i + 2], 16)) for i in (0, 2, 4))
            return .2126 * r + .7152 * g + .0722 * b

        page = luminance("d3d3d3")
        for code in [*range(30, 38), *range(90, 98)]:
            with self.subTest(code=code):
                out = body(b"\x1b[%dmx" % code)
                color = re.search(r"color:#(\w{6})", out).group(1)
                ratio = (page + .05) / (luminance(color) + .05)
                self.assertGreaterEqual(ratio, 4.5, color)

    def test_full_document(self):
        out = run("-", data=b"\x1b[31mhi").stdout.decode()
        self.assertTrue(out.startswith("<!DOCTYPE html>\n"))
        self.assertIn('<meta charset="utf-8">', out)
        self.assertEqual(out.count("<body"), 1)
        checker = parse(out)
        self.assertEqual((checker.errors, checker.stack), ([], []))

    def test_random_input_gives_well_formed_html(self):
        rng = random.Random(1234)
        pieces = [b"\x1b", b"[", b"]", b"m", b";", b":", b"0", b"1", b"38",
                  b"5", b"48", b"2", b"?", b"(", b"\\", b"\x07", b"\r", b"\n",
                  b"<", b"&", b">", b'"', b" ", b"a", b"P", b"\x00",
                  b"A", b"B", b"C", b"D", b"G", b"J", b"K", b"9", b"\t",
                  b"\b", "\u4e00".encode(), "\u0301".encode(), b"\xe2"]
        for i in range(300):
            data = b"".join(rng.choices(pieces, k=rng.randint(0, 200)))
            with self.subTest(i=i, data=data):
                checker = parse(fragment(data).decode("utf-8", "replace"))
                self.assertEqual((checker.errors, checker.stack), ([], []))

    def test_plain_text_round_trips(self):
        rng = random.Random(99)
        alphabet = "ab <>&\"'\n\té"
        for i in range(100):
            text = "".join(rng.choices(alphabet, k=rng.randint(0, 200)))
            with self.subTest(i=i, text=text):
                self.assertEqual(html.unescape(body(text.encode())), text)


class CommandLine(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.dir = Path(temp.name)
        (self.dir / "in.txt").write_bytes(b"\x1b[31mred\x1b[0m\r\n")

    def test_default_output_name(self):
        self.assertEqual(run("in.txt", cwd=self.dir).returncode, 0)
        self.assertIn(b"<title>in.txt</title>",
                      (self.dir / "in.txt.html").read_bytes())

    def test_output_option(self):
        self.assertEqual(
            run("-o", "out.html", "in.txt", cwd=self.dir).returncode, 0)
        self.assertTrue((self.dir / "out.html").exists())

    def test_refuses_to_overwrite_input(self):
        before = (self.dir / "in.txt").read_bytes()
        for name in ("in.txt", "./in.txt" if os.name != "nt" else "in.txt"):
            result = run("-o", name, "in.txt", cwd=self.dir)
            self.assertEqual(result.returncode, 2)
        self.assertEqual((self.dir / "in.txt").read_bytes(), before)

    def test_missing_input_creates_nothing(self):
        self.assertEqual(run("nope.txt", cwd=self.dir).returncode, 1)
        self.assertFalse((self.dir / "nope.txt.html").exists())

    def test_utf16_is_rejected(self):
        (self.dir / "wide.txt").write_bytes("hi\n".encode("utf-16"))
        result = run("wide.txt", cwd=self.dir)
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"UTF-16", result.stderr)
        self.assertFalse((self.dir / "wide.txt.html").exists())

    def test_unwritable_output(self):
        result = run("-o", "no/such/dir.html", "in.txt", cwd=self.dir)
        self.assertEqual(result.returncode, 2)

    def test_usage_errors(self):
        for args in ([], ["--bogus", "in.txt"], ["in.txt", "in.txt"], ["-o"]):
            with self.subTest(args=args):
                self.assertEqual(run(*args, cwd=self.dir).returncode, 1)

    def test_help(self):
        result = run("--help")
        self.assertEqual(result.returncode, 0)
        self.assertIn(b"Usage:", result.stdout)


def main():
    global BINARY
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin", type=Path, default=BINARY)
    parser.add_argument("--update", action="store_true")
    args, rest = parser.parse_known_args()
    BINARY = args.bin.resolve()
    if not BINARY.is_file():
        sys.exit(f"{BINARY} not found: build it first")
    if args.update:
        for case in sorted(CASES.glob("*.ansi")):
            case.with_suffix(".html").write_bytes(fragment(case.read_bytes()))
            print("wrote", case.with_suffix(".html").name)
        return
    unittest.main(argv=sys.argv[:1] + rest)


if __name__ == "__main__":
    main()
