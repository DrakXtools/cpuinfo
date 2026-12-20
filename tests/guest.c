// SPDX-License-Identifier: LGPL-2.1-or-later
#undef NDEBUG
#include <assert.h>
#include <string.h>
#include <sys/auxv.h>
#include "cpuinfo.h"

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    assert(!strcmp(cpuinfo_get_architecture(), argv[1]));
    cpuinfo_t *cpu = cpuinfo_new();
    assert(cpu);
    const char *name = cpuinfo_get_microarchitecture(cpu);
    unsigned long caps = getauxval(AT_HWCAP);
    printf("%s HWCAP=%lx microarchitecture=%s\n", argv[1], caps, name ? name : "unknown");
    if (argc == 3) assert(name && !strcmp(name, argv[2]));
#define CHECK(id, bit) assert(cpuinfo_has_feature(cpu, CPUINFO_FEATURE_##id) == !!(caps & (1UL << (bit))))
#if defined(__aarch64__)
    CHECK(AARCH64_ASIMD, 1);
    CHECK(AARCH64_SVE, 22);
#elif defined(__arm__)
    CHECK(ARM_NEON, 12);
    CHECK(ARM_VFP, 6);
#elif defined(__powerpc__)
    CHECK(PPC_VSX, 7);
    CHECK(PPC_VMX, 28);
#elif defined(__riscv)
    CHECK(RISCV_I, 'I' - 'A');
    CHECK(RISCV_V, 'V' - 'A');
    assert(cpuinfo_has_feature(cpu, CPUINFO_FEATURE_RISCV_I));
#elif defined(__loongarch__)
    CHECK(LOONGARCH_LSX, 4);
    CHECK(LOONGARCH_LASX, 5);
#elif defined(__mips__)
    CHECK(MIPS_R6, 0);
    CHECK(MIPS_MSA, 1);
    CHECK(MIPS_CRC32, 2);
    CHECK(MIPS_MIPS16, 3);
    CHECK(MIPS_MDMX, 4);
    CHECK(MIPS_MIPS3D, 5);
    CHECK(MIPS_SMARTMIPS, 6);
    CHECK(MIPS_DSP, 7);
    CHECK(MIPS_DSP2, 8);
    CHECK(MIPS_DSP3, 9);
    CHECK(MIPS_MIPS16E2, 10);
    CHECK(MIPS_LOONGSON_MMI, 11);
    CHECK(MIPS_LOONGSON_EXT, 12);
    CHECK(MIPS_LOONGSON_EXT2, 13);
    CHECK(MIPS_LOONGSON_CPUCFG, 14);
#elif defined(__i386__) || defined(__x86_64__)
    assert(cpuinfo_has_feature(cpu, CPUINFO_FEATURE_X86_CPUID));
#else
#error No guest assertions for this target
#endif
    cpuinfo_destroy(cpu);
    return 0;
}
