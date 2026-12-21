#!/bin/sh
set -eu
# Use the same target and static archive as the CLI tests.
. ./tests/qemu-static.sh
root=$PWD
src=${PY_SRC:?path to CPython source}
mode=${2:?gil or free}
case $mode in
  free) flag=--disable-gil ;;
  gil) flag= ;;
  *) exit 2 ;;
esac
host=$target
case $arch in
  i386) host=i686-linux-musl ;;
  x86_64) host=x86_64-unknown-linux-musl ;;
esac
mkdir -p "build-$mode/Modules"
cd "build-$mode"
# Isolate objects compiled against different pyconfig.h files and object layouts.
export ZIG_GLOBAL_CACHE_DIR="$PWD/zig-global" ZIG_LOCAL_CACHE_DIR="$PWD/zig-local"
cp "$root/src/bindings/python/CPUInfo.c" "$src/Modules/"
echo "_cpuinfo_native CPUInfo.c -I$root/src $root/libcpuinfo.a" >Modules/Setup.local
export AR="${ZIG:-zig} ar" RANLIB="${ZIG:-zig} ranlib" CFLAGS="-O1 -g0" LDFLAGS="-O1"
export ac_cv_file__dev_ptmx=yes ac_cv_file__dev_ptc=no ac_cv_buggy_getaddrinfo=no
export PKG_CONFIG=false
unset PYTHON_GIL PYTHONOPTIMIZE PYTHONHOME PYTHONPATH
"$src/configure" --build="$(CC=cc "$src/config.guess")" --host="$host" \
    --with-build-python="$(command -v python3.14)" --without-ensurepip \
    --disable-test-modules ${flag:+"$flag"}
# CPython records its build timestamp. Zig treats __DATE__ and __TIME__ as errors.
SOURCE_DATE_EPOCH=$(stat -c %Y "$src/configure") make -s -j4 python EXTRA_CFLAGS=-Wno-date-time
# Use the same synthetic hierarchy for C and Python, including no-GIL.
. "$root/tests/cache-fixture.sh"
set --
if cache_fixture_arch "$arch"; then
    fixture=$(mktemp -d)
    trap 'rm -rf "$fixture"' EXIT
    cache_fixture "$fixture"
    set -- -L "$fixture"
fi
PYTHONPATH="$src/Lib:$root/src/bindings/python" timeout 180 "$RUNNER" "$@" ./python -BS -Werror::RuntimeWarning "$root/tests/guest_python.py" "$cpu" "$mode"
