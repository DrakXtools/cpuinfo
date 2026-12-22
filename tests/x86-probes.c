// SPDX-License-Identifier: LGPL-2.1-or-later
/* Compile the real backend against deterministic, counted register reads. */
#define _GNU_SOURCE
#undef NDEBUG
#include <cpuid.h>
#include <assert.h>
#include <stdint.h>
static unsigned probes, limits;
enum fixture { COUNTED, ZEN, LEGACY, NO_TOPOEXT, MALFORMED,
               VBMI_ONLY, VBMI_WITH_F, NO_VBMI };
static enum fixture mode;
static unsigned extended_reads;

static void mock_cpuid(uint32_t op, unsigned sub, uint32_t *a, uint32_t *b,
                       uint32_t *c, uint32_t *d)
{
    ++probes;
    *a = *b = *c = *d = 0;
    if (mode == COUNTED) {
        *a = probes;
        *b = op;
        *c = sub;
        return;
    }
    switch (op) {
    case 0:
        *a = 7;
        *b = 0x68747541; *d = 0x69746e65; *c = 0x444d4163; /* AuthenticAMD */
        break;
    case 2: assert(!"Intel descriptor leaf on AMD"); break;
    case 1:
        if (mode == VBMI_WITH_F || mode == NO_VBMI)
            *c = (1u << 26) | (1u << 28); /* XSAVE, AVX; no OSXSAVE. */
        break;
    case 7:
        if (sub == 0) {
            if (mode == VBMI_WITH_F || mode == NO_VBMI) *b = 1u << 16;
            if (mode == VBMI_ONLY || mode == VBMI_WITH_F) *c = 1u << 1;
            if (mode == NO_VBMI) *c = 1u << 6; /* VBMI2 is a distinct bit. */
        }
        break;
    case 0x80000000: *a = mode == LEGACY ? 0x80000006 : 0x8000001d; break;
    case 0x80000001: if (mode != NO_TOPOEXT) *c = 1u << 22; break;
    case 0x80000005: *c = 64u << 24; break;
    case 0x8000001d:
        ++extended_reads;
        if (mode == MALFORMED) {
            *a = (1u << 5) | 1;
            *b = *c = UINT32_MAX;
        } else if (sub < 2) {
            *a = sub == 0 ? (1u << 5) | 1 : (2u << 5) | 3;
            *b = (7u << 22) | 63;
            *c = sub == 0 ? 63 : 1023;
        }
        break;
    }
}
#undef __cpuid_count
#define __cpuid_count(op, sub, a, b, c, d) mock_cpuid(op, sub, &(a), &(b), &(c), &(d))
#define __get_cpuid_max(op, sig) (++limits, 7u)
#include "../src/cpuinfo-x86.c"

static unsigned query(cpuinfo_t *cpu, uint32_t op, unsigned sub)
{
    uint32_t a, b, c;
    cpuid_count(cpu, op, sub, &a, &b, &c, NULL);
    assert(b == op && c == sub);
    return a;
}

static void check_amd(enum fixture fixture)
{
    mode = fixture;
    extended_reads = 0;
    cpuinfo_t *cpu = cpuinfo_new();
    assert(cpu && cpuinfo_get_vendor(cpu) == CPUINFO_VENDOR_AMD);
    cpuinfo_list_t list = x86_caches(cpu);
    assert(list);
    const cpuinfo_cache_descriptor_t *d = list->data;
    if (mode == ZEN) {
        assert(extended_reads == 3 && list->next && !list->next->next);
        assert(d->level == 2 && d->size == 512 && d->type == CPUINFO_CACHE_TYPE_UNIFIED);
        assert(list->detail.line_size == 64 && list->detail.ways == 8);
        d = list->next->data;
        assert(d->level == 1 && d->size == 32 && d->type == CPUINFO_CACHE_TYPE_DATA);
    } else {
        assert(extended_reads == (mode == MALFORMED ? 1u : 0u));
        assert(!list->next && d->size == 64 && d->type == CPUINFO_CACHE_TYPE_DATA);
    }
    cpuinfo_list_clear(&list);
    cpuinfo_destroy(cpu);
}

static void check_vbmi(enum fixture fixture, int advertised, const char *reason)
{
    mode = fixture;
    cpuinfo_t *cpu = cpuinfo_new();
    const int id = CPUINFO_FEATURE_X86_AVX512VBMI;
    assert(cpu);
    assert(cpuinfo_has_feature(cpu, id) == advertised);
    assert(!cpuinfo_can_use_feature(cpu, id));
    assert(!strcmp(cpuinfo_feature_reason(cpu, id), reason));
    assert(!strcmp(cpuinfo_string_of_feature(id), "avx512vbmi"));
    cpuinfo_destroy(cpu);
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
    check_amd(ZEN);
    check_amd(LEGACY);
    check_amd(NO_TOPOEXT);
    check_amd(MALFORMED);
    check_vbmi(VBMI_ONLY, 1, "missing_avx512f");
    check_vbmi(VBMI_WITH_F, 1, "missing_osxsave");
    check_vbmi(NO_VBMI, 0, "not_advertised");
}
