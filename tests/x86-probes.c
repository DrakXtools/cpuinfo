// SPDX-License-Identifier: LGPL-2.1-or-later
/* Compile the real backend against deterministic, counted register reads. */
#define _GNU_SOURCE
#undef NDEBUG
#include <cpuid.h>
#include <assert.h>
#include <stdint.h>
static unsigned probes, limits;
#undef __cpuid_count
#define __cpuid_count(op, sub, a, b, c, d) do { \
    (a) = ++probes; (b) = (op); (c) = (sub); (d) = 0; \
} while (0)
#define __get_cpuid_max(op, sig) (++limits, 7u)
#include "../src/cpuinfo-x86.c"

static unsigned query(cpuinfo_t *cpu, uint32_t op, unsigned sub)
{
    uint32_t a, b, c;
    cpuid_count(cpu, op, sub, &a, &b, &c, NULL);
    assert(b == op && c == sub);
    return a;
}

int main(void)
{
    cpuinfo_t *first = cpuinfo_new(), *second = cpuinfo_new();
    assert(first && second && limits == 2);
    const uint32_t ops[] = {0, 1, 7, 0x80000000, 0x80000001};
    for (size_t i = 0; i < sizeof(ops) / sizeof(*ops); ++i) {
        unsigned tag = query(first, ops[i], 0);
        assert(query(first, ops[i], 0) == tag);
        assert(query(second, ops[i], 0) != tag);
    }
    assert(probes == 10 && limits == 2);
    unsigned tag = query(first, 2, 0);
    assert(query(first, 2, 0) != tag);
    tag = query(first, 7, 1);
    assert(query(first, 7, 1) != tag);
    assert(query(first, 7, 0) != tag);
    tag = query(first, 4, 0);
    assert(query(first, 4, 1) != tag);

    /* Advertised bits alone must not cause an XGETBV or enable dispatch. */
    cpuinfo_feature_set_bit(first, CPUINFO_FEATURE_X86);
    cpuinfo_feature_set_bit(first, CPUINFO_FEATURE_X86_AVX2);
    cpuinfo_feature_set_bit(first, CPUINFO_FEATURE_X86_AVX512BW);
    cpuinfo_feature_set_bit(first, CPUINFO_FEATURE_X86_AMX_TILE);
#define EXPECT(id, reason) do { \
    int feature = CPUINFO_FEATURE_X86_##id; \
    assert(!cpuinfo_can_use_feature(first, feature)); \
    assert(!strcmp(cpuinfo_feature_reason(first, feature), reason)); \
} while (0)
    EXPECT(AVX2, "missing_avx");
    EXPECT(AVX512BW, "missing_avx512f");
    EXPECT(AMX_TILE, "thread_permission_unverified");
    cpuinfo_feature_set_bit(first, CPUINFO_FEATURE_X86_AVX);
    EXPECT(AVX2, "missing_xsave");
    cpuinfo_feature_set_bit(first, CPUINFO_FEATURE_X86_XSAVE);
    EXPECT(AVX2, "missing_osxsave");
    assert(!strcmp(vector_state_reason(0xe6, 0x2), "xcr0_xmm_ymm_disabled"));
    assert(!strcmp(vector_state_reason(0xe6, 0x6), "xcr0_opmask_zmm_disabled"));
    assert(!vector_state_reason(0x6, 0x6));
    assert(!vector_state_reason(0xe6, 0xe6));
    cpuinfo_destroy(first);
    cpuinfo_destroy(second);
}
