/*
 *  cpuinfo-arm.c - Processor identification code, arm specific
 *
 *  cpuinfo (C) 2017 Per Øyvind Karlsen
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public License
 *  as published by the Free Software Foundation; either version 2.1
 *  of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public
 *  License along with this library; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

#include "sysdeps.h"
#include <unistd.h>
#include <ctype.h>
#include <sys/time.h>
#if defined __linux__
#include <sys/utsname.h>
#endif
#include <sys/auxv.h>
#include <unistd.h>
#include "cpuinfo.h"
#include "cpuinfo-private.h"
#include "cpuinfo-uarch.h"
#include "cpuinfo-clock.h"

#define DEBUG 1
#include "debug.h"


#ifdef __arm__
cpuinfo_feature_t cpuinfo_feature_architecture = CPUINFO_FEATURE_ARM,
		  cpuinfo_feature_architecture_max = CPUINFO_FEATURE_ARM_MAX;
#else
cpuinfo_feature_t cpuinfo_feature_architecture = CPUINFO_FEATURE_AARCH64,
		  cpuinfo_feature_architecture_max = CPUINFO_FEATURE_AARCH64_MAX;
#endif

// Arch-dependent data
struct arm_cpuinfo {
  uint32_t features[CPUINFO_FEATURES_SZ_(AARCH64)];
  uint32_t crypto[CPUINFO_FEATURES_SZ_(ARM_CRYPTO)];
};

typedef struct arm_cpuinfo arm_cpuinfo_t;


// Returns a new cpuinfo descriptor
int cpuinfo_arch_new(struct cpuinfo *cip)
{
  arm_cpuinfo_t *p = (arm_cpuinfo_t *)malloc(sizeof(*p));
  if (p == NULL)
	return -1;
  memset(p, 0, sizeof(*p));
  cip->opaque = p;
#ifdef __aarch64__
  /* Linux emulates user-space MIDR_EL1 reads only with HWCAP_CPUID. */
  if (getauxval(AT_HWCAP) & (1UL << 11)) {
    uint64_t midr;
    __asm__ volatile ("mrs %0, midr_el1" : "=r"(midr));
    cip->microarchitecture = cpuinfo_decode_midr((uint32_t)midr);
  }
#else
  /* ARM32 cannot read MIDR directly in user mode. */
  char *midr = read_sys_str("devices/system/cpu/cpu0/regs/identification/midr_el1");
  if (midr) {
    cip->microarchitecture = cpuinfo_decode_midr(strtoul(midr, NULL, 0));
    free(midr);
  }
#endif
  return 0;

}


// Release the cpuinfo descriptor and all allocated data
void cpuinfo_arch_destroy(struct cpuinfo *cip)
{
  if (cip->opaque)
	free(cip->opaque);
}

int cpuinfo_dump(struct cpuinfo *cip, FILE *out)
{
    return 0;
}

int cpuinfo_arch_get_vendor(struct cpuinfo *cip)
{
    return 0;
}

// Get processor name
char *cpuinfo_arch_get_model(struct cpuinfo *cip)
{
    return read_sys_str("devices/system/cpu/cpu0/of_node/compatible");
}

// Get processor frequency in MHz
int cpuinfo_arch_get_frequency(struct cpuinfo *cip)
{
    FILE *stream = fopen("/sys/bus/cpu/devices/cpu0/of_node/clock-frequency", "rb");
    if (!stream) return 0;
    /* Read one extra byte to reject oversized properties. */
    uint8_t data[9];
    size_t length = fread(data, 1, sizeof(data), stream);
    int mhz = ferror(stream) ? 0 : cpuinfo_dt_clock_mhz(data, length);
    fclose(stream);
    return mhz;
}

int cpuinfo_arch_get_socket(struct cpuinfo *cip)
{
    return -1;
}

// Get number of cores per CPU package
int cpuinfo_arch_get_cores(struct cpuinfo *cip)
{
    return cpuinfo_linux_topology(1);
}

// Get number of threads per CPU core
int cpuinfo_arch_get_threads(struct cpuinfo *cip)
{
    return cpuinfo_linux_topology(0);
}

cpuinfo_list_t cpuinfo_arch_get_caches(struct cpuinfo *cip)
{
#ifdef __linux__
    return cpuinfo_linux_caches();
#else
    return NULL;
#endif
}

// Returns features table
uint32_t *cpuinfo_arch_feature_table(struct cpuinfo *cip, int feature)
{
  switch (feature & CPUINFO_FEATURE_ARCH) {
  case CPUINFO_FEATURE_COMMON:
	return cip->features;
  case CPUINFO_FEATURE_ARM:
  case CPUINFO_FEATURE_AARCH64:
    return ((arm_cpuinfo_t *)cip->opaque)->features;
  case CPUINFO_FEATURE_ARM_CRYPTO:
    return ((arm_cpuinfo_t *)cip->opaque)->crypto;
  }
  return NULL;
}

/* These contiguous ranges follow Linux AT_HWCAP bit order. */
static void set_hwcap_range(cpuinfo_t *cip, int first, unsigned long bits)
{
    while (bits) {
#ifdef CPUINFO_HAVE_STDBIT
        unsigned offset = stdc_trailing_zeros(bits);
#else
        unsigned offset = 0;
        for (unsigned long value = bits; !(value & 1UL); value >>= 1)
            ++offset;
#endif
        cpuinfo_feature_set_bit(cip, first + offset);
        bits &= bits - 1;
    }
}

int cpuinfo_arch_has_feature(struct cpuinfo *cip, unsigned long feature)
{
    if (!cpuinfo_feature_get_bit(cip, cpuinfo_feature_architecture)) {
        unsigned long caps = getauxval(AT_HWCAP);
        unsigned long caps2 = getauxval(AT_HWCAP2);
        cpuinfo_feature_set_bit(cip, cpuinfo_feature_architecture);
        cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_ARM_CRYPTO_BEGIN);
#ifdef __arm__
        set_hwcap_range(cip, CPUINFO_FEATURE_ARM_SWP, caps & ((1UL << 22) - 1));
        if ((caps & (3UL << 17)) == (3UL << 17))
            cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_ARM_IDIV);
        unsigned long crypto = caps2;
        int simd = caps & (1UL << 12);
#else
        cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_AARCH64_BEGIN);
        cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_64BIT);
        set_hwcap_range(cip, CPUINFO_FEATURE_AARCH64_FP, caps & ((1UL << 16) - 1));
        if (caps & (1UL << 22)) cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_AARCH64_SVE);
        if (caps2 & (1UL << 1)) cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_AARCH64_SVE2);
        if (caps2 & (1UL << 23)) cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_AARCH64_SME);
        unsigned long crypto = caps >> 3;
        int simd = caps & (1UL << 1);
#endif
        set_hwcap_range(cip, CPUINFO_FEATURE_ARM_CRYPTO_AES, crypto & ((1UL << 5) - 1));
        if (crypto & 15) cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_CRYPTO);
        if (simd) {
            cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_SIMD);
            cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_POPCOUNT);
        }
    }
    return cpuinfo_feature_get_bit(cip, feature);
}
