#!/usr/bin/env bash
# Check that the installed library can be used outside of bazel,
# by compiling and running examples/example.cpp with the static and the shared library.
#
# The headers of GMP must be available on the machine.
#
# Usage: scripts/check_install.sh <install_dir> [<gmp_include_dir>]
set -o errexit -o nounset -o pipefail

INSTALL_DIR=$(cd "$1" && pwd)
ROOT_DIR=$(cd "$(dirname "$0")/.." && pwd)
GMP_INCLUDE_DIR=${2:-}
CXX=${CXX:-c++}

OUT_DIR=$(mktemp -d)
trap 'rm -rf "$OUT_DIR"' EXIT

echo "=== Static library"
"$CXX" -std=c++20 -I"$INSTALL_DIR/include" ${GMP_INCLUDE_DIR:+"-I$GMP_INCLUDE_DIR"} "$ROOT_DIR/examples/example.cpp" "$INSTALL_DIR/lib/liblightrat.a" -o "$OUT_DIR/static"
"$OUT_DIR/static"

echo "=== Shared library"
"$CXX" -std=c++20 -I"$INSTALL_DIR/include" ${GMP_INCLUDE_DIR:+"-I$GMP_INCLUDE_DIR"} "$ROOT_DIR/examples/example.cpp" -L"$INSTALL_DIR/lib" -llightrat -Wl,-rpath,"$INSTALL_DIR/lib" -o "$OUT_DIR/shared"
# Make sure that the static library was not used instead
if [ "$(uname)" = "Darwin" ]; then otool -L "$OUT_DIR/shared"; else readelf -d "$OUT_DIR/shared"; fi | grep liblightrat
"$OUT_DIR/shared"
