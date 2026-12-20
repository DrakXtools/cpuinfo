#!/bin/sh
set -eu
. ./tests/qemu-target.sh
root=$PWD
version=${2:?Python minor version}
mode=${3:?gil or free}
set -- "$root"/Python-"$version".*/configure
test "$#" = 1 && test -f "$1" || exit 1
src=${1%/configure}
host=$target
case $arch in
  i386) host=i686-linux-musl ;;
  x86_64) host=x86_64-unknown-linux-musl ;;
esac
set -- --build="$(CC=cc "$src/config.guess")" --host="$host" --without-ensurepip
if [ "$version" = 3.10 ]; then
    export PYTHON_FOR_BUILD="$(command -v python3.10)"
else
    set -- "$@" --with-build-python="$(command -v python$version)" --disable-test-modules
fi
case $mode in
  free) set -- "$@" --disable-gil ;;
  gil) ;;
  *) exit 2 ;;
esac
build=$root/dynamic-$version-$mode
mkdir -p "$build"
cd "$build"
export ZIG_GLOBAL_CACHE_DIR="$build/zig-global" ZIG_LOCAL_CACHE_DIR="$build/zig-local"
export CC="$CC -dynamic" AR="${ZIG:-zig} ar" RANLIB="${ZIG:-zig} ranlib"
export READELF="$(command -v readelf)"
export CFLAGS="-O1 -g0" LDFLAGS="-O1" PKG_CONFIG=false
export ac_cv_file__dev_ptmx=yes ac_cv_file__dev_ptc=no ac_cv_buggy_getaddrinfo=no
unset PYTHON_GIL PYTHONOPTIMIZE PYTHONHOME PYTHONPATH
"$src/configure" "$@"
SOURCE_DATE_EPOCH=$(stat -c %Y "$src/configure") make -s -j4 python EXTRA_CFLAGS=-Wno-date-time
suffix=$(sed -n 's/^EXT_SUFFIX=[[:space:]]*//p' Makefile)
make -C "$root" python CC="$CC" PY_BUILD="$build/mod" PY_INCLUDE="$src/Include -I$build" PY_SUFFIX="$suffix"
readelf -d "$build/mod/_cpuinfo_native$suffix" | grep -F "Shared library: [libcpuinfo.so.1]"
PYTHONPATH="$src/Lib:$build/mod" timeout 180 "$RUNNER" "$root/loader/lib/libc.so" --library-path "$root" ./python -BS -Werror::RuntimeWarning "$root/tests/guest_python.py" "$cpu" "$mode" "$version" "$build/mod/_cpuinfo_native$suffix"
