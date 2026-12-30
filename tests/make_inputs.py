#!/usr/bin/env python3
"""Regenerate the hand-written test inputs in tests/cases/.

Escape characters are hard to type and easy for an editor to damage, so the
inputs are defined here. The *.ansi files that start with "real_" are captured
from real programs instead (see capture_real.sh).
"""
from pathlib import Path

CASES = Path(__file__).parent / "cases"
E = "\x1b"


def sgr(codes, text):
    return f"{E}[{codes}m{text}{E}[0m"


def inputs():
    yield "basic_colors", "".join(
        sgr(n, f"fg {n}") + " " + sgr(n + 60, f"fg {n + 60}") + "\r\n"
        for n in range(30, 38))

    yield "backgrounds", "".join(
        sgr(n, f" bg {n} ") + sgr(n + 60, f" bg {n + 60} ") + "\n"
        for n in range(40, 48)) + sgr("97;41", " white on red ") + "\n"

    yield "attributes", (
        "".join(sgr(code, name) + "\n" for code, name in [
            (1, "bold"), (2, "dim"), (3, "italic"), (4, "underline"),
            (7, "reverse"), (8, "conceal"), (9, "strike")])
        + sgr("4;9", "underline and strike") + "\n"
        + sgr("31;7", "reverse red") + "\n"
        + f"{E}[1;4mboth{E}[22m underline only{E}[24m plain\n"
        + f"{E}[4munder{E}[4:0m not under{E}[0m\n")

    yield "extended_colors", (
        "".join(sgr(f"38;5;{n}", "#") for n in (1, 9, 16, 21, 196, 231, 232, 255))
        + "\n"
        + sgr("48;5;208", " 256 background ") + "\n"
        + sgr("38;2;255;105;180", "truecolor") + "\n"
        + sgr("38:5:46", "colon 256") + " " + sgr("38:2::0:128:255", "colon rgb")
        + "\n"
        + sgr("1;38;5;99;48;2;20;20;20;4", "everything at once") + "\n")

    yield "mixed_line", (
        f"before {sgr(31, 'red')} between {sgr(32, 'green')} after\r\n"
        f"{E}[31mred {E}[32mgreen {E}[39mdefault{E}[m done\r\n"
        f"{E}[33mspans\ntwo lines{E}[0m\n")

    yield "html_escaping", (
        'if (a < b && c > d) return "x";\n'
        "<script>alert('not run')</script>\n"
        f"{E}[31m</span></pre><b>&amp;{E}[0m\n")

    yield "whitespace", (
        "\n\nleading blank lines\n    four spaces\n\tone tab\n"
        "col1   col2   col3\ntrailing spaces   \nno newline at end")

    yield "non_sgr_sequences", (
        f"{E}[2J{E}[H{E}[?25lcleared{E}[?25h\n"
        f"erase{E}[K to end{E}[0K\n"
        f"{E}]0;window title\x07title removed\n"
        f"{E}]8;;https://example.com{E}\\link text{E}]8;;{E}\\\n"
        f"{E}(Bcharset{E}(B\n"
        f"{E}7saved{E}8 cursor\n"
        f"{E}P1$r0m{E}\\device string\n"
        "bell\x07 and backk\x08space\n")

    yield "progress_bars", (
        "".join(f"\r[{'#' * n:<10}] {n * 10}%" for n in range(11)) + "\n"
        + f"downloading a very long file name\r{E}[Kdone\n"
        + "layer a: waiting\nlayer b: waiting\nlayer c: waiting\n"
        + f"{E}[3A\r{E}[2K{E}[32mlayer a: done{E}[0m\n"
        + f"{E}[1B\r{E}[2Klayer c: 50%\n"
        + f"spinner |\b/\b-\b{sgr(32, chr(0x2714))}\n"
        + "一二三四\rab\n")

    yield "carriage_returns", (
        "crlf line\r\n"
        "progress 10%\rprogress 50%\rprogress 100%\r\n"
        "doubled\r\r\n"
        "last\r")

    yield "malformed", (
        f"{E}[999mout of range{E}[0m\n"
        f"{E}[38mmissing args{E}[0m\n"
        f"{E}[38;5mshort 256{E}[0m\n"
        f"{E}[38;2;1;2mshort rgb{E}[0m\n"
        f"{E}[38;5;300mbig index{E}[0m\n"
        f"{E}[99999999999999999999mhuge{E}[0m\n"
        f"{E}[{';'.join(['1'] * 60)}mmany params{E}[0m\n"
        f"{E}[{'1;' * 200}31mover long{E}[0m\n"
        f"{E}[31\nbroken by newline\n"
        f"{E}]0;unterminated title\n"
        f"next line survives\n"
        f"{E}{E}[32mdouble escape{E}[0m\n"
        f"truncated at end {E}[3")

    yield "unicode", (
        f"{sgr(32, '✔')} passed  {sgr(31, '✘')} failed\n"
        "héllo wörld — 日本語 🚀\n"
        "┌──────┐\n│ box  │\n└──────┘\n")

    yield "utf8_bom", "\ufefffile saved with a byte order mark\n"


def main():
    CASES.mkdir(exist_ok=True)
    for name, text in inputs():
        (CASES / f"{name}.ansi").write_bytes(text.encode("utf-8"))


if __name__ == "__main__":
    main()
