/*
 * sgr2html.c - convert terminal output containing ANSI escape codes to HTML.
 *
 * The input is read one byte at a time by a small state machine, so there is
 * no limit on line length. Text goes into a single <pre> block, which keeps
 * the terminal's spacing, and each run of styled text becomes a <span> with an
 * inline style. Inline styles survive copy/paste and embedding better than a
 * style sheet does.
 */
#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS     /* plain fopen is fine here */
#endif

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <sys/stat.h>
#endif

enum {
    EXIT_BAD_INPUT = 1,     /* bad arguments, or input can't be read */
    EXIT_BAD_OUTPUT = 2     /* output can't be created or written */
};

/* A color is COLOR_DEFAULT, a palette index 0-255, or COLOR_RGB | 0xRRGGBB. */
#define COLOR_DEFAULT   (-1L)
#define COLOR_RGB       (0x1000000L)

enum {
    ATTR_BOLD      = 1 << 0,
    ATTR_DIM       = 1 << 1,
    ATTR_ITALIC    = 1 << 2,
    ATTR_UNDERLINE = 1 << 3,
    ATTR_REVERSE   = 1 << 4,
    ATTR_CONCEAL   = 1 << 5,
    ATTR_STRIKE    = 1 << 6
};

struct style {
    long fg;
    long bg;
    unsigned attrs;
};

static const struct style PLAIN = { COLOR_DEFAULT, COLOR_DEFAULT, 0 };

struct theme {
    long page_bg;
    long page_fg;
    long ansi[16];          /* the 16 basic colors, readable on page_bg */
};

/* Default theme: darkened colors, so that yellow and friends stay readable. */
static const struct theme LIGHT = {
    0xd3d3d3, 0x000000,
    { 0x000000, 0xa30000, 0x005f00, 0x6b4e00,
      0x0000c0, 0x870087, 0x005a66, 0x4d4d4d,
      0x555555, 0xb30000, 0x006400, 0x705300,
      0x1a1ae6, 0x990099, 0x00606e, 0x595959 }
};

static const struct theme DARK = {
    0x1e1e1e, 0xd4d4d4,
    { 0x767676, 0xf14c4c, 0x0dbc79, 0xe5e510,
      0x3b8eea, 0xd670d6, 0x11a8cd, 0xe5e5e5,
      0x8a8a8a, 0xff6e6e, 0x23d18b, 0xf5f543,
      0x6cb0ff, 0xe68ae6, 0x29b8db, 0xffffff }
};

/*
 * xterm's 16 colors. Used whenever the program chose a background color, so
 * that its foreground/background pairing is reproduced as it was.
 */
static const long XTERM[16] = {
    0x000000, 0xcd0000, 0x00cd00, 0xcdcd00,
    0x0000ee, 0xcd00cd, 0x00cdcd, 0xe5e5e5,
    0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00,
    0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff
};

enum parse_state {
    STATE_TEXT,
    STATE_ESC,              /* after ESC */
    STATE_ESC_INTERMEDIATE, /* e.g. ESC ( B */
    STATE_CSI,              /* ESC [ ... */
    STATE_STRING,           /* OSC, DCS, etc: discarded up to BEL or ESC \ */
    STATE_STRING_ESC        /* ESC seen inside a string */
};

#define CSI_MAX     256     /* longer control sequences are discarded */
#define PARAMS_MAX  32
#define SUBS_MAX    6

struct converter {
    FILE *out;
    const struct theme *theme;
    enum parse_state state;
    char csi[CSI_MAX];
    size_t csi_len;
    bool csi_overflow;
    struct style current;   /* style requested by the input so far */
    struct style open;      /* style of the open <span>, or PLAIN */
    bool pending_cr;        /* CR seen; meaning depends on what follows */
};

/* ---------------------------------------------------------------- output */

static bool same_style(const struct style *a, const struct style *b)
{
    return a->fg == b->fg && a->bg == b->bg && a->attrs == b->attrs;
}

/* Turn a color into 0xRRGGBB, using `basic` for the first 16 palette entries. */
static long to_rgb(long color, const long basic[16])
{
    static const int cube[6] = { 0, 95, 135, 175, 215, 255 };

    if (color & COLOR_RGB)
        return color & 0xffffff;
    if (color < 16)
        return basic[color];
    if (color < 232) {
        long n = color - 16;
        return ((long)cube[n / 36] << 16) | ((long)cube[n / 6 % 6] << 8)
             | cube[n % 6];
    }
    return (8 + 10 * (color - 232)) * 0x010101L;
}

