#!/bin/sh
# Zig supplies link-time stubs. Build a working musl loader for dlopen.
set -eu
. ./tests/qemu-target.sh
root=$PWD
host=$target
if [ "$arch" = i386 ]; then host=i686-linux-musl; fi
export CC="$CC -static" CFLAGS="-O2" LDFLAGS="-O2"
./configure --target-cpu="$cpu" --enable-shared --with-c-standard=gnu23
mkdir -p loader
cd loader
unset CFLAGS LDFLAGS
export CC="${ZIG:-zig} cc -target $target -O2 -fno-sanitize=all"
export ZIG_GLOBAL_CACHE_DIR="$PWD/cache"
# Collect the target compiler runtime in a private cache for musl's -nostdlib link.
echo 'int main(void) { return 0; }' > probe.c
$CC -dynamic probe.c -o probe
set -- "$ZIG_GLOBAL_CACHE_DIR"/o/*/libcompiler_rt.a
test "$#" = 1 && test -f "$1" || exit 1
# Hidden weak libc fallbacks from compiler-rt can hide musl's public
# definitions at link time. Keep the compiler helpers (__*) available.
# PowerPC64 local-entry annotations shift the symbol name to the right.
readelf -Ws "$1" | awk '$5 == "WEAK" && $6 == "HIDDEN" && $NF !~ /^_/ {print $NF}' > private.txt
llvm-objcopy-19 --localize-symbols=private.txt "$1" private.a
LIBCC="$PWD/private.a" "$root/musl-1.2.5/configure" --target="$host" --disable-static
make -s -j4 lib/libc.so
"$RUNNER" lib/libc.so ./probe
