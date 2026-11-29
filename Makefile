# Host build: portable code in src/core, unit tests in tests/, run on the Mac.
# QNX build targets are added once the toolchain container exists (plan Task 1).

ifeq ($(origin CC),default)
CC := clang
endif

# This Mac's default SDK (MacOSX27.0) has .tbd files the Command Line Tools
# linker rejects ("unknown architecture"). The macOS 26 SDK links fine.
ifeq ($(shell uname),Darwin)
SDKROOT ?= $(lastword $(wildcard /Library/Developer/CommandLineTools/SDKs/MacOSX26*.sdk))
export SDKROOT
endif

CFLAGS  ?= -std=c11 -Wall -Wextra -Werror -O1 -g -Isrc/core -Isrc/store -Itests
LDLIBS  ?= -lm -lsqlite3

# Python tests use the project venv (has scipy) when it exists.
PYTHON     ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)

CORE_SRC   := $(wildcard src/core/*.c)
# The host build has SQLite only; DuckDB is linked on QNX (HAVE_DUCKDB).
STORE_SRC  := src/store/store.c src/store/store_sqlite.c
TEST_SRC   := $(wildcard tests/test_*.c)
TEST_BINS  := $(patsubst tests/%.c,build/host/%,$(TEST_SRC))

.PHONY: test clean qnx

# QNX build: runs inside the qnx-build container (tools/qnx.sh build).
QCC      ?= qcc -Vgcc_ntoaarch64le
QCFLAGS  ?= -std=gnu11 -Wall -Wextra -Werror -O2 -Isrc/core
QNX_SRC  := $(wildcard src/qnx/*.c)
QNX_BINS := $(patsubst src/qnx/%.c,build/qnx/%,$(QNX_SRC))

qnx: $(QNX_BINS)

build/qnx/%: src/qnx/%.c $(CORE_SRC)
	@mkdir -p build/qnx
	$(QCC) $(QCFLAGS) -o $@ $< $(CORE_SRC) -lm

test: $(TEST_BINS)
	@status=0; for t in $(TEST_BINS); do echo "== $$t"; ./$$t || status=1; done; \
	echo "== python tests"; $(PYTHON) -m unittest discover -s tests -p 'test_*.py' -t . || status=1; exit $$status

build/host/%: tests/%.c $(CORE_SRC) $(STORE_SRC) tests/test.h
	@mkdir -p build/host
	$(CC) $(CFLAGS) -o $@ $< $(CORE_SRC) $(STORE_SRC) $(LDLIBS)

clean:
	rm -rf build