/* Black or white, whichever reads better on the given background. */
static long contrasting(long rgb)
{
    long luma = 299 * ((rgb >> 16) & 0xff) + 587 * ((rgb >> 8) & 0xff)
              + 114 * (rgb & 0xff);
    return luma > 110000 ? 0x000000 : 0xffffff;
}

static void open_span(const struct converter *cv, const struct style *st)
{
    const struct theme *th = cv->theme;
    long fg = COLOR_DEFAULT;
    long bg = COLOR_DEFAULT;

    if (st->attrs & ATTR_REVERSE) {
        fg = st->bg == COLOR_DEFAULT ? th->page_bg : to_rgb(st->bg, XTERM);
        bg = st->fg == COLOR_DEFAULT ? th->page_fg : to_rgb(st->fg, XTERM);
    } else if (st->bg != COLOR_DEFAULT) {
        bg = to_rgb(st->bg, XTERM);
        fg = st->fg == COLOR_DEFAULT ? contrasting(bg) : to_rgb(st->fg, XTERM);
    } else if (st->fg != COLOR_DEFAULT) {
        fg = to_rgb(st->fg, th->ansi);
    }

    fputs("<span style=\"", cv->out);
    if (st->attrs & ATTR_CONCEAL)
        fputs("color:transparent;", cv->out);
    else if (fg != COLOR_DEFAULT)
        fprintf(cv->out, "color:#%06lx;", fg);
    if (bg != COLOR_DEFAULT)
        fprintf(cv->out, "background-color:#%06lx;", bg);
    if (st->attrs & ATTR_BOLD)
        fputs("font-weight:bold;", cv->out);
    if (st->attrs & ATTR_DIM)
        fputs("opacity:0.7;", cv->out);
    if (st->attrs & ATTR_ITALIC)
        fputs("font-style:italic;", cv->out);
    if (st->attrs & (ATTR_UNDERLINE | ATTR_STRIKE))
        fprintf(cv->out, "text-decoration:%s%s%s;",
                st->attrs & ATTR_UNDERLINE ? "underline" : "",
                (st->attrs & ATTR_UNDERLINE) && (st->attrs & ATTR_STRIKE)
                    ? " " : "",
                st->attrs & ATTR_STRIKE ? "line-through" : "");
    fputs("\">", cv->out);
}

/* Close and open spans as needed so that output matches the current style. */
static void sync_span(struct converter *cv, const struct style *want)
{
    if (same_style(&cv->open, want))
        return;
    if (!same_style(&cv->open, &PLAIN))
        fputs("</span>", cv->out);
    if (!same_style(want, &PLAIN))
        open_span(cv, want);
    cv->open = *want;
}

static void put_escaped(int c, FILE *out)
{
    switch (c) {
    case '&': fputs("&amp;", out); break;
    case '<': fputs("&lt;", out);  break;
    case '>': fputs("&gt;", out);  break;
    case '"': fputs("&quot;", out); break;
    default:  putc(c, out);        break;
    }
}

/* Write one byte of visible text. UTF-8 sequences pass through unchanged. */
static void put_text(struct converter *cv, int c)
{
    if (cv->pending_cr) {
        /* A lone CR redraws a line, as progress bars do. Keep every version. */
        cv->pending_cr = false;
        putc('\n', cv->out);
    }
    sync_span(cv, &cv->current);
    put_escaped(c, cv->out);
}

/* ------------------------------------------------------------- SGR codes */

struct param {
    int sub[SUBS_MAX];      /* "38:5:196" is one param with three subs */
    int count;
};

/* Split "1;38:5:196" into params. Empty fields count as zero. */
static int split_params(const char *s, struct param p[PARAMS_MAX])
{
    int n = 0;

    memset(p, 0, PARAMS_MAX * sizeof p[0]);
    p[0].count = 1;
    for (; *s != '\0'; s++) {
        if (*s >= '0' && *s <= '9') {
            int *v = &p[n].sub[p[n].count - 1];
            if (*v < 100000)        /* clamp: avoids overflow */
                *v = *v * 10 + (*s - '0');
        } else if (*s == ':') {
            if (p[n].count < SUBS_MAX)
                p[n].count++;
        } else {                    /* ';' */
            if (n + 1 == PARAMS_MAX)
                break;
            p[++n].count = 1;
        }
    }
    return n + 1;
}

