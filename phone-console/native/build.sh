#!/bin/sh
set -eu
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -f "$out/test"; rmdir "$out"' EXIT
cc -Wall -Wextra -Werror test.c -o "$out/test"
"$out/test"
aarch64-linux-gnu-gcc -std=gnu11 -O2 -Wall -Wextra -Werror -fstack-protector-strong -D_FORTIFY_SOURCE=2 -static-pie -pthread -s -o "${1:-/tmp/xnj}" xnj.c
