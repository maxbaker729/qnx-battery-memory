#!/usr/bin/env bash
# Copy the QNX DuckDB build (header + stripped library) from ../duckdb-qnx
# into third_party/duckdb, where the QNX build container can see it.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="${DUCKDB_QNX:-$HOME/Documents/duckdb-qnx}"
mkdir -p "$ROOT/third_party/duckdb"
cp "$SRC/duckdb/src/include/duckdb.h" "$SRC/build/run/libduckdb.so" "$ROOT/third_party/duckdb/"
ls -la "$ROOT/third_party/duckdb"
