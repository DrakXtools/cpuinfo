/*
 *  cpuinfo-mips.c - Processor identification code, mips specific
 *
 *  cpuinfo (C) 2006-2007 Gwenole Beauchesne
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
#include "cpuinfo.h"
#include "cpuinfo-private.h"

#ifdef __linux__
#include <sys/auxv.h>
#include <limits.h>
#endif
#if defined __sgi
#include <invent.h>
#include <sys/sbd.h>
#endif

#define DEBUG 1
#include "debug.h"

cpuinfo_feature_t cpuinfo_feature_architecture = CPUINFO_FEATURE_MIPS,
		  cpuinfo_feature_architecture_max = CPUINFO_FEATURE_MIPS_MAX;

// CPU caches specifications
#define DEFINE_CACHE_DESCRIPTOR(NAME, TYPE, LEVEL, SIZE) \
static const cpuinfo_cache_descriptor_t NAME = { CPUINFO_CACHE_TYPE_##TYPE, LEVEL, SIZE }
DEFINE_CACHE_DESCRIPTOR(L1I_8KB,	CODE,		1,	    8);
DEFINE_CACHE_DESCRIPTOR(L1I_16KB,	CODE,		1,	   16);
DEFINE_CACHE_DESCRIPTOR(L1I_32KB,	CODE,		1,	   32);
DEFINE_CACHE_DESCRIPTOR(L1D_8KB,	DATA,		1,	    8);
DEFINE_CACHE_DESCRIPTOR(L1D_16KB,	DATA,		1,	   16);
DEFINE_CACHE_DESCRIPTOR(L1D_32KB,	DATA,		1,	   32);
DEFINE_CACHE_DESCRIPTOR(L2_512KB,	UNIFIED,	2,	  512);
#undef DEFINE_CACHE_DESCRIPTOR

// CPU specs table
#define N_CACHE_DESCRIPTORS 3
struct mips_spec_entry {
  uint32_t prid_mask;
  uint32_t prid_value;
  int vendor;
  char *model;
  const cpuinfo_cache_descriptor_t *caches[N_CACHE_DESCRIPTORS];
};

typedef struct mips_spec_entry mips_spec_t;

static const mips_spec_t mips_specs[] = {
  { /* MIPS R16000 */
	0xfff0, 0x0f30,
	CPUINFO_VENDOR_MIPS, "R16000",
	{ &L1I_32KB, &L1D_32KB }
  },
  { /* MIPS R14000 */
	0xff00, 0x0f00,
	CPUINFO_VENDOR_MIPS, "R14000",
	{ &L1I_32KB, &L1D_32KB }
  },
  { /* MIPS R12000 */
	/* <http://sc.tamu.edu/help/power/powerlearn/reference/R12000_developer.ps> */
	0xff00, 0x0e00,
	CPUINFO_VENDOR_MIPS, "R12000",
	{ &L1I_32KB, &L1D_32KB }
  },
  { /* MIPS R10000 */
	/* <http://techpubs.sgi.com/library/manuals/2000/007-2490-001/pdf/007-2490-001.pdf> */
	0xff00, 0x0900,
	CPUINFO_VENDOR_MIPS, "R10000",
	{ &L1I_32KB, &L1D_32KB } /* XXX: external L2 cache (512 KB to 16 MB) */
  },
  { /* MIPS R8000 */
	0xff00, 0x1000,
	CPUINFO_VENDOR_MIPS, "R8000",
	{ NULL }
  },
  { /* PMC-SIERRA RM7000 */
	/* <http://www.pmc-sierra.com/products/details/rm7000/> */
	0xff00, 0x2700,
	CPUINFO_VENDOR_PMC, "RM7000",
	{ &L1I_16KB, &L1D_16KB, &L2_512KB } /* XXX: external L3 cache (up to 64 MB) */
  },
  { /* MIPS R6000A */
	0xff00, 0x0600,
	CPUINFO_VENDOR_MIPS, "R6000A",
	{ NULL }
  },
  { /* MIPS R6000 */
	/* <http://www.linux-mips.org/wiki/R6000> */
	0xff00, 0x0300,
	CPUINFO_VENDOR_MIPS, "R6000",
	{ &L1I_16KB, &L1D_16KB, &L2_512KB } /* XXX: L1 I-cache can be increased to 64KB */
  },
  { /* PMC-SIERRA R5271 */
	0xff00, 0x2800,
	CPUINFO_VENDOR_PMC, "RM5271",
	{ NULL }
  },
  { /* MIPS R5000 */
	/* <http://www.mips.com/content/Documentation/MIPSDocumentation/RSeriesDocs/content_html/documents/R5000%20Product%20Information.pdf> */
	0xff00, 0x2300,
	CPUINFO_VENDOR_MIPS, "R5000",
	{ &L1I_32KB, &L1D_32KB } /* XXX: external L2 cache (512 KB to 2 MB) */
  },
  { /* MIPS R4700 */
	0xff00, 0x2100,
	CPUINFO_VENDOR_MIPS, "R4700",
	{ NULL }
  },
  { /* MIPS R4650 */
	0xff00, 0x2200,
	CPUINFO_VENDOR_MIPS, "R4650",
	{ NULL }
  },
  { /* MIPS R4600 */
	0xff00, 0x2000,
	CPUINFO_VENDOR_MIPS, "R4600",
	{ &L1I_16KB, &L1D_16KB }
  },
  { /* MIPS R4400 */
	0xfff0, 0x0440,
	CPUINFO_VENDOR_MIPS, "R4400",
	{ &L1I_16KB, &L1D_16KB } /* XXX: external L2 cache (128 KB to 4 MB) */
  },
  { /* MIPS R4300i */
	/* <http://www.mips.com/content/Documentation/MIPSDocumentation/RSeriesDocs/content_html/documents/R4300i%20Product%20Information.pdf> */
	0xff00, 0x0b00,
	CPUINFO_VENDOR_MIPS, "R4300i",
	{ &L1I_16KB, &L1D_8KB }
  },
  { /* MIPS R4000 */
	/* <http://www.mips.com/Documentation/MIPSDocumentation/RSeriesDocs/content_html/documents/R4000%20Microprocessor%20Users%20Manual.pdf> */
	0xff00, 0x0400,
	CPUINFO_VENDOR_MIPS, "R4000",
	{ &L1I_8KB, &L1D_8KB } /* XXX: up to 32 KB L1 caches, external L2 cache (128 KB to 4 MB) */
  },
  { /* MIPS R3000A */
	0xfff0, 0x0220,
	CPUINFO_VENDOR_MIPS, "R3000A",
	{ NULL }
  },
  { /* MIPS R3000 */
	0xfff0, 0x0210,
	CPUINFO_VENDOR_MIPS, "R3000",
	{ NULL }
  },
  { /* MIPS R2000A */
	0xff00, 0x0200,
	CPUINFO_VENDOR_MIPS, "R2000A",
	{ NULL }
  },
  { /* MIPS R2000A */
	0xfff0, 0x0110,
	CPUINFO_VENDOR_MIPS, "R2000A",
	{ NULL }
  },
  { /* MIPS R2000 */
	0xff00, 0x0100,
	CPUINFO_VENDOR_MIPS, "R2000",
	{ NULL }
  },
  { /* Unknown */
	0x0000, 0x0000,
	CPUINFO_VENDOR_UNKNOWN, NULL,
	{ NULL }
  }
};

