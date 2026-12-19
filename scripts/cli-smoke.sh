#!/usr/bin/env bash
set -eu

bin=${1:-./ctuff}
bin_dir=$(cd "$(dirname "$bin")" && pwd)
bin="$bin_dir/$(basename "$bin")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

expect_ok() {
    "$bin" "$@" >/dev/null 2>&1 || fail "expected success: $*"
}

expect_fail() {
    if "$bin" "$@" >/dev/null 2>&1; then
        fail "expected failure: $*"
    fi
}

expect_ok --version
expect_ok -h
expect_ok build --help
expect_ok --release build --help
expect_ok --cc clang build --help
expect_ok init
expect_ok --cc clang new foo
expect_ok new --cc clang bar
expect_fail --bogus
expect_fail frobnicate
expect_fail add x
expect_fail build extra

echo "CLI smoke tests passed"
