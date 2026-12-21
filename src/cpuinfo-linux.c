// SPDX-License-Identifier: LGPL-2.1-or-later
/* Linux sysfs cache discovery, shared by ARM, MIPS, RISC-V and LoongArch. */
#include "sysdeps.h"
#include "cpuinfo.h"
#include "cpuinfo-private.h"

#ifdef __linux__
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <unistd.h>

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

/* Signals can interrupt directory or attribute opens, including in a
 * Python worker. Retry only EINTR; missing entries must still be skipped. */
static int cache_openat(int dir, const char *name, int flags)
{
    int fd;
    do { fd = openat(dir, name, flags); } while (fd < 0 && errno == EINTR);
    return fd;
}

/* Read relative to the opened index, not an absolute path. This also keeps
 * missing attributes in a qemu-user -L fixture from falling back to host sysfs. */
static int cache_attr(int index, const char *name, char *buf, size_t len)
{
    int fd = cache_openat(index, name, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    size_t used = 0;
    while (used < len) {
        ssize_t n = read(fd, buf + used, len - used);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) { close(fd); return -1; }
        if (!n) break;
        used += (size_t)n;
    }
    close(fd);
    if (!used || used == len || memchr(buf, '\0', used)) return -1;
    if (buf[used - 1] == '\n') --used;
    buf[used] = '\0';
    return 0;
}

/* Accumulate within the public int range. Do not depend on strtoul's
 * word size or errno/TLS for parsing untrusted, overflowing attributes. */
static unsigned long cache_number(const char *s, const char **end)
{
    unsigned long value = 0;
    bool overflow = false;
    while (*s >= '0' && *s <= '9') {
        unsigned long digit = (unsigned long)(*s++ - '0');
        if (value > ((unsigned long)INT_MAX - digit) / 10)
            overflow = true;
        else if (!overflow)
            value = value * 10 + digit;
    }
    *end = s;
    return overflow ? 0 : value;
}

static int cache_level(const char *s)
{
    const char *end;
    unsigned long n = cache_number(s, &end);
    return !*end && n <= INT_MAX ? (int)n : 0;
}

static int cache_kib(const char *s)
{
    const char *end;
    unsigned long n = cache_number(s, &end);
    if (!n || (*end != 'K' && *end != 'M') || end[1]) return 0;
    unsigned long scale = *end == 'M' ? 1024UL : 1UL;
    return n <= INT_MAX / scale ? (int)(n * scale) : 0;
}

static int cache_type(const char *s)
{
    if (!strcmp(s, "Instruction")) return CPUINFO_CACHE_TYPE_CODE;
    if (!strcmp(s, "Data")) return CPUINFO_CACHE_TYPE_DATA;
    if (!strcmp(s, "Unified")) return CPUINFO_CACHE_TYPE_UNIFIED;
    return CPUINFO_CACHE_TYPE_UNKNOWN;
}

/* Keep malformed ranges from causing unbounded allocations or scans.
 * CPU identifiers can be sparse and need not fit in a fixed cpu_set_t. */
#define CPU_LIMIT (1U << 20)
struct cpu_ranges {
    const char *next;
    unsigned lo, hi;
};

static int next_range(struct cpu_ranges *r)
{
    const char *s = r->next, *end;
    if (!s) return 0;
    unsigned n = 0;
    for (int part = 0; part < 2; ++part) {
        if (*s < '0' || *s > '9') return -1;
        n = 0;
        for (end = s; *end >= '0' && *end <= '9'; ++end) {
            n = n * 10 + (unsigned)(*end - '0');
            if (n >= CPU_LIMIT) return -1;
        }
        if (!part) {
            if (n < r->hi) return -1;
            r->lo = n;
            if (*end == '-') { s = end + 1; continue; }
        }
        break;
    }
    if (n < r->lo || (*end && *end != ',')) return -1;
    r->hi = n + 1; /* exclusive */
    r->next = *end ? end + 1 : NULL;
    return 1;
}

static int member_count(const char *text, int required)
{
    struct cpu_ranges r = { .next = text };
    int rc, count = 0;
    bool found = required < 0;
    while ((rc = next_range(&r)) > 0) {
        if ((unsigned)required >= r.lo && (unsigned)required < r.hi) found = true;
        count += (int)(r.hi - r.lo);
    }
    return rc < 0 || !found ? -1 : count;
}

static int topology_attr(int root, unsigned id, bool package, char *buf, size_t len)
{
    char name[64];
    snprintf(name, sizeof(name), "cpu%u/topology", id);
    int dir = cache_openat(root, name, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dir < 0) return -1;
    const char *current = package ? "package_cpus_list" : "core_cpus_list";
    const char *legacy = package ? "core_siblings_list" : "thread_siblings_list";
    int rc = cache_attr(dir, current, buf, len);
    if (rc < 0) rc = cache_attr(dir, legacy, buf, len);
    close(dir);
    return rc;
}

/* Use a complete partition into sibling groups. A mixture of SMT and
 * single-threaded cores makes dividing by CPU0's thread count incorrect. */
