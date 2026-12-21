#!/bin/sh
# Run against the static library from a native or qemu.sh build.
set -eu
. ./tests/cache-fixture.sh
arch=${1:?native or QEMU target}
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
cache_fixture "$root"
if [ "$arch" = native ]; then
    # CSTD is explicitly passed by CI for the legacy dialect matrix.
    ${CC:-cc} ${CSTD:--std=gnu11} -I. -Isrc tests/linux-cache.c libcpuinfo.a -o "$root/test"
    "$root/test" "$cache_dir" valid
    topology=$root/hybrid
    for id in 0 1 2 3 8 9 10 11; do
        mkdir -p "$topology/cpu$id/topology"
        if [ "$id" -lt 4 ]; then group=$id,$((id + 4)); else group=$id; fi
        echo "$group" > "$topology/cpu$id/topology/core_cpus_list"
    done
    echo 0-11 > "$topology/cpu0/topology/package_cpus_list"
    "$root/test" "$topology" hybrid
    echo 3,8 > "$topology/cpu8/topology/core_cpus_list"
    "$root/test" "$topology" incomplete
    echo 0-2147483647 > "$topology/cpu0/topology/package_cpus_list"
    "$root/test" "$topology" incomplete
    case "$(uname -m)" in
        x86_64|i?86)
            ${CC:-cc} ${CSTD:--std=gnu11} -O2 -I. -Isrc tests/x86-probes.c \
                libcpuinfo.a -o "$root/probes"
            "$root/probes" ;;
    esac
    mkdir "$root/empty"
    "$root/test" "$root/empty" empty
    "$root/test" "$root/missing" empty
    ${CC:-cc} ${CSTD:--std=gnu11} -DCACHE_TEST_EINTR -I. -Isrc tests/linux-cache.c \
        libcpuinfo.a -Wl,--wrap=opendir,--wrap=openat,--wrap=read,--wrap=readdir -o "$root/interrupt"
    "$root/interrupt" "$cache_dir" valid
else
    . ./tests/qemu-target.sh
    $CC -static -std=gnu23 -I. -Isrc tests/linux-cache.c libcpuinfo.a -o "$root/test"
    "$RUNNER" -L "$root" "$root/test" --public valid
    rm -rf "$cache_dir"
    mkdir "$cache_dir"
    "$RUNNER" -L "$root" "$root/test" --public empty
fi