static long rgb_color(int r, int g, int b)
{
    if (r > 255 || g > 255 || b > 255)
        return COLOR_DEFAULT;
    return COLOR_RGB | ((long)r << 16) | ((long)g << 8) | b;
}

/*
 * Parse the extended color that starts at p[*i] (a 38 or 48). Handles both
 * "38;5;N" / "38;2;R;G;B" and the colon forms. Advances *i past what it used.
 * Returns false if the sequence is malformed.
 */
static bool extended_color(const struct param *p, int n, int *i, long *color)
{
    const struct param *first = &p[*i];

    if (first->count > 1) {                             /* colon form */
        const int *s = first->sub;
        int count = first->count;

        if (s[1] == 5 && count >= 3 && s[2] <= 255)
            *color = s[2];
        else if (s[1] == 2 && count >= 5)               /* maybe color space */
            *color = rgb_color(s[count - 3], s[count - 2], s[count - 1]);
        else
            return false;
        return true;
    }

    if (*i + 2 < n && p[*i + 1].sub[0] == 5 && p[*i + 2].sub[0] <= 255) {
        *color = p[*i + 2].sub[0];
        *i += 2;
        return true;
    }
    if (*i + 4 < n && p[*i + 1].sub[0] == 2) {
        *color = rgb_color(p[*i + 2].sub[0], p[*i + 3].sub[0],
                           p[*i + 4].sub[0]);
        *i += 4;
        return true;
    }
    return false;
}

/* Apply a "Select Graphic Rendition" sequence: the part between ESC[ and m. */
static void apply_sgr(struct style *st, const char *params)
{
    struct param p[PARAMS_MAX];
    int n = split_params(params, p);

    for (int i = 0; i < n; i++) {
        int code = p[i].sub[0];

        if (code >= 30 && code <= 37)        st->fg = code - 30;
        else if (code >= 40 && code <= 47)   st->bg = code - 40;
        else if (code >= 90 && code <= 97)   st->fg = code - 90 + 8;
        else if (code >= 100 && code <= 107) st->bg = code - 100 + 8;
        else switch (code) {
        case 0:  *st = PLAIN;                    break;
        case 1:  st->attrs |= ATTR_BOLD;         break;
        case 2:  st->attrs |= ATTR_DIM;          break;
        case 3:  st->attrs |= ATTR_ITALIC;       break;
        case 4:                                  /* 4:0 means no underline */
            if (p[i].count > 1 && p[i].sub[1] == 0)
                st->attrs &= ~(unsigned)ATTR_UNDERLINE;
            else
                st->attrs |= ATTR_UNDERLINE;
            break;
        case 7:  st->attrs |= ATTR_REVERSE;      break;
        case 8:  st->attrs |= ATTR_CONCEAL;      break;
        case 9:  st->attrs |= ATTR_STRIKE;       break;
        case 21: st->attrs |= ATTR_UNDERLINE;    break;  /* double underline */
        case 22: st->attrs &= ~(unsigned)(ATTR_BOLD | ATTR_DIM); break;
        case 23: st->attrs &= ~(unsigned)ATTR_ITALIC;      break;
        case 24: st->attrs &= ~(unsigned)ATTR_UNDERLINE;   break;
        case 27: st->attrs &= ~(unsigned)ATTR_REVERSE;     break;
        case 28: st->attrs &= ~(unsigned)ATTR_CONCEAL;     break;
        case 29: st->attrs &= ~(unsigned)ATTR_STRIKE;      break;
        case 39: st->fg = COLOR_DEFAULT;         break;
        case 49: st->bg = COLOR_DEFAULT;         break;
        case 38:
        case 48:
            if (!extended_color(p, n, &i, code == 38 ? &st->fg : &st->bg))
                return;     /* can't tell where the next code starts */
            break;
        default:
            break;          /* blink, fonts, etc: no HTML equivalent */
        }
    }
}

/* ---------------------------------------------------------------- parser */

static void finish_csi(struct converter *cv, int final)
{
    if (final != 'm' || cv->csi_overflow)
        return;             /* cursor movement, erase, etc: discard */
    cv->csi[cv->csi_len] = '\0';
    /* Private or intermediate bytes mean this "m" isn't SGR. */
    if (strspn(cv->csi, "0123456789;:") == cv->csi_len)
        apply_sgr(&cv->current, cv->csi);
}

