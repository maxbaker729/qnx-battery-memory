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

CFLAGS  ?= -std=c11 -Wall -Wextra -Werror -O1 -g -Isrc/core -Itests
LDLIBS  ?= -lm

CORE_SRC   := $(wildcard src/core/*.c)
TEST_SRC   := $(wildcard tests/test_*.c)
TEST_BINS  := $(patsubst tests/%.c,build/host/%,$(TEST_SRC))

.PHONY: test clean

test: $(TEST_BINS)
	@status=0; for t in $(TEST_BINS); do echo "== $$t"; ./$$t || status=1; done; exit $$status

build/host/%: tests/%.c $(CORE_SRC) tests/test.h
	@mkdir -p build/host
	$(CC) $(CFLAGS) -o $@ $< $(CORE_SRC) $(LDLIBS)

clean:
	rm -rf build
