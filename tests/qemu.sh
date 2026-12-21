#!/bin/sh
# Run from the repository root. Each CI job has its own checkout.
set -eu
. ./tests/qemu-static.sh
$CC $CFLAGS -std=gnu23 -Isrc tests/native.c libcpuinfo.a -o native
"$RUNNER" ./native
"$RUNNER" ./cpuinfo
$CC $CFLAGS -std=gnu23 -Isrc tests/guest.c libcpuinfo.a -o guest
"$RUNNER" ./guest "$cpu"
case "$arch" in
    arm|aarch64|mips|mipsel|mips64|mips64el|riscv32|riscv64|loongarch64)
        sh tests/linux-cache.sh "$arch" ;;
esac
case "$arch" in
    mips|mipsel|mips64|mips64el) sh tests/qemu-mips.sh "$arch" ;;
    aarch64)
        "$RUNNER" -cpu cortex-a53 ./guest "$cpu" Cortex-A53
        "$RUNNER" -cpu cortex-a76 ./guest "$cpu" Cortex-A76
        "$RUNNER" -cpu neoverse-n1 ./guest "$cpu" "Neoverse N1" ;;
    ppc64le)
        "$RUNNER" -cpu power8 ./guest "$cpu" POWER8
        "$RUNNER" -cpu power9 ./guest "$cpu" POWER9
        "$RUNNER" -cpu power10 ./guest "$cpu" POWER10 ;;
    x86_64)
        "$RUNNER" -cpu Haswell ./guest "$cpu" Haswell
        "$RUNNER" -cpu EPYC ./guest "$cpu" Zen
        "$RUNNER" -cpu EPYC-Rome ./guest "$cpu" "Zen 2"
        "$RUNNER" -cpu EPYC-Milan ./guest "$cpu" "Zen 3" ;;
esac