static void text_byte(struct converter *cv, int c)
{
    if (c == 0x1b) {
        cv->state = STATE_ESC;
    } else if (c == '\r') {
        cv->pending_cr = true;
    } else if (c == '\n') {
        cv->pending_cr = false;
        /* Keep every line self-contained, so any excerpt copies cleanly. */
        sync_span(cv, &PLAIN);
        putc('\n', cv->out);
    } else if (c == '\t' || (c >= 0x20 && c != 0x7f)) {
        put_text(cv, c);
    }
    /* Other control characters have no visible form and are dropped. */
}

static void feed(struct converter *cv, int c)
{
    switch (cv->state) {
    case STATE_TEXT:
        text_byte(cv, c);
        return;

    case STATE_ESC:
        if (c == '[') {
            cv->state = STATE_CSI;
            cv->csi_len = 0;
            cv->csi_overflow = false;
            return;
        }
        if (c == ']' || c == 'P' || c == 'X' || c == '^' || c == '_') {
            cv->state = STATE_STRING;
            return;
        }
        if (c >= 0x20 && c <= 0x2f) {
            cv->state = STATE_ESC_INTERMEDIATE;
            return;
        }
        break;

    case STATE_ESC_INTERMEDIATE:
        if (c >= 0x20 && c <= 0x2f)
            return;
        break;

    case STATE_CSI:
        if (c >= 0x20 && c <= 0x3f) {
            if (cv->csi_len + 1 < CSI_MAX)
                cv->csi[cv->csi_len++] = (char)c;
            else
                cv->csi_overflow = true;
            return;
        }
        if (c >= 0x40 && c <= 0x7e) {
            finish_csi(cv, c);
            cv->state = STATE_TEXT;
            return;
        }
        break;

    case STATE_STRING:
        if (c == 0x07) {
            cv->state = STATE_TEXT;
        } else if (c == 0x1b) {
            cv->state = STATE_STRING_ESC;
        } else if (c == '\n') {     /* truncated: don't swallow the file */
            cv->state = STATE_TEXT;
            text_byte(cv, c);
        }
        return;

    case STATE_STRING_ESC:
        if (c == '\\') {
            cv->state = STATE_TEXT;
            return;
        }
        cv->state = STATE_ESC;      /* a new sequence cut the string off */
        feed(cv, c);
        return;
    }

    /* The final byte of a short escape, or something that doesn't belong. */
    cv->state = STATE_TEXT;
    if (c < 0x30 || c > 0x7e)
        text_byte(cv, c);
}

/* -------------------------------------------------------------- document */

static void write_header(FILE *out, const struct theme *th,
                         const char *title, bool fragment)
{
    if (!fragment) {
        fputs("<!DOCTYPE html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n"
              "<title>", out);
        for (; *title != '\0'; title++)
            put_escaped((unsigned char)*title, out);
        fprintf(out, "</title>\n</head>\n"
                     "<body style=\"margin:0;background-color:#%06lx;\">\n",
                th->page_bg);
    }
    /* HTML ignores one newline right after <pre>, so this one is safe. */
    fprintf(out, "<pre style=\"margin:0;padding:1em;overflow-x:auto;"
                 "background-color:#%06lx;color:#%06lx;"
                 "font-family:Consolas,Menlo,'DejaVu Sans Mono',monospace;\">\n",
            th->page_bg, th->page_fg);
}

static void write_footer(struct converter *cv, bool fragment)
{
    sync_span(cv, &PLAIN);
    fputs("</pre>\n", cv->out);
    if (!fragment)
        fputs("</body>\n</html>\n", cv->out);
}

/* --------------------------------------------------------------- program */

static void usage(FILE *to, const char *prog)
{
    fprintf(to,
        "Usage: %s [options] FILE\n"
        "Convert terminal output with ANSI color codes to HTML.\n"
        "\n"
        "  FILE        input file, or - for standard input\n"
        "  -o OUTPUT   output file, or - for standard output\n"
        "              (default: FILE.html, or standard output for -)\n"
        "  --dark      dark background (default is light gray)\n"
        "  --fragment  write only the <pre> block, for pasting into a page\n"
        "  -h, --help  show this help\n",
        prog);
}

