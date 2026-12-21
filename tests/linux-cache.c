// SPDX-License-Identifier: LGPL-2.1-or-later
#undef NDEBUG
#include "sysdeps.h"
#include "cpuinfo.h"
#include "cpuinfo-private.h"
#include <limits.h>

#ifdef CACHE_TEST_EINTR
/* Linker wrapping deterministically interrupts actual parser calls. No
 * signal timing, emulator or global production hook is needed. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

static bool interrupted_dir, interrupted_index, interrupted_attr;
static bool interrupted_read, interrupted_next;

DIR *__real_opendir(const char *path);
DIR *__wrap_opendir(const char *path)
{
    if (!interrupted_dir) {
        interrupted_dir = true;
        errno = EINTR;
        return NULL;
    }
    return __real_opendir(path);
}

int __real_openat(int dir, const char *name, int flags, ...);
int __wrap_openat(int dir, const char *name, int flags, ...)
{
    assert(!(flags & O_CREAT));
    bool *interrupted = (flags & O_DIRECTORY) ? &interrupted_index : &interrupted_attr;
    if (!*interrupted) {
        *interrupted = true;
        errno = EINTR;
        return -1;
    }
    return __real_openat(dir, name, flags);
}

ssize_t __real_read(int fd, void *buf, size_t size);
ssize_t __wrap_read(int fd, void *buf, size_t size)
{
    if (!interrupted_read) {
        interrupted_read = true;
        errno = EINTR;
        return -1;
    }
    return __real_read(fd, buf, size);
}

struct dirent *__real_readdir(DIR *dir);
struct dirent *__wrap_readdir(DIR *dir)
{
    if (!interrupted_next) {
        interrupted_next = true;
        errno = EINTR;
        return NULL;
    }
    return __real_readdir(dir);
}
#endif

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
    for (cpuinfo_list_t p = list; p; p = p->next) {
        check_desc(p->data, seen);
        const cpuinfo_cache_descriptor_t *d = p->data;
        if (d->level == 4) {
            assert(!p->detail.line_size && !p->detail.ways && !p->detail.shared_cpu_list);
        } else {
            assert(p->detail.line_size == 64);
            assert(p->detail.ways == (d->level == 2 ? 16 : 8));
            assert(p->detail.shared_cpu_list);
            assert(!strcmp(p->detail.shared_cpu_list,
                           d->type == CPUINFO_CACHE_TYPE_CODE ? "0" : "0-1,8"));
        }
    }
    for (size_t i = 0; i < COUNT; ++i) assert(seen[i] == !empty);
    cpuinfo_list_clear(&list);
    assert(!list);
}

#ifndef CACHE_PARSER_ONLY
static void check_public(bool empty)
{
    cpuinfo_t *cpu = cpuinfo_new();
    assert(cpu);
#if defined(__arm__) || defined(__aarch64__)
    assert(cpuinfo_get_frequency(cpu) == 2400);
#elif defined(__mips__)
    assert(cpuinfo_get_frequency(cpu) == 900);
#endif
    const cpuinfo_cache_t *c = cpuinfo_get_caches(cpu);
    assert(c && c == cpuinfo_get_caches(cpu));
    assert(c->count == (empty ? 0 : (int)COUNT));
    if (empty) assert(!c->descriptors);
    else for (size_t i = 0; i < COUNT; ++i) {
        assert(c->descriptors[i].type == expected[i].type);
        assert(c->descriptors[i].level == expected[i].level);
        assert(c->descriptors[i].size == expected[i].size);
        const cpuinfo_cache_detail_t *d = cpuinfo_get_cache_detail(cpu, (int)i);
        assert(d && d->line_size == (i == 4 ? 0 : 64));
        assert(d->ways == (i == 4 ? 0 : i == 2 ? 16 : 8));
        if (i == 4) assert(!d->shared_cpu_list);
        else assert(d->shared_cpu_list && !strcmp(d->shared_cpu_list, i ? "0-1,8" : "0"));
    }
    cpuinfo_destroy(cpu);
}
#endif

int main(int argc, char **argv)
{
    assert(argc == 3);
    if (!strcmp(argv[2], "hybrid") || !strcmp(argv[2], "incomplete")) {
        assert(cpuinfo_linux_topology_from(argv[1], 0) == 2);
        assert(cpuinfo_linux_topology_from(argv[1], 1) ==
               (!strcmp(argv[2], "hybrid") ? 8 : -1));
        return 0;
    }
    assert(!strcmp(argv[2], "empty") || !strcmp(argv[2], "valid"));
    bool empty = !strcmp(argv[2], "empty");
#ifndef CACHE_PARSER_ONLY
    if (!strcmp(argv[1], "--public")) check_public(empty);
    else
#endif
        check_list(argv[1], empty);
#ifdef CACHE_TEST_EINTR
    assert(!empty && interrupted_dir && interrupted_index && interrupted_attr &&
           interrupted_read && interrupted_next);
#endif
    return 0;
}
