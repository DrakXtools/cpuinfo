#!/bin/sh
# Run after the static build. Overlay Linux fixtures with qemu-user's -L.
set -eu
. ./tests/qemu-target.sh
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
sys=$root/sys/devices/system/cpu/cpu0
mkdir -p "$root/proc" "$sys/cpufreq" "$sys/topology"
echo 900000 > "$sys/cpufreq/cpuinfo_max_freq"
echo 0 > "$sys/topology/thread_siblings_list"
echo 0 > "$sys/topology/core_siblings_list"
cache() {
    dir=$sys/cache/index$1
    mkdir -p "$dir"
    echo "$2" > "$dir/level"
    echo "$3" > "$dir/type"
    echo "$4" > "$dir/size"
}
cache 0 1 Instruction 64K
cache 1 1 Data 64K
cache 2 2 Unified 512K
cache 3 0 Unknown 0K
cat > "$root/proc/cpuinfo" <<'PROC'
system type : Gdium
processor : 0
cpu model		: ICT Loongson-2 V0.3  FPU V0.1
isa : mips1 mips2 mips3
PROC
$CC -O2 -static -std=gnu23 -Isrc tests/mips.c libcpuinfo.a -o "$root/test"
"$RUNNER" -L "$root" "$root/test" gdium
if [ "$arch" = mips64el ]; then
    "$RUNNER" -cpu Loongson-3A4000 ./guest "$cpu"
    # The generic MIPS64r2 binary cannot run on a MIPS III Loongson 2F.
    $CC -mcpu=mips3 -static -O2 -std=gnu23 -I. -Isrc tests/mips.c \
        src/cpuinfo-common.c src/cpuinfo-linux.c src/cpuinfo-mips.c src/debug.c -o "$root/2f"
    "$RUNNER" -cpu Loongson-2F -L "$root" "$root/2f" gdium
fi
cache 0 1 Instruction 999999999999999999999M
cache 2 2 Unified 2M
echo 0-1 > "$sys/topology/thread_siblings_list"
echo 0-3 > "$sys/topology/core_siblings_list"
mkdir -p "$sys/../cpu2/topology"
echo 2-3 > "$sys/../cpu2/topology/thread_siblings_list"
cat > "$root/proc/cpuinfo" <<'PROC'
processor : 0
cpu model : MIPS 24Kc V0.1
isa : mips32r2 mips1
Options implemented : nofpuex
processor : 1
cpu model : ICT Loongson-2 V0.2  FPU V0.1
PROC
"$RUNNER" -L "$root" "$root/test" 24kc
echo 'model name : Host CPU' > "$root/proc/cpuinfo"
"$RUNNER" -L "$root" "$root/test" unknown
