CFLAGS ?= -O2
WARNINGS = -std=c99 -Wall -Wextra -Wpedantic -Wshadow -Wconversion
PYTHON ?= python3

sgr2html: sgr2html.c
	$(CC) $(WARNINGS) $(CFLAGS) -o $@ sgr2html.c

test: sgr2html
	$(PYTHON) tests/run_tests.py --bin ./sgr2html

# Run the tests with memory and undefined-behavior checking.
sanitize:
	$(CC) $(WARNINGS) -g -fsanitize=address,undefined \
	    -fno-sanitize-recover=all -o sgr2html-san sgr2html.c
	$(PYTHON) tests/run_tests.py --bin ./sgr2html-san

clean:
	rm -f sgr2html sgr2html-san

.PHONY: test sanitize clean
