# sgr2html

Turn colored terminal output into HTML, so you can attach it to a bug report or
share it with another developer without losing the colors.

It reads text containing ANSI escape codes and writes a `<pre>` block with the
same spacing and colors. It is a single C99 file with no dependencies.

## Build

    cc -O2 sgr2html.c -o sgr2html

Or run `make`. With Microsoft's compiler, from a Developer Command Prompt:

    cl sgr2html.c /Fe:sgr2html.exe

## Use

    ./sgr2html build.log              # writes build.log.html
    ./sgr2html -o out.html build.log  # choose the output name
    make 2>&1 | ./sgr2html - > out.html

| Option       | Effect                                                     |
|--------------|------------------------------------------------------------|
| `-o OUTPUT`  | Output file, or `-` for standard output                    |
| `--dark`     | Dark background (the default is light gray)                |
| `--fragment` | Write only the `<pre>` block, to paste into your own page  |
| `-h`         | Help                                                       |

## Capturing color

Selecting text in a terminal and copying it usually drops the color codes. Save
the program's output to a file instead. Most programs turn color off when their
output isn't a terminal, so ask for it:

    ls --color=always > out.txt
    grep --color=always pattern file > out.txt
    git -c color.ui=always diff > out.txt
    gcc -fdiagnostics-color=always file.c 2> out.txt

To record a whole session on Linux, use `script out.txt`, and `exit` when done.

Input must be UTF-8 (or ASCII). Windows PowerShell 5.1 writes UTF-16 when you
redirect with `>`, which this tool rejects with a message.

## Sharing in bug trackers

Attach the `.html` file and open it in a browser. Many trackers remove styling
from HTML pasted into a comment (GitHub does), so pasting the markup there will
not keep the colors.

## What is supported

- The 16 basic colors, 256-color and 24-bit color, foreground and background
- Bold, dim, italic, underline, reverse, conceal and strikethrough
- Other escape sequences (cursor movement, window titles, hyperlinks) are
  removed, keeping any visible text

On the light background, the 16 basic colors are darkened so they stay readable;
yellow looks olive, for example. When a program sets its own background color,
the standard xterm colors are used. 256-color and 24-bit colors are never
adjusted.

Redrawn text ends up as a terminal would show it, so a progress bar appears once,
in its final state. Carriage return, backspace, erase (`K`, `J`) and cursor
movement (`A` to `G`) are applied to the last 1,000 lines.

This is not a full terminal emulator. It doesn't know the width of your
terminal, so long lines never wrap, and commands that address the whole screen
(clear, go to row and column) are ignored, which keeps the earlier output.

## Tests

    make test       # needs Python 3
    make sanitize   # the same, with AddressSanitizer and UBSan

Each `tests/cases/*.ansi` file is converted and compared with the matching
`.html` file. After an intentional output change, run
`python3 tests/run_tests.py --update` and review the diff. Inputs come from
`tests/make_inputs.py`, or from real programs via `tests/capture_real.sh`.

## License

MIT. See [LICENSE](LICENSE).
