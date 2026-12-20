# Shared by the native and CPython guest tests.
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
    mips|mipsel) target=$arch-linux-musleabihf ;;
    mips64|mips64el) target=$arch-linux-muslabi64 ;;
    *) echo "Unknown QEMU target: $arch" >&2; exit 2 ;;
esac

export RUNNER=qemu-$arch
export CC="${ZIG:-zig} cc -target $target"
