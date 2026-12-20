// SPDX-License-Identifier: LGPL-2.1-or-later
#undef NDEBUG
#include "sysdeps.h"
#include "cpuinfo.h"
#include "cpuinfo-private.h"
#include <limits.h>

static const cpuinfo_cache_descriptor_t expected[] = {
    { CPUINFO_CACHE_TYPE_CODE, 1, 32 },
    { CPUINFO_CACHE_TYPE_DATA, 1, 64 },
    { CPUINFO_CACHE_TYPE_UNIFIED, 2, 2048 },
    { CPUINFO_CACHE_TYPE_UNIFIED, 3, 8192 },
    { CPUINFO_CACHE_TYPE_UNIFIED, 4, INT_MAX }
};
#define COUNT (sizeof(expected) / sizeof(expected[0]))

static void check_desc(const cpuinfo_cache_descriptor_t *d, bool seen[])
{
    for (size_t i = 0; i < COUNT; ++i) {
        if (d->type == expected[i].type && d->level == expected[i].level &&
            d->size == expected[i].size) {
            assert(!seen[i]);
            seen[i] = true;
            return;
        }
    }
    assert(!"unexpected cache descriptor");
}

static void check_list(const char *path, bool empty)
{
    cpuinfo_list_t list = cpuinfo_linux_caches_from(path);
    bool seen[COUNT] = { false };
    for (cpuinfo_list_t p = list; p; p = p->next) check_desc(p->data, seen);
    for (size_t i = 0; i < COUNT; ++i) assert(seen[i] == !empty);
    cpuinfo_list_clear(&list);
    assert(!list);
}

#ifndef CACHE_PARSER_ONLY
static void check_public(bool empty)
{
    cpuinfo_t *cpu = cpuinfo_new();
    assert(cpu);
    const cpuinfo_cache_t *c = cpuinfo_get_caches(cpu);
    assert(c && c == cpuinfo_get_caches(cpu));
    assert(c->count == (empty ? 0 : (int)COUNT));
    if (empty) assert(!c->descriptors);
    else for (size_t i = 0; i < COUNT; ++i) {
        assert(c->descriptors[i].type == expected[i].type);
        assert(c->descriptors[i].level == expected[i].level);
        assert(c->descriptors[i].size == expected[i].size);
    }
    cpuinfo_destroy(cpu);
}
#endif

int main(int argc, char **argv)
{
    assert(argc == 3);
    assert(!strcmp(argv[2], "empty") || !strcmp(argv[2], "valid"));
    bool empty = !strcmp(argv[2], "empty");
#ifndef CACHE_PARSER_ONLY
    if (!strcmp(argv[1], "--public")) check_public(empty);
    else
#endif
        check_list(argv[1], empty);
    return 0;
}