// Lookup CPU spec
static const mips_spec_t *lookup_mips_spec(uint32_t prid)
{
  const mips_spec_t *spec = NULL;
  const int n_specs = sizeof(mips_specs) / sizeof(mips_specs[0]);
  for (int i = 0; i < n_specs; i++) {
	if ((prid & mips_specs[i].prid_mask) == mips_specs[i].prid_value) {
	  spec = &mips_specs[i];
	  break;
	}
  }
  assert(spec != NULL);
  return spec;
}

// Arch-dependent data
struct mips_cpuinfo {
  uint32_t prid;
  uint32_t frequency;
  int vendor;
  const char *model;
#ifdef __linux__
  char name[256];
#endif
  cpuinfo_list_t caches;
  uint32_t features[CPUINFO_FEATURES_SZ_(MIPS)];
};

typedef struct mips_cpuinfo mips_cpuinfo_t;

#ifdef __linux__
/* Linux prints only the revision byte of PRId (arch/mips/kernel/proc.c).
   Never pass that byte to the IRIX implementation-ID lookup. */
static const char *mips_core(const char *model)
{
  static const struct { const char *prefix, *core; } ids[] = {
    { "ICT Loongson-2 V0.2", "Loongson 2E" },
    { "ICT Loongson-2 V0.3", "Loongson 2F" },
    { "ICT Loongson-2", "Loongson 2" },
    { "ICT Loongson-3", "Loongson 3" },
    { "Loongson-2K", "Loongson 2K" },
    { "MIPS 24Kc", "24Kc" }, { "MIPS 24Kf", "24Kf" },
    { "MIPS 24KEc", "24KEc" }, { "MIPS 34Kc", "34Kc" },
    { "MIPS 74Kc", "74Kc" }, { "MIPS 1004Kc", "1004Kc" },
    { "MIPS 1074Kc", "1074Kc" }, { "MIPS interAptiv", "interAptiv" },
    { "Cavium Octeon III", "Octeon III" }, { "Cavium Octeon II", "Octeon II" },
    { "Cavium Octeon+", "Octeon+" }, { "Cavium Octeon", "Octeon" }
  };
  for (size_t i = 0; i < sizeof(ids)/sizeof(ids[0]); ++i) {
    size_t n = strlen(ids[i].prefix);
    if (!strncmp(model, ids[i].prefix, n) && (!model[n] || model[n] == ' '))
      return ids[i].core;
  }
  return NULL;
}

