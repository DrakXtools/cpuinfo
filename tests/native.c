#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "cpuinfo.h"

int main(void)
{
    assert(!cpuinfo_has_feature(NULL, CPUINFO_FEATURE_SIMD));
    for (int n = 0; n < 100; ++n) {
        cpuinfo_t *cpu = cpuinfo_new();
        assert(cpu);
        assert(cpuinfo_get_model(cpu));
        assert(cpuinfo_get_caches(cpu));
        assert(cpuinfo_get_cores(cpu) > 0 && cpuinfo_get_threads(cpu) > 0);
        assert(!cpuinfo_has_feature(cpu, -1));
        assert(!cpuinfo_has_feature(cpu, 0x10001));
        assert(!cpuinfo_has_feature(cpu, cpuinfo_feature_architecture | 255));
        assert(!cpuinfo_can_use_feature(cpu, CPUINFO_FEATURE_X86_AMX_TILE));
        if (n == 0) {
            for (int id = 0; id <= 0xffff; ++id) {
                assert(cpuinfo_string_of_feature(id));
                assert(cpuinfo_string_of_feature_detail(id));
                if (cpuinfo_can_use_feature(cpu, id)) assert(cpuinfo_has_feature(cpu, id));
            }
        }
        cpuinfo_destroy(cpu);
    }
    return 0;
}
