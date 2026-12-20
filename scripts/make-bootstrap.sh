#!/usr/bin/env bash
set -eu

cd "$(dirname "$0")/.."

case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) suffix=".exe" ;;
    *) suffix="" ;;
esac

seed="build/debug/ctuff"
artifact="build/debug/ctuff${suffix}"
temp_seed="build/debug/ctuff-bootstrap${suffix}"

run_round() {
    echo "== bootstrap round $1 =="
    make CC=clang
    test -f "$seed"
    cp "$seed" "$temp_seed"
    rm -f "$seed"
    "$temp_seed" build
    rm -f "$temp_seed"
    test -f "$artifact"
    bash scripts/cli-smoke.sh "$artifact"
}

run_round 1
make clean
test ! -d build
run_round 2
echo "make bootstrap passed"
