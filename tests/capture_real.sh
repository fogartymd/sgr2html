#!/bin/sh
# Recapture the tests/cases/real_*.ansi files from real programs.
# Output depends on tool versions, so review the diff and then run
# "python3 tests/run_tests.py --update".
set -eu

cases=$(cd "$(dirname "$0")/cases" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
export LC_ALL=C.UTF-8

mkdir src docs
touch notes.txt run.sh src/main.c
chmod +x run.sh
ln -s notes.txt link.txt
tar -czf backup.tar.gz notes.txt
ls -1 --color=always > "$cases/real_ls.ansi"

cat > bug.c <<'EOF'
#include <stdio.h>
int main(void)
{
    int unused;
    printf("%s\n", 42);
    return 0
}
EOF
gcc -Wall -fdiagnostics-color=always -c bug.c \
    > "$cases/real_gcc.ansi" 2>&1 || true

GREP_COLORS='ms=01;31:fn=35:ln=32:se=36' \
    grep -n --color=always -H 'int' bug.c > "$cases/real_grep.ansi"

printf 'one\ntwo\nthree\n' > before
printf 'one\n2\nthree\nfour\n' > after
GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null \
    git diff --no-index --color=always before after \
    > "$cases/real_git_diff.ansi" || true
