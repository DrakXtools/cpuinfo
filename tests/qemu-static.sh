. ./tests/qemu-target.sh
export CC="$CC -static"
export CFLAGS="-O2"
export LDFLAGS="-O2"
"$RUNNER" --version
./configure --target-cpu="$cpu" --enable-static --with-c-standard=gnu23
grep -qx '#define HAVE_DESIGNATED_INITIALIZERS 1' config.h
make -j2 AR="${ZIG:-zig} ar" RANLIB="${ZIG:-zig} ranlib"
