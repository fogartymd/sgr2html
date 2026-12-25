CFLAGS ?= -O2
WARNINGS = -std=c99 -Wall -Wextra -Wpedantic -Wshadow -Wconversion
PYTHON ?= python3

ansi2html: color.c
	$(CC) $(WARNINGS) $(CFLAGS) -o $@ color.c

test: ansi2html
	$(PYTHON) tests/run_tests.py --bin ./ansi2html

# Run the tests with memory and undefined-behavior checking.
sanitize:
	$(CC) $(WARNINGS) -g -fsanitize=address,undefined \
	    -fno-sanitize-recover=all -o ansi2html-san color.c
	$(PYTHON) tests/run_tests.py --bin ./ansi2html-san

clean:
	rm -f ansi2html ansi2html-san

.PHONY: test sanitize clean
