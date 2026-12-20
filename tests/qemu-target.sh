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