/* True if both names refer to one file, which writing would destroy. */
static bool same_file(const char *a, const char *b)
{
#ifndef _WIN32
    struct stat sa, sb;
    if (stat(a, &sa) == 0 && stat(b, &sb) == 0)
        return sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
#endif
    return strcmp(a, b) == 0;
}

static const char *base_name(const char *path)
{
    const char *base = path;

    for (; *path != '\0'; path++)
        if (*path == '/' || *path == '\\')
            base = path + 1;
    return base;
}

int main(int argc, char *argv[])
{
    const char *in_name = NULL;
    const char *out_name = NULL;
    char default_name[FILENAME_MAX];
    struct converter cv = { 0 };
    bool fragment = false;
    bool options_done = false;
    FILE *in;

    cv.theme = &LIGHT;
    cv.current = PLAIN;
    cv.open = PLAIN;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (options_done || arg[0] != '-' || arg[1] == '\0') {
            if (in_name != NULL) {
                fprintf(stderr, "%s: only one input file, please\n", argv[0]);
                return EXIT_BAD_INPUT;
            }
            in_name = arg;
        } else if (strcmp(arg, "--") == 0) {
            options_done = true;
        } else if (strcmp(arg, "-o") == 0 && i + 1 < argc) {
            out_name = argv[++i];
        } else if (strcmp(arg, "--dark") == 0) {
            cv.theme = &DARK;
        } else if (strcmp(arg, "--fragment") == 0) {
            fragment = true;
        } else if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            usage(stdout, argv[0]);
            return 0;
        } else {
            usage(stderr, argv[0]);
            return EXIT_BAD_INPUT;
        }
    }
    if (in_name == NULL) {
        usage(stderr, argv[0]);
        return EXIT_BAD_INPUT;
    }

    bool from_stdin = strcmp(in_name, "-") == 0;
    if (out_name == NULL) {
        if (from_stdin) {
            out_name = "-";
        } else {
            int len = snprintf(default_name, sizeof default_name,
                               "%s.html", in_name);
            if (len < 0 || (size_t)len >= sizeof default_name) {
                fprintf(stderr, "%s: file name too long\n", argv[0]);
                return EXIT_BAD_INPUT;
            }
            out_name = default_name;
        }
    }
    bool to_stdout = strcmp(out_name, "-") == 0;

#ifdef _WIN32
    /* Pass bytes through untouched; the parser handles CR LF itself. */
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    in = from_stdin ? stdin : fopen(in_name, "rb");
    if (in == NULL) {
        perror(in_name);
        return EXIT_BAD_INPUT;
    }

    /* Look for a byte order mark before creating any output. */
    unsigned char head[3];
    size_t head_len = fread(head, 1, sizeof head, in);
    if (ferror(in)) {
        perror(in_name);
        return EXIT_BAD_INPUT;
    }
    if (head_len >= 2 && ((head[0] == 0xff && head[1] == 0xfe) ||
                          (head[0] == 0xfe && head[1] == 0xff))) {
        fprintf(stderr, "%s: input is UTF-16; save it as UTF-8 first\n",
                in_name);
        return EXIT_BAD_INPUT;
    }
    size_t start = 0;
    if (head_len == 3 && memcmp(head, "\xef\xbb\xbf", 3) == 0)
        start = 3;

    if (!to_stdout && !from_stdin && same_file(in_name, out_name)) {
        fprintf(stderr, "%s: output would overwrite the input\n", out_name);
        return EXIT_BAD_OUTPUT;
    }
    cv.out = to_stdout ? stdout : fopen(out_name, "wb");
    if (cv.out == NULL) {
        perror(out_name);
        return EXIT_BAD_OUTPUT;
    }

    write_header(cv.out, cv.theme,
                 from_stdin ? "terminal output" : base_name(in_name),
                 fragment);
    for (size_t i = start; i < head_len; i++)
        feed(&cv, head[i]);
    for (int c; (c = getc(in)) != EOF; )
        feed(&cv, c);
    write_footer(&cv, fragment);

    if (ferror(in)) {
        perror(in_name);
        return EXIT_BAD_INPUT;
    }
    if (!from_stdin)
        fclose(in);

    bool write_failed = ferror(cv.out) != 0;
    if ((to_stdout ? fflush(cv.out) : fclose(cv.out)) != 0 || write_failed) {
        fprintf(stderr, "%s: write failed\n", to_stdout ? "stdout" : out_name);
        return EXIT_BAD_OUTPUT;
    }
    return 0;
}
