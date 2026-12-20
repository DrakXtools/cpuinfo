#!/bin/sh
# Run from the repository root. Each CI job has its own checkout.
set -eu
arch=${1:?specify a QEMU user-mode target}
cpu=$arch
target=$arch-linux-musl
case "$arch" in
    arm) target=arm-linux-musleabihf ;;
    aarch64|riscv32|riscv64|loongarch64) ;;
    i386) target=x86-linux-musl ;;
    x86_64) ;;
    ppc) target=powerpc-linux-musleabihf ;;
    ppc64le) target=powerpc64le-linux-musl; cpu=ppc64 ;;
    ppc64) target=powerpc64-linux-musl ;;
    mips) target=mips-linux-musleabihf ;;
    mips64) target=mips64-linux-muslabi64 ;;
    *) echo "Unknown QEMU target: $arch" >&2; exit 2 ;;
esac

export RUNNER=qemu-$arch
export CC="${ZIG:-zig} cc -target $target -static"
export CFLAGS="-O2"
export LDFLAGS="-O2"
"$RUNNER" --version
./configure --target-cpu="$cpu" --enable-static --with-c-standard=gnu23
grep -qx '#define HAVE_DESIGNATED_INITIALIZERS 1' config.h
make -j2 AR="${ZIG:-zig} ar" RANLIB="${ZIG:-zig} ranlib"
$CC $CFLAGS -std=gnu23 -Isrc tests/native.c libcpuinfo.a -o native
"$RUNNER" ./native
"$RUNNER" ./cpuinfo
$CC $CFLAGS -std=gnu23 -Isrc tests/guest.c libcpuinfo.a -o guest
"$RUNNER" ./guest "$cpu"
case "$arch" in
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
