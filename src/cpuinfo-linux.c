// SPDX-License-Identifier: LGPL-2.1-or-later
/* Linux sysfs cache discovery, shared by MIPS, RISC-V and LoongArch. */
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
        close(index);
        if (!ok) continue;
        cpuinfo_cache_descriptor_t desc = {
            cache_type(type), cache_level(level), cache_kib(size)
        };
        if (desc.type == CPUINFO_CACHE_TYPE_UNKNOWN || !desc.level || !desc.size)
            continue;
        if (cpuinfo_list_insert(&list, &desc) < 0) {
            cpuinfo_list_clear(&list);
            break;
        }
    }
    closedir(dir);
    return list;
}

cpuinfo_list_t cpuinfo_linux_caches(void)
{
    return cpuinfo_linux_caches_from("/sys/devices/system/cpu/cpu0/cache");
}
#endif
