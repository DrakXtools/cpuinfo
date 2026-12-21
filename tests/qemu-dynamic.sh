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
# QEMU user mode can return ENOMEM for every page in musl's main-stack
# mremap probe. Use CPython's portable stack bounds instead.
export ac_cv_func_pthread_getattr_np=no
export ac_cv_file__dev_ptmx=yes ac_cv_file__dev_ptc=no ac_cv_buggy_getaddrinfo=no
unset PYTHON_GIL PYTHONOPTIMIZE PYTHONHOME PYTHONPATH
"$src/configure" "$@"
SOURCE_DATE_EPOCH=$(stat -c %Y "$src/configure") make -s -j4 python EXTRA_CFLAGS=-Wno-date-time
suffix=$(sed -n 's/^EXT_SUFFIX=[[:space:]]*//p' Makefile)
make -C "$root" python CC="$CC" PY_BUILD="$build/mod" PY_INCLUDE="$src/Include -I$build" PY_SUFFIX="$suffix"
# In 3.12 pathlib imports urllib.parse, which imports the math extension.
if [ "$version" = 3.12 ]; then
    make -s "Modules/math$suffix" EXTRA_CFLAGS=-Wno-date-time
    cp "Modules/math$suffix" mod/
fi
readelf -d "$build/mod/_cpuinfo_native$suffix" | grep -F "Shared library: [libcpuinfo.so.1]"
# Let QEMU map the executable first, so the loader cannot occupy its address.
interp=$(readelf -l ./python | sed -n 's/.*Requesting program interpreter: \(.*\)\]/\1/p')
case $interp in
    /lib/ld-musl-*.so.1) ln -sf libc.so "$root/loader$interp" ;;
    *) echo "Unexpected interpreter $interp" >&2; exit 1 ;;
esac
# Add sysfs to the existing private loader prefix; never replace the loader.
. "$root/tests/cache-fixture.sh"
if cache_fixture_arch "$arch"; then
    cache_fixture "$root/loader"
fi
PYTHONPATH="$src/Lib:$build/mod" timeout 180 "$RUNNER" -L "$root/loader" -E LD_LIBRARY_PATH="$root" ./python -BS -Werror::RuntimeWarning "$root/tests/guest_python.py" "$cpu" "$mode" "$version" "$build/mod/_cpuinfo_native$suffix"
