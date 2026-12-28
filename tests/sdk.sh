#!/bin/bash
set -eu
prefix=$(mktemp -d)
trap 'rm -rf "$prefix"' EXIT
for part in kit dev; do cmake --install "$1" --prefix "$prefix/sdk" --component "$part"; done
cp -r "$2/examples/Editor" "$prefix/"
cmake -S "$prefix/Editor" -B "$prefix/standalone" -G Ninja -DCMAKE_PREFIX_PATH="$prefix/sdk"
cmake --build "$prefix/standalone"
test -x "$prefix/standalone/example-editor"
