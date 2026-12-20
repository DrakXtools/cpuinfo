#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "cpuinfo.h"

int main(void)
{
    assert(!cpuinfo_has_feature(NULL, CPUINFO_FEATURE_SIMD));
    for (int n = 0; n < 100; ++n) {
        cpuinfo_t *cpu = cpuinfo_new();
        assert(cpu);
        const uint32_t word = 0x11223344;
        unsigned char first = *(const unsigned char *)&word;
        assert(cpuinfo_has_feature(cpu, CPUINFO_FEATURE_LITTLE_ENDIAN) == (first == 0x44));
        assert(cpuinfo_has_feature(cpu, CPUINFO_FEATURE_BIG_ENDIAN) == (first == 0x11));
        assert(cpuinfo_has_feature(cpu, CPUINFO_FEATURE_MIDDLE_ENDIAN) == (first == 0x22));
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
