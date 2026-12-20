// SPDX-License-Identifier: LGPL-2.1-or-later
/* Linux ELF auxiliary vector backends. Only advertise kernel-exposed ISA bits. */
#include "sysdeps.h"
#include "cpuinfo.h"
#include "cpuinfo-private.h"
#include "cpuinfo-uarch.h"
#include <sys/auxv.h>

#ifdef __riscv
#define ARCH_ID CPUINFO_FEATURE_RISCV
#define ARCH_END CPUINFO_FEATURE_RISCV_MAX
#else
#define ARCH_ID CPUINFO_FEATURE_LOONGARCH
#define ARCH_END CPUINFO_FEATURE_LOONGARCH_MAX
#endif

cpuinfo_feature_t cpuinfo_feature_architecture = ARCH_ID;
cpuinfo_feature_t cpuinfo_feature_architecture_max = ARCH_END;

uint32_t *cpuinfo_arch_feature_table(cpuinfo_t *cpu, int id)
{
    if ((id & CPUINFO_FEATURE_ARCH) == CPUINFO_FEATURE_COMMON) return cpu->features;
    if ((id & CPUINFO_FEATURE_ARCH) == ARCH_ID) return cpu->opaque;
    return NULL;
}

int cpuinfo_arch_new(cpuinfo_t *cpu)
{
    cpu->opaque = calloc(1 + (ARCH_END - ARCH_ID) / 32, sizeof(uint32_t));
    if (!cpu->opaque) return -1;
    cpuinfo_feature_set_bit(cpu, ARCH_ID);
    if (sizeof(void *) == 8) cpuinfo_feature_set_bit(cpu, CPUINFO_FEATURE_64BIT);
    unsigned long caps = getauxval(AT_HWCAP);
#ifdef __riscv
    char *compatible = read_sys_str("devices/system/cpu/cpu0/of_node/compatible");
    cpu->microarchitecture = cpuinfo_decode_riscv(compatible);
    free(compatible);
    /* Linux uses the letter's alphabetical position as its HWCAP index. */
    static const char letters[] = "IMAFDCV";
    for (int i = 0; letters[i]; ++i)
        if (caps & (1UL << (letters[i] - 'A')))
            cpuinfo_feature_set_bit(cpu, CPUINFO_FEATURE_RISCV_I + i);
    if (caps & (1UL << ('V' - 'A'))) cpuinfo_feature_set_bit(cpu, CPUINFO_FEATURE_SIMD);
#else
    /* Linux HWCAP_LOONGARCH_CPUCFG permits reading the processor ID. */
    if (caps & 1UL) {
        unsigned long prid;
        __asm__ volatile ("cpucfg %0, $zero" : "=r"(prid));
        cpu->microarchitecture = cpuinfo_decode_loongarch((uint32_t)prid);
    }
    if (caps & (1UL << 4)) cpuinfo_feature_set_bit(cpu, CPUINFO_FEATURE_LOONGARCH_LSX);
    if (caps & (1UL << 5)) cpuinfo_feature_set_bit(cpu, CPUINFO_FEATURE_LOONGARCH_LASX);
    if (caps & (3UL << 4)) cpuinfo_feature_set_bit(cpu, CPUINFO_FEATURE_SIMD);
#endif
    return 0;
}

void cpuinfo_arch_destroy(cpuinfo_t *cpu) { free(cpu->opaque); }
int cpuinfo_arch_has_feature(cpuinfo_t *cpu, unsigned long id)
{
    return cpuinfo_feature_get_bit(cpu, id);
}
int cpuinfo_dump(cpuinfo_t *cpu, FILE *out)
{
    fprintf(out, "AT_HWCAP: %lx\n", getauxval(AT_HWCAP));
    return 0;
}
int cpuinfo_arch_get_vendor(cpuinfo_t *cpu) { return CPUINFO_VENDOR_UNKNOWN; }
char *cpuinfo_arch_get_model(cpuinfo_t *cpu)
{
    return read_sys_str("devices/system/cpu/cpu0/of_node/compatible");
}
int cpuinfo_arch_get_frequency(cpuinfo_t *cpu)
{
    return read_sys_int_str("devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq") / 1000;
}
int cpuinfo_arch_get_socket(cpuinfo_t *cpu) { return -1; }
int cpuinfo_arch_get_cores(cpuinfo_t *cpu) { return cpuinfo_linux_topology(1); }
int cpuinfo_arch_get_threads(cpuinfo_t *cpu) { return cpuinfo_linux_topology(0); }
cpuinfo_list_t cpuinfo_arch_get_caches(cpuinfo_t *cpu)
{
    (void)cpu;
    return cpuinfo_linux_caches();
}
