// SPDX-License-Identifier: LGPL-2.1-or-later
#undef NDEBUG
#include <assert.h>
#include <string.h>
#include "cpuinfo.h"

int main(int argc, char **argv)
{
    assert(argc == 2);
    cpuinfo_t *cpu = cpuinfo_new();
    assert(cpu);
    if (!strcmp(argv[1], "gdium")) {
        assert(cpuinfo_get_vendor(cpu) == CPUINFO_VENDOR_LOONGSON);
        assert(!strcmp(cpuinfo_get_microarchitecture(cpu), "Loongson 2F"));
        assert(!strcmp(cpuinfo_get_isa_level(cpu), "mips3"));
        assert(cpuinfo_has_feature(cpu, CPUINFO_FEATURE_64BIT));
        assert(cpuinfo_has_feature(cpu, CPUINFO_FEATURE_MIPS_FPU));
        assert(!cpuinfo_has_feature(cpu, CPUINFO_FEATURE_MIPS_R6));
        assert(cpuinfo_get_frequency(cpu) == 900);
        const cpuinfo_cache_t *c = cpuinfo_get_caches(cpu);
        assert(c && c->count == 3 && c == cpuinfo_get_caches(cpu));
        assert(c->descriptors[0].type == CPUINFO_CACHE_TYPE_CODE);
        assert(c->descriptors[1].type == CPUINFO_CACHE_TYPE_DATA);
        assert(c->descriptors[2].type == CPUINFO_CACHE_TYPE_UNIFIED);
        assert(c->descriptors[2].level == 2 && c->descriptors[2].size == 512);
    } else if (!strcmp(argv[1], "24kc")) {
        assert(cpuinfo_get_vendor(cpu) == CPUINFO_VENDOR_MIPS);
        assert(!strcmp(cpuinfo_get_microarchitecture(cpu), "24Kc"));
        assert(!strcmp(cpuinfo_get_isa_level(cpu), "mips32r2"));
        assert(!cpuinfo_has_feature(cpu, CPUINFO_FEATURE_MIPS_FPU));
        assert(cpuinfo_get_cores(cpu) == 2 && cpuinfo_get_threads(cpu) == 2);
        const cpuinfo_cache_t *c = cpuinfo_get_caches(cpu);
        assert(c->count == 2 && c->descriptors[1].size == 2048);
    } else {
        assert(!strcmp(argv[1], "unknown"));
        assert(cpuinfo_get_vendor(cpu) == CPUINFO_VENDOR_UNKNOWN);
        assert(!cpuinfo_get_microarchitecture(cpu));
        assert(!cpuinfo_get_isa_level(cpu));
        assert(!cpuinfo_has_feature(cpu, CPUINFO_FEATURE_MIPS_FPU));
        assert(!strcmp(cpuinfo_get_model(cpu), "<unknown>"));
        assert(!cpuinfo_get_caches(cpu)->count);
    }
    cpuinfo_destroy(cpu);
    return 0;
}