static int topology_count(int root, int cores)
{
    char buf[8192];
    if (topology_attr(root, 0, cores != 0, buf, sizeof(buf)) < 0) return -1;
    if (!cores) return member_count(buf, 0);
    struct cpu_ranges r = { .next = buf };
    int rc;
    while ((rc = next_range(&r)) > 0) {}
    if (rc < 0 || !r.hi) return -1;
    unsigned end = r.hi;
    unsigned char *pending = calloc(end, 1);
    if (!pending) return -1;
    r = (struct cpu_ranges){ .next = buf };
    while (next_range(&r) > 0) memset(pending + r.lo, 1, r.hi - r.lo);
    int count = 0;
    if (!pending[0]) goto incomplete;
    for (unsigned id = 0; id < end; ++id) {
        if (!pending[id]) continue;
        if (topology_attr(root, id, false, buf, sizeof(buf)) < 0) goto incomplete;
        r = (struct cpu_ranges){ .next = buf };
        while ((rc = next_range(&r)) > 0) {
            if (r.hi > end) goto incomplete;
            for (unsigned j = r.lo; j < r.hi; ++j) {
                if (!pending[j]) goto incomplete;
                pending[j] = 0;
            }
        }
        if (rc < 0 || pending[id]) goto incomplete;
        count++;
    }
    free(pending);
    return count;
incomplete:
    free(pending);
    return -1;
}

int cpuinfo_linux_topology_from(const char *root, int cores)
{
    int fd = cache_openat(AT_FDCWD, root, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return -1;
    int count = topology_count(fd, cores);
    close(fd);
    return count;
}

int cpuinfo_linux_topology(int cores)
{
    int count = cpuinfo_linux_topology_from("/sys/devices/system/cpu", cores);
#if defined(__i386__) || defined(__x86_64__)
    /* Some VMs omit sysfs but export a kernel package count. CPUID.4 can
     * describe a larger addressable capacity than the virtual topology. */
    if (cores && count < 1) {
        FILE *file = fopen("/proc/cpuinfo", "r");
        if (file) {
            char line[256];
            while (fgets(line, sizeof(line), file) && line[0] != '\n') {
                if (strncmp(line, "cpu cores", 9)) continue;
                char *value = strchr(line, ':');
                if (value) {
                    value++;
                    while (*value == ' ' || *value == '\t') value++;
                    value[strcspn(value, "\n")] = 0;
                    count = cache_level(value);
                }
                break;
            }
            fclose(file);
        }
    }
#endif
    return count;
}

/* The public cache API describes one CPU's hierarchy, not system-wide totals.
 * Enumerate actual index directories; numbering need not be contiguous. */
cpuinfo_list_t cpuinfo_linux_caches_from(const char *path)
{
    cpuinfo_list_t list = NULL;
    DIR *dir;
    do { dir = opendir(path); } while (!dir && errno == EINTR);
    if (!dir) return NULL;
    for (;;) {
        struct dirent *entry;
        do {
            errno = 0;
            entry = readdir(dir);
        } while (!entry && errno == EINTR);
        if (!entry) {
            if (errno) cpuinfo_list_clear(&list);
            break;
        }
        const char *name = entry->d_name;
        if (strncmp(name, "index", 5) || !name[5] ||
            name[5 + strspn(name + 5, "0123456789")]) continue;
        int index = cache_openat(dirfd(dir), name, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (index < 0) continue;
        char level[64], type[64], size[64];
        int ok = cache_attr(index, "level", level, sizeof(level)) == 0 &&
                 cache_attr(index, "type", type, sizeof(type)) == 0 &&
                 cache_attr(index, "size", size, sizeof(size)) == 0;
        if (!ok) { close(index); continue; }
        cpuinfo_cache_descriptor_t desc = {
            cache_type(type), cache_level(level), cache_kib(size)
        };
        if (desc.type == CPUINFO_CACHE_TYPE_UNKNOWN || !desc.level || !desc.size) {
            close(index);
            continue;
        }
        if (cpuinfo_list_insert(&list, &desc) < 0) {
            close(index);
            cpuinfo_list_clear(&list);
            break;
        }
        char attr[8192];
        if (!cache_attr(index, "coherency_line_size", attr, sizeof(attr)))
            list->detail.line_size = cache_level(attr);
        if (!cache_attr(index, "ways_of_associativity", attr, sizeof(attr)))
            list->detail.ways = cache_level(attr);
        if (!cache_attr(index, "shared_cpu_list", attr, sizeof(attr)) &&
            member_count(attr, -1) > 0)
            list->detail.shared_cpu_list = strdup(attr);
        close(index);
    }
    closedir(dir);
    return list;
}

cpuinfo_list_t cpuinfo_linux_caches(void)
{
    return cpuinfo_linux_caches_from("/sys/devices/system/cpu/cpu0/cache");
}

/* CPUID provides geometry but not the logical IDs of sharing CPUs.
 * Only supplement unambiguous matches to the sampled CPU's hierarchy. */
void cpuinfo_linux_match_caches(cpuinfo_list_t caches, int id)
{
    char path[96];
    snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cache", id);
    cpuinfo_list_t linux_list = cpuinfo_linux_caches_from(path);
    for (cpuinfo_list_t p = caches; p; p = p->next) {
        const cpuinfo_cache_descriptor_t *a = p->data;
        cpuinfo_list_t match = NULL;
        for (cpuinfo_list_t q = linux_list; q; q = q->next) {
            const cpuinfo_cache_descriptor_t *b = q->data;
            if (a->type != b->type || a->level != b->level || a->size != b->size) continue;
            if (match) { match = NULL; break; }
            match = q;
        }
        if (!match) continue;
        cpuinfo_cache_detail_t *d = &p->detail, *s = &match->detail;
        if (s->line_size && d->line_size && s->line_size != d->line_size) continue;
        if (s->ways && d->ways && s->ways != d->ways) continue;
        if (!d->line_size) d->line_size = s->line_size;
        if (!d->ways) d->ways = s->ways;
        if (s->shared_cpu_list && member_count(s->shared_cpu_list, id) > 0) {
            d->shared_cpu_list = s->shared_cpu_list;
            s->shared_cpu_list = NULL;
        }
    }
    cpuinfo_list_clear(&linux_list);
}
#endif
