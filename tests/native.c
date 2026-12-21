#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "cpuinfo.h"
#include "cpuinfo-clock.h"

static void check_dt_clock(void)
{
    const uint8_t clock_2400[] = { 0x8f, 0x0d, 0x18, 0x00 };
    const uint8_t clock_5000[] = { 0, 0, 0, 1, 0x2a, 0x05, 0xf2, 0 };
    const uint8_t ones[] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    const uint8_t malformed[9] = { 0x8f, 0x0d, 0x18, 0 };
    assert(cpuinfo_dt_clock_mhz(clock_2400, sizeof(clock_2400)) == 2400);
    assert(cpuinfo_dt_clock_mhz(clock_5000, sizeof(clock_5000)) == 5000);
    assert(cpuinfo_dt_clock_mhz(ones, 4) == 4294);
    assert(cpuinfo_dt_clock_mhz(ones, 8) == 0);
    for (size_t n = 0; n <= sizeof(malformed); ++n)
        if (n != 4 && n != 8) assert(cpuinfo_dt_clock_mhz(malformed, n) == 0);
}

int main(void)
{
    check_dt_clock();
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
        const cpuinfo_cache_t *caches = cpuinfo_get_caches(cpu);
        assert(caches);
        assert(!cpuinfo_get_cache_detail(cpu, -1));
        assert(!cpuinfo_get_cache_detail(cpu, caches->count));
        for (int i = 0; i < caches->count; ++i) {
            const cpuinfo_cache_detail_t *d = cpuinfo_get_cache_detail(cpu, i);
            assert(d && d == cpuinfo_get_cache_detail(cpu, i));
            assert(d->descriptor.size == caches->descriptors[i].size);
            assert(d->descriptor.level == caches->descriptors[i].level);
            assert(d->descriptor.type == caches->descriptors[i].type);
        }
        assert(cpuinfo_get_cores(cpu) > 0 && cpuinfo_get_threads(cpu) > 0);
        assert(!cpuinfo_has_feature(cpu, -1));
        assert(!cpuinfo_has_feature(cpu, 0x10001));
        assert(!cpuinfo_has_feature(cpu, cpuinfo_feature_architecture | 255));
        assert(!cpuinfo_can_use_feature(cpu, CPUINFO_FEATURE_X86_AMX_TILE));
        if (n == 0) {
            for (int id = 0; id <= 0xffff; ++id) {
                assert(cpuinfo_string_of_feature(id));
                assert(cpuinfo_string_of_feature_detail(id));
                assert(cpuinfo_can_use_feature(cpu, id) == (cpuinfo_feature_reason(cpu, id) == NULL));
                if (cpuinfo_can_use_feature(cpu, id)) assert(cpuinfo_has_feature(cpu, id));
            }
        }
        cpuinfo_destroy(cpu);
    }
    return 0;
}
