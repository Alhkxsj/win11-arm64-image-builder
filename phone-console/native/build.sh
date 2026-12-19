#!/bin/sh
set -eu
cd "$(dirname "$0")"
out=$(mktemp -d)
trap 'rm -f "$out/test" "$out/lock" "$out/input"; rmdir "$out"' EXIT
cc -Wall -Wextra -Werror test.c -o "$out/test"
"$out/test"
cc -Wall -Wextra -Werror test_lock.c -o "$out/lock"
"$out/lock"
cc -Wall -Wextra -Werror -pthread test_input.c -o "$out/input"
"$out/input"
aarch64-linux-gnu-gcc -std=gnu11 -O2 -Wall -Wextra -Werror -fstack-protector-strong -D_FORTIFY_SOURCE=2 -static-pie -pthread -s -o "${1:-/tmp/xnj}" xnj.c
