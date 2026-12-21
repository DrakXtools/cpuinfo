// SPDX-License-Identifier: LGPL-2.1-or-later
#ifndef CPUINFO_CLOCK_H
#define CPUINFO_CLOCK_H

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

/* Devicetree CPU clock-frequency is a big-endian u32 or u64 in Hz.
 * The public API uses signed MHz and returns zero for unknown clocks. */
static inline int cpuinfo_dt_clock_mhz(const uint8_t *data, size_t length)
{
    if (length != 4 && length != 8) return 0;
    uint64_t hz = 0;
    for (size_t i = 0; i < length; ++i)
        hz = (hz << 8) | data[i];
    uint64_t mhz = hz / 1000000;
    return mhz <= INT_MAX ? (int)mhz : 0;
}

#endif
