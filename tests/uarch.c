// SPDX-License-Identifier: LGPL-2.1-or-later
#undef NDEBUG
#include <assert.h>
#include <string.h>
#include "cpuinfo-uarch.h"

#define EXPECT(expr, label) do { \
    const char *actual = (expr); \
    assert(actual && !strcmp(actual, label)); \
} while (0)

int main(void)
{
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_INTEL, 0x206a7), "Sandy Bridge");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_INTEL, 0x306c3), "Haswell");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_INTEL, 0x50657), "Skylake/Cascade Lake/Cooper Lake");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_INTEL, 0x806f8), "Sapphire Rapids");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_INTEL, 0xc06f2), "Emerald Rapids");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_INTEL, 0xb0671), "Raptor Lake");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_INTEL, 0x400f10), "Diamond Rapids");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_AMD, 0x800f11), "Zen");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_AMD, 0x870f10), "Zen 2");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_AMD, 0xa20f10), "Zen 3");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_AMD, 0xa60f12), "Zen 4");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_AMD, 0xbd0f7f), "Zen 5");
    EXPECT(cpuinfo_decode_x86(CPUINFO_VENDOR_AMD, 0xbd0f80), "Zen 6");
    assert(!cpuinfo_decode_x86(CPUINFO_VENDOR_AMD, 0xb30f00));
    assert(!cpuinfo_decode_x86(CPUINFO_VENDOR_AMD, 0x806f8));
    assert(!cpuinfo_decode_x86(CPUINFO_VENDOR_UNKNOWN, 0x306c3));
    assert(!cpuinfo_decode_x86(CPUINFO_VENDOR_INTEL, 0xf06f0));
    EXPECT(cpuinfo_decode_midr(0x410fc0f0), "Cortex-A15");
    EXPECT(cpuinfo_decode_midr(0x412fd0b1), "Cortex-A76");
    EXPECT(cpuinfo_decode_midr(0x410fd0c0), "Neoverse N1");
    EXPECT(cpuinfo_decode_midr(0x610f0231), "Firestorm");
    EXPECT(cpuinfo_decode_midr(0xc00fac30), "Ampere-1");
    assert(!cpuinfo_decode_midr(0x510fd0b1));
    EXPECT(cpuinfo_decode_pvr(0x004e1202), "POWER9");
    EXPECT(cpuinfo_decode_pvr(0x00801200), "POWER10");
    assert(!cpuinfo_decode_pvr(0));
    EXPECT(cpuinfo_decode_loongarch(0x14c010), "LA464");
    EXPECT(cpuinfo_decode_loongarch(0x14d001), "LA664");
    assert(!cpuinfo_decode_loongarch(0x15d001));
    EXPECT(cpuinfo_decode_riscv("sifive,u74"), "SiFive U74");
    EXPECT(cpuinfo_decode_riscv("thead,c910"), "T-Head C910");
    assert(!cpuinfo_decode_riscv("riscv"));
    assert(!cpuinfo_decode_riscv(NULL));
    puts("Microarchitecture fixtures passed");
}
