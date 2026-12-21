# Shared by native and QEMU C/Python cache regression tests.
cache_fixture_arch() {
    case "$1" in
        arm|aarch64|mips|mipsel|mips64|mips64el|riscv32|riscv64|loongarch64) return 0 ;;
        *) return 1 ;;
    esac
}

cache_fixture_entry() {
    mkdir -p "$1/index$2"
    printf '%s\n' "$3" > "$1/index$2/level"
    printf '%s\n' "$4" > "$1/index$2/type"
    printf '%s\n' "$5" > "$1/index$2/size"
}

cache_fixture() {
    cpu_dir=$1/sys/devices/system/cpu/cpu0
    cache_dir=$cpu_dir/cache
    mkdir -p "$cache_dir" "$1/proc" "$cpu_dir/topology" "$cpu_dir/cpufreq"
    printf "0\n" > "$cpu_dir/topology/thread_siblings_list"
    printf "0\n" > "$cpu_dir/topology/core_siblings_list"
    printf "900000\n" > "$cpu_dir/cpufreq/cpuinfo_max_freq"
    # A four-byte, big-endian device-tree clock of 2.4 GHz.
    mkdir -p "$1/sys/bus/cpu/devices/cpu0/of_node"
    printf '\217\015\030\000' > "$1/sys/bus/cpu/devices/cpu0/of_node/clock-frequency"
    # The MIPS backend intentionally requires a MIPS model before reading sysfs.
    printf 'processor : 0\ncpu model : MIPS 24Kc V0.1\nisa : mips32r2\n' > "$1/proc/cpuinfo"
    cache_fixture_entry "$cache_dir" 0 1 Instruction 32K
    cache_fixture_entry "$cache_dir" 2 1 Data 64K
    cache_fixture_entry "$cache_dir" 40 2 Unified 2M
    cache_fixture_entry "$cache_dir" 41 3 Unified 8M
    cache_fixture_entry "$cache_dir" 50 4 Unified 2147483647K
    for idx in 0 2 40 41; do
        echo 64 > "$cache_dir/index$idx/coherency_line_size"
        echo 8 > "$cache_dir/index$idx/ways_of_associativity"
        echo 0-1,8 > "$cache_dir/index$idx/shared_cpu_list"
    done
    echo 0 > "$cache_dir/index0/shared_cpu_list"
    echo 16 > "$cache_dir/index40/ways_of_associativity"
    echo 0-1,1 > "$cache_dir/index50/shared_cpu_list"
    echo 8x > "$cache_dir/index50/ways_of_associativity"
    echo 0 > "$cache_dir/index50/coherency_line_size"
    cache_fixture_entry "$cache_dir" 1 1 Data 64K
    rm -f "$cache_dir/index1/size"
    cache_fixture_entry "$cache_dir" 3 1 Unknown 64K
    cache_fixture_entry "$cache_dir" 4 1x Data 64K
    cache_fixture_entry "$cache_dir" 5 2 Unified 999999999999999999999M
    cache_fixture_entry "$cache_dir" 6 1 Data 64K
    rm -f "$cache_dir/index6/size"
    cache_fixture_entry "$cache_dir" 7 2 Unified 64KB
    cache_fixture_entry "$cache_dir" 8 2 Unified 0K
    cache_fixture_entry "$cache_dir" 9 -1 Data 64K
    cache_fixture_entry "$cache_dir" 10 2 Unified 2147483648K
    cache_fixture_entry "$cache_dir" 11 2 Unified 2097152M
    cache_fixture_entry "$cache_dir" 12 2 Unified 64K
    rm -f "$cache_dir/index12/level"
    cache_fixture_entry "$cache_dir" 13 2 Unified 184467440737095516160K
    cache_fixture_entry "$cache_dir" 14 2 Unified '64K
junk'
    cache_fixture_entry "$cache_dir" 15 2 Unified 64K
    rm -f "$cache_dir/index15/type"
    cache_fixture_entry "$cache_dir" 16 2147483648 Data 32K
    cache_fixture_entry "$cache_dir" 17 0 Data 32K
    cache_fixture_entry "$cache_dir" 18 2 Unified +64K
    cache_fixture_entry "$cache_dir" notnumber 1 Data 32K
    cache_fixture_entry "$cache_dir" 19 2 Unified 64K
    printf '64K\000junk\n' > "$cache_dir/index19/size"
    cache_fixture_entry "$cache_dir" 20 2 Unified 64K
    printf '%070dK\n' 1 > "$cache_dir/index20/size"
    # A valid sysfs value without its optional trailing newline.
    printf '32K' > "$cache_dir/index0/size"
}
