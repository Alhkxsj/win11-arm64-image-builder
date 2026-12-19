#!/bin/sh
# Build the external guest compatibility dependency from a local checkout.
set -eu
source_file="${1:?pass the U-AVF checkout}/tools/windows-reassessment/pmu-counter-emulation.S"
printf '%s  %s\n' f8a992a8cafbbb28377f672e229025fc57574ac521e9a23e335023f13a21ce03 "$source_file" | sha256sum -c -
temp=$(mktemp -d)
trap 'rm -f "$temp/pmu.o" "$temp/pmu.bin"; rmdir "$temp"' EXIT
aarch64-linux-gnu-as -march=armv8.3-a "$source_file" -o "$temp/pmu.o"
aarch64-linux-gnu-objcopy -O binary -j .text "$temp/pmu.o" "$temp/pmu.bin"
printf '%s  %s\n' 9db1194e6e461b436a7ed2ff579483555ec5b92848e58c7702f6ec202a252e7a "$temp/pmu.bin" | sha256sum -c -
install -m600 "$temp/pmu.bin" pmu.bin
