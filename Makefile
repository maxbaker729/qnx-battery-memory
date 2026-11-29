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

.PHONY: test clean qnx evaluate

evaluate: build/host/evaluate
build/host/evaluate: tools/evaluate.c $(CORE_SRC)
	@mkdir -p build/host
	$(CC) $(CFLAGS) -O2 -o $@ $< $(CORE_SRC) -lm

# QNX build: runs inside the qnx-build container (tools/qnx.sh build).
# Programs are src/qnx/<name>.c with a main(); the rest of src/qnx is shared.
QCC      ?= qcc -Vgcc_ntoaarch64le
QCFLAGS  ?= -std=gnu11 -Wall -Wextra -Werror -O2 -Isrc/core -Isrc/store -Isrc/qnx
QNX_PROGS  := hello feed guard recorder learner bmstat dashd
QNX_SHARED := src/qnx/common.c src/qnx/state.c
QNX_BINS   := $(addprefix build/qnx/,$(QNX_PROGS))
# SQLite from the QNX SDK, linked in statically (the guest has no libsqlite3.so)
QNX_SQLITE := $(QNX_TARGET)/aarch64le/usr/lib/libsqlite3-noicuS.a

# The portable unit tests, cross-built to run on the guest too.
QNX_TESTS := $(patsubst tests/%.c,build/qnx/%,$(TEST_SRC))

# The storage tests again, against the DuckDB backend, when tools/get_duckdb.sh
# has copied the QNX DuckDB build into third_party/duckdb.
DUCKDB_DIR := third_party/duckdb
QNX_DUCKDB_TESTS := $(if $(wildcard $(DUCKDB_DIR)/libduckdb.so),build/qnx/test_store_duckdb)
build/qnx/test_store_duckdb: tests/test_store.c $(CORE_SRC) $(STORE_SRC) src/store/store_duckdb.c tests/test.h
	$(QCC) $(QCFLAGS) -Itests -I$(DUCKDB_DIR) -DHAVE_DUCKDB -o $@ $< $(CORE_SRC) $(STORE_SRC) src/store/store_duckdb.c \
	  $(QNX_SQLITE) -L$(DUCKDB_DIR) -lduckdb -lz -lm

qnx: $(QNX_BINS) $(QNX_TESTS) $(QNX_DUCKDB_TESTS)


# The driver screen's page is compiled into dashd.
build/qnx/index_html.h: web/index.html
	@mkdir -p build/qnx
	cd web && xxd -i index.html > ../build/qnx/index_html.h

build/qnx/dashd: src/qnx/dashd.c build/qnx/index_html.h $(QNX_SHARED) $(CORE_SRC) $(wildcard src/qnx/*.h)
	$(QCC) $(QCFLAGS) -Ibuild/qnx -Wl,-s -o $@ $< $(QNX_SHARED) $(CORE_SRC) -lsocket -lm

build/qnx/test_%: tests/test_%.c $(CORE_SRC) $(STORE_SRC) tests/test.h
	@mkdir -p build/qnx
	$(QCC) $(QCFLAGS) -Itests -Wl,-s -o $@ $< $(CORE_SRC) $(STORE_SRC) $(QNX_SQLITE) -lz -lm

# Only the programs that keep or read the history link storage (and SQLite);
# the guard and the feed stay small. -Wl,-s strips symbols: the guest disk is small.
QNX_STORE_PROGS := recorder learner bmstat
QNX_STORE_LIBS  := $(STORE_SRC) $(QNX_SQLITE) -lz

build/qnx/%: src/qnx/%.c $(QNX_SHARED) $(CORE_SRC) $(STORE_SRC) $(wildcard src/qnx/*.h)
	@mkdir -p build/qnx
	$(QCC) $(QCFLAGS) -Wl,-s -o $@ $< $(QNX_SHARED) $(CORE_SRC) $(if $(filter $*,$(QNX_STORE_PROGS)),$(QNX_STORE_LIBS)) -lm

test: $(TEST_BINS)
	@status=0; for t in $(TEST_BINS); do echo "== $$t"; ./$$t || status=1; done; \
	echo "== python tests"; $(PYTHON) -m unittest discover -s tests -p 'test_*.py' -t . || status=1; exit $$status

build/host/%: tests/%.c $(CORE_SRC) $(STORE_SRC) tests/test.h
	@mkdir -p build/host
	$(CC) $(CFLAGS) -o $@ $< $(CORE_SRC) $(STORE_SRC) $(LDLIBS)

clean:
	rm -rf build