static void mips_proc(struct cpuinfo *cpu, FILE *file)
{
  mips_cpuinfo_t *arch = cpu->opaque;
  char line[512];
  bool seen = false, fpu = false;
  /* Prefer a 64-bit ISA when the kernel also lists its 32-bit subset. */
  static const struct { const char *name; bool wide; } levels[] = {
    { "mips1", false }, { "mips2", false }, { "mips32r1", false },
    { "mips32r2", false }, { "mips32r5", false }, { "mips32r6", false },
    { "mips3", true }, { "mips4", true }, { "mips5", true },
    { "mips64r1", true }, { "mips64r2", true }, { "mips64r5", true },
    { "mips64r6", true }
  };
  int level = -1;
  while (fgets(line, sizeof(line), file)) {
    char *colon = strchr(line, ':');
    if (!colon) continue;
    *colon++ = 0;
    char *end = colon - 1;
    while (end > line && (end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
    char *value = colon + strspn(colon, " \t");
    value[strcspn(value, "\r\n")] = 0;
    if (!strcmp(line, "processor")) {
      if (seen) break;
      seen = true;
    } else if (!strcmp(line, "cpu model")) {
      if (!*value || strlen(value) >= sizeof(arch->name)) continue;
      strcpy(arch->name, value);
      arch->model = arch->name;
      if (strstr(value, " FPU V")) fpu = true;
    } else if (!strcmp(line, "isa") || !strcmp(line, "Options implemented")) {
      char *save;
      for (char *p = strtok_r(value, " \t", &save); p; p = strtok_r(NULL, " \t", &save)) {
        if (!strcmp(line, "isa")) {
          for (int i = level + 1; i < (int)(sizeof(levels)/sizeof(levels[0])); ++i)
            if (!strcmp(p, levels[i].name)) level = i;
        } else if (!strcmp(p, "fpu")) fpu = true;
      }
    }
  }
  if (!arch->model) return;
  if (!strncmp(arch->model, "MIPS ", 5)) arch->vendor = CPUINFO_VENDOR_MIPS;
  else if (!strncmp(arch->model, "ICT Loongson", 12) ||
           !strncmp(arch->model, "Loongson", 8)) arch->vendor = CPUINFO_VENDOR_LOONGSON;
  else if (!strncmp(arch->model, "Cavium ", 7)) arch->vendor = CPUINFO_VENDOR_CAVIUM;
  cpu->microarchitecture = mips_core(arch->model);
  if (fpu) cpuinfo_feature_set_bit(cpu, CPUINFO_FEATURE_MIPS_FPU);
  if (level >= 0) {
    cpu->isa_level = levels[level].name;
    if (levels[level].wide)
      cpuinfo_feature_set_bit(cpu, CPUINFO_FEATURE_64BIT);
  }
}

static void mips_caps(struct cpuinfo *cpu, unsigned long caps)
{
  /* Bit order from Linux arch/mips/include/uapi/asm/hwcap.h. */
  static const int features[] = {
    CPUINFO_FEATURE_MIPS_R6, CPUINFO_FEATURE_MIPS_MSA, CPUINFO_FEATURE_MIPS_CRC32,
    CPUINFO_FEATURE_MIPS_MIPS16, CPUINFO_FEATURE_MIPS_MDMX, CPUINFO_FEATURE_MIPS_MIPS3D,
    CPUINFO_FEATURE_MIPS_SMARTMIPS, CPUINFO_FEATURE_MIPS_DSP, CPUINFO_FEATURE_MIPS_DSP2,
    CPUINFO_FEATURE_MIPS_DSP3, CPUINFO_FEATURE_MIPS_MIPS16E2,
    CPUINFO_FEATURE_MIPS_LOONGSON_MMI, CPUINFO_FEATURE_MIPS_LOONGSON_EXT,
    CPUINFO_FEATURE_MIPS_LOONGSON_EXT2, CPUINFO_FEATURE_MIPS_LOONGSON_CPUCFG
  };
  for (size_t i = 0; i < sizeof(features)/sizeof(features[0]); ++i)
    if (caps & (1UL << i)) cpuinfo_feature_set_bit(cpu, features[i]);
  if (caps & ((1UL << 1) | (1UL << 4) | (1UL << 11)))
    cpuinfo_feature_set_bit(cpu, CPUINFO_FEATURE_SIMD);
  if (sizeof(void *) == 8) cpuinfo_feature_set_bit(cpu, CPUINFO_FEATURE_64BIT);
}

static int mips_cache_kib(const char *s)
{
  if (!s || *s < '0' || *s > '9') return 0;
  char *end;
  unsigned long n = strtoul(s, &end, 10);
  int scale = *end == 'M' ? 1024 : 1;
  if (*end != 'K' && *end != 'M') return 0;
  if (end[1] && strcmp(end + 1, "\n")) return 0;
  return n > INT_MAX / (unsigned long)scale ? 0 : (int)n * scale;
}

static cpuinfo_list_t mips_caches(void)
{
  cpuinfo_list_t list = NULL;
  for (int i = 0; i < 32; ++i) {
    char path[96];
    snprintf(path, sizeof(path), "devices/system/cpu/cpu0/cache/index%d/level", i);
    int level = read_sys_int_str(path);
    if (level < 0) break;
    snprintf(path, sizeof(path), "devices/system/cpu/cpu0/cache/index%d/type", i);
    char *kind = read_sys_str(path);
    if (!kind) continue;
    kind[strcspn(kind, "\n")] = 0;
    int type = !strcmp(kind, "Instruction") ? CPUINFO_CACHE_TYPE_CODE :
               !strcmp(kind, "Data") ? CPUINFO_CACHE_TYPE_DATA :
               !strcmp(kind, "Unified") ? CPUINFO_CACHE_TYPE_UNIFIED : -1;
    free(kind);
    snprintf(path, sizeof(path), "devices/system/cpu/cpu0/cache/index%d/size", i);
    char *size = read_sys_str(path);
    cpuinfo_cache_descriptor_t desc = { type, level, mips_cache_kib(size) };
    free(size);
    if (type >= 0 && level > 0 && desc.size && cpuinfo_list_insert(&list, &desc) < 0) {
      cpuinfo_list_clear(&list);
      break;
    }
  }
  return list;
}
#endif

// Initialize arch-dependent cpuinfo datastructure
static int cpuinfo_arch_init(mips_cpuinfo_t *acip)
{
  acip->prid = 0;
  acip->frequency = 0;
  acip->vendor = CPUINFO_VENDOR_UNKNOWN;
  acip->model = NULL;
  acip->caches = NULL;
  memset(&acip->features, 0, sizeof(acip->features));

  cpuinfo_list_t caches_list = NULL;
#if defined __sgi
  inv_state_t *isp = NULL;
  cpuinfo_cache_descriptor_t cache_desc;
  if (setinvent_r(&isp) < 0)
	return -1;
  inventory_t *inv;
  while ((inv = getinvent_r(isp)) != NULL) {
	switch (inv->inv_class) {
	case INV_PROCESSOR:
	  switch (inv->inv_type) {
	  case INV_CPUBOARD:
		acip->frequency = inv->inv_controller;
		break;
	  case INV_CPUCHIP:
		acip->prid = inv->inv_state;
		break;
	  }
	  break;
	case INV_MEMORY:
	  switch (inv->inv_type) {
	  case INV_ICACHE:
		cache_desc.level = 1;
		cache_desc.type = CPUINFO_CACHE_TYPE_CODE;
		cache_desc.size = inv->inv_state / 1024;
		cpuinfo_list_insert(&caches_list, &cache_desc);
		break;
	  case INV_DCACHE:
		cache_desc.level = 1;
		cache_desc.type = CPUINFO_CACHE_TYPE_DATA;
		cache_desc.size = inv->inv_state / 1024;
		cpuinfo_list_insert(&caches_list, &cache_desc);
		break;
	  case INV_SICACHE:
		cache_desc.level = 2;
		cache_desc.type = CPUINFO_CACHE_TYPE_CODE;
		cache_desc.size = inv->inv_state / 1024;
		cpuinfo_list_insert(&caches_list, &cache_desc);
		break;
	  case INV_SDCACHE:
		cache_desc.level = 2;
		cache_desc.type = CPUINFO_CACHE_TYPE_DATA;
		cache_desc.size = inv->inv_state / 1024;
		cpuinfo_list_insert(&caches_list, &cache_desc);
		break;
	  case INV_SIDCACHE:
		cache_desc.level = 2;
		cache_desc.type = CPUINFO_CACHE_TYPE_UNIFIED;
		cache_desc.size = inv->inv_state / 1024;
		cpuinfo_list_insert(&caches_list, &cache_desc);
		break;
	  }
	  break;
	}
  }
  endinvent_r(isp);
#endif

  if (!acip->prid) {
#ifdef __linux__
    /* Linux user space may have HWCAP but no IRIX inventory or PRId. */
    return 0;
#else
    cpuinfo_list_clear(&caches_list);
    return -1;
#endif
  }

  const mips_spec_t *spec = lookup_mips_spec(acip->prid);
  if (spec) {
	acip->vendor = spec->vendor;
	acip->model = spec->model;
	if (caches_list == NULL) {
	  for (int i = 0; i < N_CACHE_DESCRIPTORS; i++) {
		if (spec->caches[i]) {
		  if (cpuinfo_list_insert(&caches_list, spec->caches[i]) < 0) {
			cpuinfo_list_clear(&caches_list);
			return -1;
		  }
		}
	  }
	}
  }

  acip->caches = caches_list;

  // XXX: fill in additional vendors

  return 0;
}

// Returns a new cpuinfo descriptor
int cpuinfo_arch_new(struct cpuinfo *cip)
{
  mips_cpuinfo_t *p = (mips_cpuinfo_t *)malloc(sizeof(*p));
  if (p == NULL)
	return -1;
  if (cpuinfo_arch_init(p) < 0) {
	free(p);
	return -1;
  }
  cip->opaque = p;
  cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_MIPS);
#ifdef __linux__
  FILE *file = fopen("/proc/cpuinfo", "r");
  if (file) {
    mips_proc(cip, file);
    fclose(file);
  }
  unsigned long caps = getauxval(AT_HWCAP);
  /* QEMU 10.0 advertises R6 on its pre-R6 Loongson 2E/2F models. */
  if (cip->microarchitecture && (!strcmp(cip->microarchitecture, "Loongson 2E") ||
                                 !strcmp(cip->microarchitecture, "Loongson 2F")))
    caps &= ~1UL;
  mips_caps(cip, caps);
  /* qemu-user may expose the host's /proc and /sys. */
  if (p->model) {
    int khz = read_sys_int_str("devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq");
    if (khz > 0) p->frequency = khz / 1000;
  }
#endif
  return 0;
}

// Release the cpuinfo descriptor and all allocated data
void cpuinfo_arch_destroy(struct cpuinfo *cip)
{
  mips_cpuinfo_t *acip = (mips_cpuinfo_t *)cip->opaque;
  if (acip) {
    cpuinfo_list_clear(&acip->caches);
    free(acip);
  }
}

// Dump all useful information for debugging
int cpuinfo_dump(struct cpuinfo *cip, FILE *out)
{
  if (cip == NULL)
	return -1;

  mips_cpuinfo_t *acip = (mips_cpuinfo_t *)(cip->opaque);
  if (acip == NULL)
	return -1;

#ifdef __linux__
  fprintf(out, "AT_HWCAP: %lx\n", getauxval(AT_HWCAP));
  if (acip->model) fprintf(out, "cpu model: %s\n", acip->model);
#else
  fprintf(out, "prid %08x\n", acip->prid);
#endif
  return 0;
}

// Get processor vendor ID 
int cpuinfo_arch_get_vendor(struct cpuinfo *cip)
{
  return ((mips_cpuinfo_t *)(cip->opaque))->vendor;
}

// Get processor name
char *cpuinfo_arch_get_model(struct cpuinfo *cip)
{
  const char *imodel = ((mips_cpuinfo_t *)(cip->opaque))->model;
  if (imodel) {
	char *model = (char *)malloc(strlen(imodel) + 1);
	if (model)
	  strcpy(model, imodel);
	return model;
  }
  return NULL;
}

// Get processor frequency in MHz
int cpuinfo_arch_get_frequency(struct cpuinfo *cip)
{
  return ((mips_cpuinfo_t *)(cip->opaque))->frequency;
}

// Get processor socket ID
int cpuinfo_arch_get_socket(struct cpuinfo *cip)
{
  return -1;
}

// Get number of cores per CPU package
int cpuinfo_arch_get_cores(struct cpuinfo *cip)
{
#ifdef __linux__
  if (((mips_cpuinfo_t *)cip->opaque)->model) return cpuinfo_linux_topology(1);
#endif
  return -1;
}

// Get number of threads per CPU core
int cpuinfo_arch_get_threads(struct cpuinfo *cip)
{
#ifdef __linux__
  if (((mips_cpuinfo_t *)cip->opaque)->model) return cpuinfo_linux_topology(0);
#endif
  return -1;
}

// Get cache information
cpuinfo_list_t cpuinfo_arch_get_caches(struct cpuinfo *cip)
{
  mips_cpuinfo_t *arch = cip->opaque;
#ifdef __linux__
  if (arch->model) return mips_caches();
#endif
  cpuinfo_list_t list = arch->caches;
  arch->caches = NULL;
  return list;
}

// Returns features table
uint32_t *cpuinfo_arch_feature_table(struct cpuinfo *cip, int feature)
{
  switch (feature & CPUINFO_FEATURE_ARCH) {
  case CPUINFO_FEATURE_COMMON:
	return cip->features;
  case CPUINFO_FEATURE_MIPS:
	return ((mips_cpuinfo_t *)(cip->opaque))->features;
  }
  return NULL;
}

// Returns 1 if CPU supports the specified feature
int cpuinfo_arch_has_feature(struct cpuinfo *cip, unsigned long feature)
{
  return cpuinfo_feature_get_bit(cip, feature);
}
