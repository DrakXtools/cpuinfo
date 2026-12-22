/*
 *  cpuinfo-x86.c - Processor identification code, x86 specific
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

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "sysdeps.h"
#include <unistd.h>
#include <ctype.h>
#include <sys/time.h>
#if defined __linux__
#include <sys/utsname.h>
#include <sched.h>
#endif
#include "cpuinfo.h"
#include "cpuinfo-private.h"
#include "cpuinfo-uarch.h"

#define DEBUG 1
#include "debug.h"

cpuinfo_feature_t cpuinfo_feature_architecture = CPUINFO_FEATURE_X86,
		  cpuinfo_feature_architecture_max = CPUINFO_FEATURE_X86_MAX;

#include <cpuid.h>

static int cpuinfo_has_ac(void)
{
#ifdef __x86_64__
    return 1;
#else
    unsigned long old, changed;
    __asm__ volatile ("pushfl; popl %0; movl %0,%1; xorl $0x40000,%1;"
                      "pushl %1; popfl; pushfl; popl %1; pushl %0; popfl"
                      : "=&r"(old), "=&r"(changed) :: "cc", "memory");
    return old != changed;
#endif
}

/* Only immutable, repeated queries are memoized, per descriptor. In
 * particular CPUID.2 may advance on every call, and subleaves differ. */
struct cpuid_regs { uint32_t a, b, c, d; };
typedef struct x86_cpuinfo {
    uint32_t features[CPUINFO_FEATURES_SZ_(X86)];
    uint32_t max_basic;
    unsigned valid;
    struct cpuid_regs leaves[5];
} x86_cpuinfo_t;

static uint32_t cpuid_max(const cpuinfo_t *cip)
{
    return ((const x86_cpuinfo_t *)cip->opaque)->max_basic;
}

static int cpuinfo_has_cpuid(const cpuinfo_t *cip)
{
    return cpuid_max(cip) != 0;
}

static int cpuid_slot(uint32_t op, uint32_t subleaf)
{
    if (subleaf) return -1;
    switch (op) {
    case 0: return 0;
    case 1: return 1;
    case 7: return 2;
    case 0x80000000: return 3;
    case 0x80000001: return 4;
    default: return -1;
    }
}

static void cpuid_count(cpuinfo_t *cip, uint32_t op, uint32_t subleaf,
                        uint32_t *eax, uint32_t *ebx, uint32_t *ecx, uint32_t *edx)
{
    x86_cpuinfo_t *p = cip->opaque;
    struct cpuid_regs regs = {0};
    int slot = cpuid_slot(op, subleaf);
    if (slot >= 0 && (p->valid & (1u << slot))) {
        regs = p->leaves[slot];
    } else if (cpuinfo_has_cpuid(cip)) {
        __cpuid_count(op, subleaf, regs.a, regs.b, regs.c, regs.d);
        if (slot >= 0) {
            p->leaves[slot] = regs;
            p->valid |= 1u << slot;
        }
    }
    if (eax) *eax = regs.a;
    if (ebx) *ebx = regs.b;
    if (ecx) *ecx = regs.c;
    if (edx) *edx = regs.d;
}

static void cpuid(cpuinfo_t *cip, uint32_t op, uint32_t *eax,
                  uint32_t *ebx, uint32_t *ecx, uint32_t *edx)
{
    cpuid_count(cip, op, 0, eax, ebx, ecx, edx);
}

/* CPUID vendor bytes are in EBX, EDX, ECX order. A char buffer need
 * not have the alignment required by a uint32_t pointer. */
static void cpuid_vendor(cpuinfo_t *cip, uint32_t leaf,
                         uint32_t *level, char vendor[13])
{
    uint32_t ebx, ecx, edx;
    cpuid(cip, leaf, level, &ebx, &ecx, &edx);
    memcpy(vendor, &ebx, sizeof(ebx));
    memcpy(vendor + 4, &edx, sizeof(edx));
    memcpy(vendor + 8, &ecx, sizeof(ecx));
    vendor[12] = '\0';
}

// Returns a new cpuinfo descriptor
int cpuinfo_arch_new(struct cpuinfo *cip)
{
  x86_cpuinfo_t *p = calloc(1, sizeof(*p));
  if (!p) return -1;
  p->max_basic = __get_cpuid_max(0, NULL);
  cip->opaque = p;
  return 0;
}

// Release the cpuinfo descriptor and all allocated data
void cpuinfo_arch_destroy(struct cpuinfo *cip)
{
  if (cip->opaque)
	free(cip->opaque);
}

// Dump all useful information for debugging
int cpuinfo_dump(struct cpuinfo *cip, FILE *out)
{
  uint32_t i, n;
  uint32_t cpuid_level;
  uint32_t eax, ebx, ecx, edx;

  char v[13] = { 0, };
  cpuid_vendor(cip, 0, &cpuid_level, v);
  fprintf(out, "Vendor ID string: '%s'\n", v);
  fprintf(out, "\n");

  fprintf(out, "Maximum supported standard level: %08x\n", cpuid_level);
  for (i = 0; i <= cpuid_level; i++) {
	cpuid(cip, i, &eax, &ebx, &ecx, &edx);
	fprintf(out, "%08x: eax %08x, ebx %08x, ecx %08x, edx %08x\n", i, eax, ebx, ecx, edx);
	if (i == 4) { // special case for cpuid(4)
	  for (n = 0; /* nothing */; n++) {
		ecx = n;
		cpuid_count(cip, 4, ecx, &eax, &ebx, &ecx, &edx);
		if ((eax & 0x1f) == 0)
		  break;
		fprintf(out, "--- %04d: eax %08x, ebx %08x, ecx %08x, edx %08x\n", n, eax, ebx, ecx, edx);
	  }
	}
  }
  fprintf(out, "\n");

  // Extended-level
  cpuid(cip, 0x80000000, &cpuid_level, NULL, NULL, NULL);
  if ((cpuid_level & 0xffff0000) == 0x80000000) {
	fprintf(out, "Maximum supported extended level: %08x\n", cpuid_level);
	for (i = 0x80000000; i <= cpuid_level; i++) {
	  cpuid(cip, i, &eax, &ebx, &ecx, &edx);
	  fprintf(out, "%08x: eax %08x, ebx %08x, ecx %08x, edx %08x\n", i, eax, ebx, ecx, edx);
	}
	fprintf(out, "\n");
  }

  // Transmeta level
  cpuid(cip, 0x80860000, &cpuid_level, NULL, NULL, NULL);
  if ((cpuid_level & 0xffff0000) == 0x80860000) {
	fprintf(out, "Maximum supported Transmeta level: %08x\n", cpuid_level);
	for (i = 0x80860000; i <= cpuid_level; i++) {
	  cpuid(cip, i, &eax, &ebx, &ecx, &edx);
	  fprintf(out, "%08x: eax %08x, ebx %08x, ecx %08x, edx %08x\n", i, eax, ebx, ecx, edx);
	}
	fprintf(out, "\n");
  }

  // Centaur level
  cpuid(cip, 0xc0000000, &cpuid_level, NULL, NULL, NULL);
  if ((cpuid_level & 0xffff0000) == 0xc0000000) {
	fprintf(out, "Maximum supported Centaur level: %08x\n", cpuid_level);
	for (i = 0xc0000000; i <= cpuid_level; i++) {
	  cpuid(cip, i, &eax, &ebx, &ecx, &edx);
	  fprintf(out, "%08x: eax %08x, ebx %08x, ecx %08x, edx %08x\n", i, eax, ebx, ecx, edx);
	}
	fprintf(out, "\n");
  }

  return 0;
}

// Get processor vendor ID 
int cpuinfo_arch_get_vendor(struct cpuinfo *cip)
{
  int vendor = -1;

  char v[13] = { 0, };
  cpuid_vendor(cip, 0, NULL, v);

  if (!strcmp(v, "GenuineIntel"))
	vendor = CPUINFO_VENDOR_INTEL;
  else if (!strcmp(v, "AuthenticAMD"))
	vendor = CPUINFO_VENDOR_AMD;
  else if (!strcmp(v, "GenuineTMx86"))
	vendor = CPUINFO_VENDOR_TRANSMETA;
  else if (!strcmp(v, "UMC UMC UMC "))
	vendor = CPUINFO_VENDOR_UMC;
  else if (!strcmp(v, "CyrixInstead"))
	vendor = CPUINFO_VENDOR_CYRIX;
  else if (!strcmp(v, "NexGenDriven"))
	vendor = CPUINFO_VENDOR_NEXTGEN;
  else if (!strcmp(v, "CentaurHauls"))
	vendor = CPUINFO_VENDOR_CENTAUR;
  else if (!strcmp(v, "SiS SiS SiS "))
	vendor = CPUINFO_VENDOR_SIS;
  else if (!strcmp(v, "Geode by NSC"))
	vendor = CPUINFO_VENDOR_NSC;
  else {
	uint32_t cpuid_level;
	cpuid(cip, 0x80000000, &cpuid_level, NULL, NULL, NULL);
	if ((cpuid_level & 0xffff0000) == 0x80000000) {
	  cpuid_vendor(cip, 0x80000000, NULL, v);
	  if (!strcmp(v, "TransmetaCPU"))
		vendor = CPUINFO_VENDOR_TRANSMETA;
	}
  }

  if (vendor < 0)
	vendor = CPUINFO_VENDOR_UNKNOWN;

  return vendor;
}

// Get AMD processor name
static char *get_model_amd_npt(struct cpuinfo *cip)
{
  // assume we are a valid AMD NPT Family 0Fh processor
  uint32_t eax, ebx;
  cpuid(cip, 0x80000001, &eax, &ebx, NULL, NULL);
  uint32_t BrandId = ebx & 0xffff;

  uint32_t PwrLmt = ((BrandId >> 5) & 0xe) | ((BrandId >> 14) & 1);		// BrandId[8:6,14]
  uint32_t BrandTableIndex = (BrandId >> 9) & 0x1f;						// BrandId[13:9]
  uint32_t NN = ((BrandId >> 9) & 0x40) | (BrandId & 0x3f);				// BrandId[15,5:0]
  int CmpCap = cpuinfo_get_cores(cip) > 1;

  typedef struct processor_name_string {
	int8_t cmp;
	uint8_t index;
	uint8_t pwr_lmt;
	const char *name;
	char model;
  } processor_name_string_t;
  static const processor_name_string_t socket_F_table[] = {
	{  1, 0x01, 0x6, "Opteron 22%d HE",			'R' },
	{  1, 0x01, 0xA, "Opteron 22%d",			'R' },
	{  1, 0x01, 0xC, "Opteron 22%d SE",			'R' },
	{  1, 0x04, 0x6, "Opteron 82%d HE",			'R' },
	{  1, 0x04, 0xA, "Opteron 82%d",			'R' },
	{  1, 0x04, 0xC, "Opteron 82%d SE",			'R' },
	{ -1, 0x00, 0x0, "AMD Engineering Sample",	    },
	{ -1, 0x00, 0x0, NULL,						    }
  };
  static const processor_name_string_t socket_AM2_table[] = {
	{  0, 0x04, 0x4, "Athlon 64 %d00+",			'T' },
	{  0, 0x04, 0x8, "Athlon 64 %d00+",			'T' },
	{  0, 0x06, 0x4, "Sempron %d00+",			'T' },
	{  0, 0x06, 0x8, "Sempron %d00+",			'T' },
	{  1, 0x01, 0xA, "Opteron 12%d",			'R' },
	{  1, 0x01, 0xC, "Opteron 12%d SE",			'R' },
	{  1, 0x04, 0x2, "Athlon 64 X2 %d00+",		'T' },
	{  1, 0x04, 0x6, "Athlon 64 X2 %d00+",		'T' },
	{  1, 0x04, 0x8, "Athlon 64 X2 %d00+",		'T' },
	{  1, 0x05, 0xC, "Athlon 64 FX-%d",			'Z' },
	{ -1, 0x00, 0x0, "AMD Engineering Sample",	    },
	{ -1, 0x00, 0x0, NULL,						    }
  };
  static const processor_name_string_t socket_S1_table[] = {
	{  1, 0x02, 0xC, "Turion 64 X2 TL-%d",		'Y' },
	{ -1, 0x00, 0x0, "AMD Engineering Sample",	    },
	{ -1, 0x00, 0x0, NULL,						    }
  };

  const processor_name_string_t *model_names = NULL;
  switch (cpuinfo_get_socket(cip)) {
  case CPUINFO_SOCKET_F:
	model_names = socket_F_table;
	break;
  case CPUINFO_SOCKET_AM2:
	model_names = socket_AM2_table;
	break;
  case CPUINFO_SOCKET_S1:
	model_names = socket_S1_table;
	break;
  }
  if (model_names == NULL)
	return NULL;

  int i;
  for (i = 0; model_names[i].name != NULL; i++) {
	const processor_name_string_t *mp = &model_names[i];
	if ((mp->cmp == -1 || mp->cmp == CmpCap)
		&& mp->index == BrandTableIndex
		&& mp->pwr_lmt == PwrLmt) {
	  int model_number = mp->model;
	  switch (model_number) {
	  case 'R': model_number = -1 + NN; break;
	  case 'P': model_number = 26 + NN; break;
	  case 'T': model_number = 15 + CmpCap * 10 + NN; break;
	  case 'Z': model_number = 57 + NN; break;
	  case 'Y': model_number = 29 + NN; break;
	  }
	  char *model = (char *)malloc(64);
	  if (model) {
		if (model_number)
		  snprintf(model, 64, mp->name, model_number);
		else
		  snprintf(model, 64, "%s", mp->name);
	  }
	  return model;
	}
  }

  return NULL;
}

static char *get_model_amd_k8(struct cpuinfo *cip)
{
  // assume we are a valid AMD K8 Family processor
  uint32_t eax, ebx;
  cpuid(cip, 1, &eax, &ebx, NULL, NULL);
  uint32_t eightbit_brand_id = ebx & 0xff;

  if ((eax & 0xfffcff00) == 0x00040f00)
	return get_model_amd_npt(cip);

  uint32_t ecx, edx;
  cpuid(cip, 0x80000001, NULL, &ebx, &ecx, &edx);
  uint32_t brand_id = ebx & 0xffff;

  int BrandTableIndex, NN;
  if (eightbit_brand_id != 0) {
	BrandTableIndex = (eightbit_brand_id >> 3) & 0x1c;	// {0b,8BitBrandId[7:5],00b}
	NN = eightbit_brand_id & 0x1f;						// {0b,8BitBrandId[4:0]}
  }
  else if (brand_id == 0) {
	BrandTableIndex = 0;
	NN = 0;
  }
  else {
	BrandTableIndex = (brand_id >> 6) & 0x3f;			// BrandId[11:6]
	NN = brand_id & 0x3f;								// BrandId[5:0]
  }

  static const struct {
	const char *name;
	char model;
  }
  BrandTable[64] = {
	{ "Engineering Sample",		    }, /* 0x00 */
	{ NULL,						    }, /* 0x01 */
	{ NULL,						    }, /* 0x02 */
	{ NULL,						    }, /* 0x03 */
	{ "Athlon 64 %d00+",		'X' }, /* 0x04 */
	{ "Athlon 64 X2 %d00+",		'X' }, /* 0x05 */
	{ NULL,						    }, /* 0x06 */
	{ NULL,						    }, /* 0x07 */
	{ "Athlon 64 %d00+",		'X' }, /* 0x08 */
	{ "Athlon 64 %d00+",		'X' }, /* 0x09 */
	{ "Turion 64 ML-%d",		'X' }, /* 0x0A */
	{ "Turion 64 MT-%d",		'X' }, /* 0x0B */
	{ "Opteron 1%d",			'Y' }, /* 0x0C */
	{ "Opteron 1%d",			'Y' }, /* 0x0D */
	{ "Opteron 1%d HE",			'Y' }, /* 0x0E */
	{ "Opteron 1%d EE",			'Y' }, /* 0x0F */
	{ "Opteron 2%d",			'Y' }, /* 0x10 */
	{ "Opteron 2%d",			'Y' }, /* 0x11 */
	{ "Opteron 2%d HE",			'Y' }, /* 0x12 */
	{ "Opteron 2%d EE",			'Y' }, /* 0x13 */
	{ "Opteron 8%d",			'Y' }, /* 0x14 */
	{ "Opteron 8%d",			'Y' }, /* 0x15 */
	{ "Opteron 8%d HE",			'Y' }, /* 0x16 */
	{ "Opteron 8%d EE",			'Y' }, /* 0x17 */
	{ "Athlon 64 %d00+",		'E' }, /* 0x18 */
	{ NULL,						    }, /* 0x19 */
	{ NULL,						    }, /* 0x1A */
	{ NULL,						    }, /* 0x1B */
	{ NULL,						    }, /* 0x1C */
	{ "Athlon XP-M %d00+",		'X' }, /* 0x1D */
	{ "Athlon XP-M %d00+",		'X' }, /* 0x1E */
	{ NULL,						    }, /* 0x1F */
	{ "Athlon XP %d00+",		'X' }, /* 0x20 */
	{ "Sempron %d00+",			'T' }, /* 0x21 */
	{ "Sempron %d00+",			'T' }, /* 0x22 */
	{ "Sempron %d00+",			'T' }, /* 0x23 */
	{ "Athlon 64 FX-%d",		'Z' }, /* 0x24 */
	{ NULL,						    }, /* 0x01 */
	{ "Sempron %d00+",			'T' }, /* 0x26 */
	{ NULL,						    }, /* 0x27 */
	{ NULL,						    }, /* 0x28 */
	{ "Opteron 1%d SE",			'R' }, /* 0x29 */
	{ "Opteron 2%d SE",			'R' }, /* 0x2A */
	{ "Opteron 8%d SE",			'R' }, /* 0x2B */
	{ "Opteron 1%d",			'R' }, /* 0x2C */
	{ "Opteron 1%d",			'R' }, /* 0x2D */
	{ "Opteron 1%d HE",			'R' }, /* 0x2E */
	{ "Opteron 1%d EE",			'R' }, /* 0x2F */
	{ "Opteron 2%d",			'R' }, /* 0x30 */
	{ "Opteron 2%d",			'R' }, /* 0x31 */
	{ "Opteron 2%d HE",			'R' }, /* 0x32 */
	{ "Opteron 2%d EE",			'R' }, /* 0x33 */
	{ "Opteron 8%d",			'R' }, /* 0x34 */
	{ "Opteron 8%d",			'R' }, /* 0x35 */
	{ "Opteron 8%d HE",			'R' }, /* 0x36 */
	{ "Opteron 8%d EE",			'R' }, /* 0x37 */
	{ "Opteron 1%d",			'R' }, /* 0x38 */
	{ "Opteron 2%d",			'R' }, /* 0x39 */
	{ "Opteron 8%d",			'R' }, /* 0x3A */
	{ NULL,						    }, /* 0x3B */
	{ NULL,						    }, /* 0x3C */
	{ NULL,						    }, /* 0x3D */
	{ NULL,						    }, /* 0x3E */
	{ NULL,						    }  /* 0x3F */
  };
  assert((sizeof(BrandTable) / sizeof(BrandTable[0])) == 64);

  int model_number = BrandTable[BrandTableIndex].model;
  switch (model_number) {
  case 'X': model_number = 22 + NN; break;
  case 'Y': model_number = 38 + (2 * NN); break;
  case 'Z': model_number = 24 + NN; break;
  case 'T': model_number = 24 + NN; break;
  case 'R': model_number = 45 + (5 * NN); break;
  case 'E': model_number = 9 + NN; break;
  }

  const char *name = BrandTable[BrandTableIndex].name;
  if (name == NULL)
	return NULL;

  char *model = (char *)malloc(64);
  if (model) {
	if (model_number)
	  snprintf(model, 64, name, model_number);
	else
	  snprintf(model, 64, "%s", name);
  }

  return model;
}

static char *get_model_amd_k7(struct cpuinfo *cip)
{
  // XXX to be filled in later
  return NULL;
}

static char *get_model_amd(struct cpuinfo *cip)
{
  // assume we are a valid AMD processor
  uint32_t cpuid_level;
  cpuid(cip, 0, &cpuid_level, NULL, NULL, NULL);
  if (cpuid_level < 1)
	return NULL;

  uint32_t eax;
  cpuid(cip, 1, &eax, NULL, NULL, NULL);
  if ((eax & 0xfff0ff00) == 0x00000f00)
	return get_model_amd_k8(cip);

  // AMD Processor Recognition Application Note for Processors Prior to AMD Family OFh Processors (Rev 3.13)
  if ((eax & 0xf00) == 0x600)
	return get_model_amd_k7(cip);

  const char *processor = NULL;
  switch ((eax >> 4) & 0xff) {
  case 0x50:
  case 0x51:
  case 0x52:
  case 0x53:
	processor = "K5";
	break;
  case 0x56:
  case 0x57:
	processor = "K6";
	break;
  case 0x58:
	processor = "K6-2";
	break;
  case 0x59:
	processor = "K6-III";
	break;
  }

  if (processor) {
	char *model = (char *)malloc(strlen(processor) + 1);
	if (model)
	  strcpy(model, processor);
	return model;
  }

  return NULL;
}

// Get Intel processor name
static char *get_model_intel(struct cpuinfo *cip)
{
  // assume we are a valid Intel processor
  uint32_t cpuid_level;
  cpuid(cip, 0, &cpuid_level, NULL, NULL, NULL);
  if (cpuid_level < 1)
	return NULL;

  uint32_t eax, ebx;
  cpuid(cip, 1, &eax, &ebx, NULL, NULL);
  const char *processor = NULL;

  // check Brand ID
  uint32_t fms = eax & 0xfff;
  uint32_t brand_id = ebx & 0xff;
  if (brand_id) {
	// AP485, Table 5-1
	switch (brand_id) {
	case 0x01: processor = "Celeron";											break;
	case 0x02: processor = "Pentium III";										break;
	case 0x03: processor = fms == 0x6b1 ? "Celeron" : "Pentium III Xeon";		break;
	case 0x04: processor = "Pentium III";										break;
	case 0x06: processor = "Mobile Pentium III";								break;
	case 0x07: processor = "Mobile Celeron";									break;
	case 0x08: processor = fms >= 0xf13 ? "Genuine" : "Pentium 4";				break;
	case 0x09: processor = "Pentium 4";											break;
	case 0x0a: processor = "Celeron";											break;
	case 0x0b: processor = fms < 0xf13 ? "Xeon MP" : "Xeon";					break;
	case 0x0c: processor = "Xeon MP";											break;
	case 0x0e: processor = fms < 0xf13 ? "Xeon" : "Mobile Pentium 4";			break;
	case 0x0f: processor = "Mobile Celeron";									break;
	case 0x11: processor = "Mobile Genuine";									break;
	case 0x12: processor = "Celeron M";											break;
	case 0x13: processor = "Mobile Celeron";									break;
	case 0x14: processor = "Celeron";											break;
	case 0x15: processor = "Mobile Genuine";									break;
	case 0x16: processor = "Pentium M";											break;
	case 0x17: processor = "Mobile Celeron";									break;
	}
  }

  if (processor) {
	char *model = (char *)malloc(strlen(processor) + 1);
	if (model)
	  strcpy(model, processor);
	return model;
  }

  return NULL;
}

// Get Centaur processor name
static char *get_model_centaur(struct cpuinfo *cip)
{
  // assume we are a valid Centaur processor
  uint32_t eax;
  cpuid(cip, 1, &eax, NULL, NULL, NULL);

  const char *processor = NULL;
  switch ((eax >> 4) & 0xff) {
  case 0x66:
	processor = "VIA C3 [Samuel]";
	break;
  case 0x67:
	if (eax & 8)
	  processor = "VIA C3 [Ezra]";
	else
	  processor = "VIA C3 [Samuel 2]";
	break;
  case 0x68:
	processor = "VIA C3 [Ezra-T]";
	break;
  case 0x69:
	processor = "VIA C3 [Nehemiah]";
	break;
  case 0x6a:
	if (eax & 8)
	  processor = "VIA C7-M [Esther]";
	else
	  processor = "VIA C7 [Esther]";
	break;
  }

  if (processor) {
	char *model = (char *)malloc(strlen(processor) + 1);
	if (model)
	  strcpy(model, processor);
	return model;
  }

  return NULL;
}

// Sanitize BrandID string
// FIXME: better go through the troubles of decoding tables to have clean names
static const char *goto_next_block(const char *cp)
{
  if (*cp == '(') ++cp;
  while (*cp && *cp != ' ' && *cp != '(')
	++cp;
  return cp;
}

static const char *skip_blanks(const char *cp)
{
  while (*cp && *cp == ' ')
	++cp;
  return cp;
}

static const char *skip_tokens(const char *cp)
{
  static const char *skip_list[] = {
	"AMD", "Intel",				// processor vendors
	"(TM)", "(R)", "(tm)",		// copyright marks
	"CPU", "Processor", "@",	// superfluous tags
	"Dual-Core", "Genuine",
	NULL
  };
  int i;
  for (i = 0; skip_list[i] != NULL; i++) {
	int len = strlen(skip_list[i]);
	if (strncmp(cp, skip_list[i], len) == 0)
	  return cp + len;
  }
  return cp;
}

static int freq_string(const char *cp, const char *ep)
{
  const char *bp = cp;
  while (cp < ep && (*cp == '.' || isdigit((unsigned char)*cp)))
	++cp;
  return cp != bp && ep - cp >= 3
	&& (cp[0] == 'M' || cp[0] == 'G') && cp[1] == 'H' && cp[2] == 'z';
}

static char *sanitize_brand_string(const char *str)
{
  char *model = (char *)malloc(2 * strlen(str) + 1);
  if (model == NULL)
	return NULL;
  const char *cp;
  char *mp = model;
  cp = skip_tokens(skip_tokens(skip_blanks(str))); // skip Vendor(TM)
  do {
	const char *op = cp;
	const char *ep = cp;
	while ((ep = skip_tokens(skip_blanks(ep))) != op)
	  op = ep;
	cp = skip_blanks(ep);
	ep = goto_next_block(cp);
	if (!freq_string(cp, ep)) {
	  if (mp != model)
		*mp++ = ' ';
	  memcpy(mp, cp, ep - cp);
	  mp += ep - cp;
	}
	cp = ep;
  } while (*cp != 0);
  *mp = '\0';
  if (mp == model) {
	free(model);
	model = NULL;
  }
  return model;
}

// Get processor name
char *cpuinfo_arch_get_model(struct cpuinfo *cip)
{
  char *model = NULL;

  switch (cpuinfo_get_vendor(cip)) {
  case CPUINFO_VENDOR_AMD:
	model = get_model_amd(cip);
	break;
  case CPUINFO_VENDOR_INTEL:
	// XXX proper identification sequence implies 0x80000004 first if supported
	model = get_model_intel(cip);
	break;
  case CPUINFO_VENDOR_CENTAUR:
	model = get_model_centaur(cip);
	break;
  }

  if (model == NULL) {
	uint32_t cpuid_level;
	cpuid(cip, 0x80000000, &cpuid_level, NULL, NULL, NULL);
	if ((cpuid_level & 0xffff0000) == 0x80000000 && cpuid_level >= 0x80000004) {
	  D(bug("cpuinfo_get_model: cpuid(0x80000002)\n"));
	  union { uint32_t r[13]; char str[52]; } m = { { 0, } };
	  cpuid(cip, 0x80000002, &m.r[0], &m.r[1], &m.r[2], &m.r[3]);
	  cpuid(cip, 0x80000003, &m.r[4], &m.r[5], &m.r[6], &m.r[7]);
	  cpuid(cip, 0x80000004, &m.r[8], &m.r[9], &m.r[10], &m.r[11]);
	  model = sanitize_brand_string(m.str);
	}
  }

  return model;
}

// Get processor ticks
static inline uint64_t get_ticks(void)
{
  uint32_t low, high;
  __asm__ __volatile__ ("rdtsc" : "=a" (low), "=d" (high));
  return (((uint64_t)high) << 32) | low;
}

// Get current value of microsecond timer
static inline uint64_t get_ticks_usec(void)
{
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return ((uint64_t)tv.tv_sec * 1000000) + tv.tv_usec;
}

// Try to get CPU frequency from other OS-dependent means
static int os_get_frequency(void)
{
  int freq = 0;

#if defined __linux__
  FILE *proc_file = fopen("/proc/cpuinfo", "r");
  if (proc_file) {
	char line[256];
	while(fgets(line, sizeof(line), proc_file)) {
	  // Read line
	  int len = strlen(line);
	  if (len == 0)
		continue;
	  line[len-1] = 0;

	  // Parse line
	  float f;
	  if (sscanf(line, "cpu MHz : %f", &f) == 1)
		freq = (int)f;
	}
	fclose(proc_file);
  }
#endif

  return freq;
}

// Get processor frequency in MHz
int cpuinfo_arch_get_frequency(struct cpuinfo *cip)
{
  uint64_t start, stop;
  uint64_t ticks_start, ticks_stop;

  // Make sure TSC is available
  uint32_t edx;
  cpuid(cip, 1, NULL, NULL, NULL, &edx);
  if ((edx & (1 << 4)) == 0)
	return os_get_frequency();

  uint32_t mhz;
  if (cpuid_max(cip) >= 0x16) {
    cpuid(cip, 0x16, &mhz, NULL, NULL, NULL);
    if (mhz & 0xffff) return mhz & 0xffff;
  }
  int os_mhz = os_get_frequency();
  if (os_mhz > 0) return os_mhz;
  start = get_ticks_usec();
  ticks_start = get_ticks();
  while ((get_ticks_usec() - start) < 50000) {}
  ticks_stop = get_ticks();
  stop = get_ticks_usec();

  if (stop <= start) return 0;
  uint64_t freq = (ticks_stop - ticks_start) / (stop - start);
  return ((freq % 10) >= 5) ? (((freq / 10) * 10) + 10) : ((freq / 10) * 10);
}

// Get processor socket ID
static int cpuinfo_get_socket_amd(struct cpuinfo *cip)
{
  int socket = -1;

  uint32_t eax;
  cpuid(cip, 1, &eax, NULL, NULL, NULL);
  if ((eax & 0xfff0ff00) == 0x00000f00) {	// AMD K8
	// Factored from AMD Revision Guide, rev 3.59
	switch ((eax >> 4) & 0xf) {
	case 0x4: case 0x8: case 0xc:
	  socket = CPUINFO_SOCKET_754;
	  break;
	case 0x3: case 0x7: case 0xb: case 0xf:
	  socket = CPUINFO_SOCKET_939;
	  break;
	case 0x1: case 0x5:
	  socket = CPUINFO_SOCKET_940;
	  break;
	default:
	  D(bug("K8 cpuid(1) => %08x\n", eax));
	  break;
	}
	if ((eax & 0xfffcff00) == 0x00040f00) {
	  // AMD NPT Family 0Fh (Orleans/Manila)
	  cpuid(cip, 0x80000001, &eax, NULL, NULL, NULL);
	  switch ((eax >> 4) & 3) {
	  case 0:
		socket = CPUINFO_SOCKET_S1;
		break;
	  case 1:
		socket = CPUINFO_SOCKET_F;
		break;
	  case 3:
		socket = CPUINFO_SOCKET_AM2;
		break;
	  }
	}
  }

  return socket;
}

int cpuinfo_arch_get_socket(struct cpuinfo *cip)
{
  int socket = -1;

  if (cpuinfo_get_vendor(cip) == CPUINFO_VENDOR_AMD)
	socket = cpuinfo_get_socket_amd(cip);

  return socket;
}

// Get number of cores per CPU package
int cpuinfo_arch_get_cores(struct cpuinfo *cip)
{
  uint32_t eax, ecx;

#ifdef __linux__
  int cores = cpuinfo_linux_topology(1);
  if (cores > 0) return cores;
#endif
  /* Intel Dual Core characterisation */
  if (cpuinfo_get_vendor(cip) == CPUINFO_VENDOR_INTEL) {
	cpuid(cip, 0, &eax, NULL, NULL, NULL);
	if (eax >= 4) {
	  ecx = 0;
	  cpuid(cip, 4, &eax, NULL, &ecx, NULL);
	  return 1 + ((eax >> 26) & 0x3f);
	}
  }

  /* AMD Dual Core characterisation */
  else if (cpuinfo_get_vendor(cip) == CPUINFO_VENDOR_AMD) {
	cpuid(cip, 0x80000000, &eax, NULL, NULL, NULL);
	if (eax >= 0x80000008) {
	  cpuid(cip, 0x80000008, NULL, NULL, &ecx, NULL);
	  return 1 + (ecx & 0xff);
	}
  }

  return 1;
}

// Get number of threads per CPU core
int cpuinfo_arch_get_threads(struct cpuinfo *cip)
{
  uint32_t eax, ebx, edx;
#ifdef __linux__
  int threads = cpuinfo_linux_topology(0);
  if (threads > 0) return threads;
#endif

  switch (cpuinfo_get_vendor(cip)) {
  case CPUINFO_VENDOR_INTEL:
	/* Check for Hyper Threading Technology activated */
	/* See "Intel Processor Identification and the CPUID Instruction" (3.3 Feature Flags) */
	cpuid(cip, 0, &eax, NULL, NULL, NULL);
	if (eax >= 1) {
	  cpuid(cip, 1, NULL, &ebx, NULL, &edx);
	  if (edx & (1 << 28)) { /* HTT flag */
		int n_cores = cpuinfo_get_cores(cip);
		assert(n_cores > 0);
		return ((ebx >> 16) & 0xff) / n_cores;
	  }
	}
	break;
  }

  return 1;
}

// Get cache information (initialize with iter = 0, returns the
// iteration number or -1 if no more information available)
// Reference: Application Note 485 -- Intel Processor Identification
static const struct {
  uint8_t desc;
  uint8_t level;
  uint8_t type;
  uint16_t size;
}
intel_cache_table[] = {
#define C_(LEVEL, TYPE) LEVEL, CPUINFO_CACHE_TYPE_##TYPE
  { 0x06, C_(1, CODE),		    8 }, // 4-way set assoc, 32 byte line size
  { 0x08, C_(1, CODE),		   16 }, // 4-way set assoc, 32 byte line size
  { 0x0a, C_(1, DATA),		    8 }, // 2 way set assoc, 32 byte line size
  { 0x0c, C_(1, DATA),		   16 }, // 4-way set assoc, 32 byte line size
  { 0x10, C_(1, DATA),		   16 }, // 4-way set assoc, 64 byte line size
  { 0x15, C_(1, CODE),		   16 }, // 4-way set assoc, 64 byte line size
  { 0x1a, C_(2, UNIFIED),	   96 }, // 6-way set assoc, 64 byte line size
  { 0x22, C_(3, UNIFIED),	  512 }, // 4-way set assoc, sectored cache, 64 byte line size
  { 0x23, C_(3, UNIFIED),	 1024 }, // 8-way set assoc, sectored cache, 64 byte line size
  { 0x25, C_(3, UNIFIED),	 2048 }, // 8-way set assoc, sectored cache, 64 byte line size
  { 0x29, C_(3, UNIFIED),	 4096 }, // 8-way set assoc, sectored cache, 64 byte line size
  { 0x2c, C_(1, DATA),		   32 }, // 8-way set assoc, 64 byte line size
  { 0x30, C_(1, CODE),		   32 }, // 8-way set assoc, 64 byte line size
  { 0x39, C_(2, UNIFIED),	  128 }, // 4-way set assoc, sectored cache, 64 byte line size
  { 0x3a, C_(2, UNIFIED),	  192 }, // 6-way set assoc, sectored cache, 64 byte line size
  { 0x3b, C_(2, UNIFIED),	  128 }, // 2-way set assoc, sectored cache, 64 byte line size
  { 0x3c, C_(2, UNIFIED),	  256 }, // 4-way set assoc, sectored cache, 64 byte line size
  { 0x3d, C_(2, UNIFIED),	  384 }, // 6-way set assoc, sectored cache, 64 byte line size
  { 0x3e, C_(2, UNIFIED),	  512 }, // 4-way set assoc, sectored cache, 64 byte line size
  { 0x41, C_(2, UNIFIED),	  128 }, // 4-way set assoc, 32 byte line size
  { 0x42, C_(2, UNIFIED),	  256 }, // 4-way set assoc, 32 byte line size
  { 0x43, C_(2, UNIFIED),	  512 }, // 4-way set assoc, 32 byte line size
  { 0x44, C_(2, UNIFIED),	 1024 }, // 4-way set assoc, 32 byte line size
  { 0x45, C_(2, UNIFIED),	 2048 }, // 4-way set assoc, 32 byte line size
  { 0x46, C_(3, UNIFIED),	 4096 }, // 4-way set assoc, 64 byte line size
  { 0x47, C_(3, UNIFIED),	 8192 }, // 8-way set assoc, 64 byte line size
  { 0x49, C_(3, UNIFIED),	 4096 }, // 16-way set assoc, 64 byte line size
  { 0x4a, C_(3, UNIFIED),	 6144 }, // 12-way set assoc, 64 byte line size
  { 0x4b, C_(3, UNIFIED),	 8192 }, // 16-way set assoc, 64 byte line size
  { 0x4c, C_(3, UNIFIED),	12288 }, // 12-way set assoc, 64 byte line size
  { 0x4d, C_(3, UNIFIED),	16384 }, // 16-way set assoc, 64 byte line size
  { 0x60, C_(1, DATA),		   16 }, // 8-way set assoc, sectored cache, 64 byte line size
  { 0x66, C_(1, DATA),		    8 }, // 4-way set assoc, sectored cache, 64 byte line size
  { 0x67, C_(1, DATA),		   16 }, // 4-way set assoc, sectored cache, 64 byte line size
  { 0x68, C_(1, DATA),		   32 }, // 4-way set assoc, sectored cache, 64 byte line size
  { 0x70, C_(0, TRACE),		   12 }, // 8-way set assoc
  { 0x71, C_(0, TRACE),		   16 }, // 8-way set assoc
  { 0x72, C_(0, TRACE),		   32 }, // 8-way set assoc
  { 0x73, C_(0, TRACE),		   64 }, // 8-way set assoc
  { 0x77, C_(1, CODE),		   16 }, // 4-way set assoc, sectored cache, 64 byte line size
  { 0x78, C_(2, UNIFIED),	 1024 }, // 4-way set assoc, 64 byte line size
  { 0x79, C_(2, UNIFIED),	  128 }, // 8-way set assoc, sectored cache, 64 byte line size
  { 0x7a, C_(2, UNIFIED),	  256 }, // 8-way set assoc, sectored cache, 64 byte line size
  { 0x7b, C_(2, UNIFIED),	  512 }, // 8-way set assoc, sectored cache, 64 byte line size
  { 0x7c, C_(2, UNIFIED),	 1024 }, // 8-way set assoc, sectored cache, 64 byte line size
  { 0x7e, C_(2, UNIFIED),	  256 }, // 8-way set assoc, sectored cache, 128 byte line size
  { 0x7d, C_(2, UNIFIED),	 2048 }, // 8-way set assoc, 64 byte line size
  { 0x7f, C_(2, UNIFIED),	  512 }, // 2-way set assoc, 64 byte line size
  { 0x82, C_(2, UNIFIED),	  256 }, // 8-way set assoc, 32 byte line size
  { 0x83, C_(2, UNIFIED),	  512 }, // 8-way set assoc, 32 byte line size
  { 0x84, C_(2, UNIFIED),	 1024 }, // 8-way set assoc, 32 byte line size
  { 0x85, C_(2, UNIFIED),	 2048 }, // 8-way set assoc, 32 byte line size
  { 0x86, C_(2, UNIFIED),	  512 }, // 4-way set assoc, 64 byte line size
  { 0x87, C_(2, UNIFIED),	 1024 }, // 8-way set assoc, 64 byte line size
  { 0x88, C_(3, UNIFIED),	 2048 }, // 4-way set assoc, 64 byte line size
  { 0x89, C_(3, UNIFIED),	 4096 }, // 4-way set assoc, 64 byte line size
  { 0x8a, C_(3, UNIFIED),	 8192 }, // 4-way set assoc, 64 byte line size
  { 0x8d, C_(3, UNIFIED),	 3072 }, // 12-way set assoc, 128 byte line size
  { 0x00, C_(0, UNKNOWN),	    0 }
#undef C_
};

enum {
  CACHE_INFO_ERRATA_AMD_DURON = 1,	 // AMD K7 processors with CPUID=630h (Duron)
  CACHE_INFO_ERRATA_VIA_C3_1,		 // VIA C3 processors with CPUID=670..68Fh
  CACHE_INFO_ERRATA_VIA_C3_2,		 // VIA C3 processors with CPUID=691h ('Nehemiah' stepping 1)
};

static int has_cache_info_errata_amd(struct cpuinfo *cip, int errata)
{
  // XXX store F/M/S fields in x86_cpuinfo_t
  uint32_t eax;
  cpuid(cip, 1, &eax, NULL, NULL, NULL);
  if ((eax & 0xfff) == 0x630) {
	if (errata == CACHE_INFO_ERRATA_AMD_DURON) {
	  D(bug("cpuinfo_get_cache: errata for AMD K7 processors with CPUID=630h (Duron)\n"));
	  return 1;
	}
  }
  return 0;
}

static int has_cache_info_errata_centaur(struct cpuinfo *cip, int errata)
{
  // XXX store F/M/S fields in x86_cpuinfo_t
  uint32_t eax;
  cpuid(cip, 1, &eax, NULL, NULL, NULL);
  switch ((eax >> 4) & 0xff) {
  case 0x67:
  case 0x68:
	if (errata == CACHE_INFO_ERRATA_VIA_C3_1) {
	  D(bug("cpuinfo_get_cache: errata for VIA C3 processors with CPUID=670..68Fh\n"));
	  return 1;
	}
	break;
  case 0x69:
	if ((eax & 0xf) == 1) {
	  if (errata == CACHE_INFO_ERRATA_VIA_C3_2) {
		D(bug("cpuinfo_get_cache: errata for VIA C3 processors with CPUID=691h ('Nehemiah' stepping 1)\n"));
		return 1;
	  }
	}
	break;
  }
  return 0;
}

static inline int has_cache_info_errata(struct cpuinfo *cip, int errata)
{
  switch (cpuinfo_get_vendor(cip)) {
  case CPUINFO_VENDOR_AMD:
	return has_cache_info_errata_amd(cip, errata);
  case CPUINFO_VENDOR_CENTAUR:
	return has_cache_info_errata_centaur(cip, errata);
  }
  return 0;
}

static cpuinfo_list_t x86_caches(struct cpuinfo *cip)
{
  uint32_t cpuid_level;
  cpuid(cip, 0, &cpuid_level, NULL, NULL, NULL);

  cpuinfo_list_t caches_list = NULL;
  cpuinfo_cache_descriptor_t cache_desc;

  /* On AMD, a high maximum basic leaf does not imply Intel cache
   * descriptors. Check both the extended range and TopologyExtensions. */
  const int amd = cpuinfo_get_vendor(cip) == CPUINFO_VENDOR_AMD;
  uint32_t leaf = cpuid_level >= 4 ? 4 : 0;
  if (amd) {
    uint32_t max_ext, flags;
    cpuid(cip, 0x80000000, &max_ext, NULL, NULL, NULL);
    if (max_ext >= 0x8000001d && max_ext < 0x80010000) {
      cpuid(cip, 0x80000001, NULL, NULL, &flags, NULL);
      if (flags & (1u << 22)) leaf = 0x8000001d;
    }
  }

  if (leaf) {
    int saw_L1I_cache = 0;
    /* A virtual CPU can return the same nonzero entry for every index. */
    for (unsigned index = 0; index < 64; ++index) {
      uint32_t eax, ebx, ecx;
      cpuid_count(cip, leaf, index, &eax, &ebx, &ecx, NULL);
      unsigned type = eax & 0x1f;
      if (!type) {
        if (saw_L1I_cache || (amd && caches_list)) return caches_list;
        break;
      }
      cache_desc.level = (eax >> 5) & 7;
      if (type > 3 || !cache_desc.level) break;
      cache_desc.type = type == 1 ? CPUINFO_CACHE_TYPE_DATA :
                        type == 2 ? CPUINFO_CACHE_TYPE_CODE : CPUINFO_CACHE_TYPE_UNIFIED;
      uint32_t ways = 1 + ((ebx >> 22) & 0x3ff);
      uint32_t partitions = 1 + ((ebx >> 12) & 0x3ff);
      uint32_t line = 1 + (ebx & 0xfff);
      uint64_t sets = 1ULL + ecx;
      uint64_t stride = (uint64_t)line * ways * partitions;
      if (sets > ((uint64_t)INT32_MAX * 1024) / stride) break;
      cache_desc.size = (int)(sets * stride / 1024);
      if (!cache_desc.size) break;
      cpuinfo_caches_list_insert(&cache_desc);
      caches_list->detail.line_size = (int)line;
      caches_list->detail.ways = (int)ways;
      if (cache_desc.type == CPUINFO_CACHE_TYPE_CODE && cache_desc.level == 1)
        saw_L1I_cache = 1;
    }
    cpuinfo_list_clear(&caches_list);
  }

  if (!amd && cpuid_level >= 2) {
	int i, j, k, n;
	uint32_t regs[4];
	uint8_t *dp = (uint8_t *)regs;
	D(bug("cpuinfo_get_cache: cpuid(2)\n"));
	cpuid(cip, 2, &regs[0], NULL, NULL, NULL);
	n = regs[0] & 0xff;						// number of times to iterate
	for (i = 0; i < n; i++) {
	  cpuid(cip, 2, &regs[0], &regs[1], &regs[2], &regs[3]);
	  for (j = 0; j < 4; j++) {
		if (regs[j] & 0x80000000)
		  regs[j] = 0;
	  }
	  for (j = 1; j < 16; j++) {
		uint8_t desc = dp[j];
		for (k = 0; intel_cache_table[k].desc != 0; k++) {
		  if (intel_cache_table[k].desc == desc) {
			cache_desc.type = intel_cache_table[k].type;
			cache_desc.level = intel_cache_table[k].level;
			cache_desc.size = intel_cache_table[k].size;
			cpuinfo_caches_list_insert(&cache_desc);
			D(bug("%02x\n", desc));
			break;
		  }
		}
	  }
	}
	return caches_list;
  }

  cpuid(cip, 0x80000000, &cpuid_level, NULL, NULL, NULL);
  if ((cpuid_level & 0xffff0000) == 0x80000000 && cpuid_level >= 0x80000005) {
	uint32_t ecx, edx;
	D(bug("cpuinfo_get_cache: cpuid(0x80000005)\n"));
	cpuid(cip, 0x80000005, NULL, NULL, &ecx, &edx);
	cache_desc.level = 1;
	cache_desc.type = CPUINFO_CACHE_TYPE_CODE;
	cache_desc.size = (edx >> 24) & 0xff;
	if (cache_desc.size) cpuinfo_caches_list_insert(&cache_desc);
	cache_desc.level = 1;
	cache_desc.type = CPUINFO_CACHE_TYPE_DATA;
	cache_desc.size = (ecx >> 24) & 0xff;
	if (cache_desc.size) cpuinfo_caches_list_insert(&cache_desc);
	if (cpuid_level >= 0x80000006) {
	  D(bug("cpuinfo_get_cache: cpuid(0x80000006)\n"));
	  cpuid(cip, 0x80000006, NULL, NULL, &ecx, NULL);
	  if (has_cache_info_errata(cip, CACHE_INFO_ERRATA_VIA_C3_1)) {
		if (((ecx >> 16) & 0xffff) != 0) {
		  cache_desc.level = 2;
		  cache_desc.type = CPUINFO_CACHE_TYPE_UNIFIED;
		  cache_desc.size = (ecx >> 24) & 0xff;
		  cpuinfo_caches_list_insert(&cache_desc);
		}
	  }
	  else {
		if (((ecx >> 12) & 0xfffff) != 0) {
		  cache_desc.level = 2;
		  cache_desc.type = CPUINFO_CACHE_TYPE_UNIFIED;
		  cache_desc.size = (ecx >> 16) & 0xffff;
		  if (!cache_desc.size) return caches_list;
		  if (has_cache_info_errata(cip, CACHE_INFO_ERRATA_AMD_DURON))
			cache_desc.size = 64;
		  else if (has_cache_info_errata(cip, CACHE_INFO_ERRATA_VIA_C3_2)) {
			if (cache_desc.size == 65)
			  cache_desc.size = 64;
		  }
		  cpuinfo_caches_list_insert(&cache_desc);
		}
	  }
	}
	return caches_list;
  }

  return NULL;
}

cpuinfo_list_t cpuinfo_arch_get_caches(cpuinfo_t *cip)
{
#ifdef __linux__
    int cpu = sched_getcpu();
#endif
    cpuinfo_list_t list = x86_caches(cip);
#ifdef __linux__
    if (list && cpu >= 0 && cpu == sched_getcpu())
        cpuinfo_linux_match_caches(list, cpu);
#endif
    return list;
}

static int bsf_clobbers_eflags(void)
{
  int mismatch = 0;
  int g_ZF, g_CF, g_OF, g_SF, value;
  for (g_ZF = 0; g_ZF <= 1; g_ZF++) {
	for (g_CF = 0; g_CF <= 1; g_CF++) {
	  for (g_OF = 0; g_OF <= 1; g_OF++) {
		for (g_SF = 0; g_SF <= 1; g_SF++) {
		  for (value = -1; value <= 1; value++) {
			unsigned long flags = (g_SF << 7) | (g_OF << 11) | (g_ZF << 6) | g_CF;
			unsigned long tmp = value;
			/* Leave the System V red zone intact, including at -O0. */
            __asm__ volatile (
#ifdef __x86_64__
                "lea -128(%%rsp), %%rsp; "
#endif
                "pushf; push %0; popf; bsf %1,%1; pushf; pop %0; popf; "
#ifdef __x86_64__
                "lea 128(%%rsp), %%rsp; "
#endif
                : "+r" (flags), "+r" (tmp) : : "cc", "memory");
            int OF = (flags >> 11) & 1;
			int SF = (flags >>  7) & 1;
			int ZF = (flags >>  6) & 1;
			int CF = flags & 1;
			int r_ZF = (value == 0);
			if (ZF != r_ZF || SF != g_SF || OF != g_OF || CF != g_CF)
				mismatch = 1;
		  }
		}
	  }
	}
  }
  return mismatch;
}

// Returns features table
uint32_t *cpuinfo_arch_feature_table(struct cpuinfo *cip, int feature)
{
  switch (feature & CPUINFO_FEATURE_ARCH) {
  case CPUINFO_FEATURE_COMMON:
	return cip->features;
  case CPUINFO_FEATURE_X86:
	return ((x86_cpuinfo_t *)(cip->opaque))->features;
  }
  return NULL;
}

#define feature_get_bit(NAME) cpuinfo_feature_get_bit(cip, CPUINFO_FEATURE_X86_##NAME)
#define feature_set_bit(NAME) cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_X86_##NAME)

// Returns 1 if CPU supports the specified feature
int cpuinfo_arch_has_feature(struct cpuinfo *cip, unsigned long feature)
{
  if (!cpuinfo_feature_get_bit(cip, CPUINFO_FEATURE_X86)) {
#if defined __linux__
	struct utsname un = {0};
#endif
	cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_X86);
	if(cpuinfo_has_ac())
	    feature_set_bit(AC);
	if(cpuinfo_has_cpuid(cip)) {
	    feature_set_bit(CPUID);
    
	    uint32_t eax = 0, ecx = 0, edx = 0;
	    cpuid(cip, 1, NULL, NULL, &ecx, &edx);
	    if (edx & (1 << 0))
		feature_set_bit(FPU);
	    if (edx & (1 << 1))
		feature_set_bit(VME);
	    if (edx & (1 << 2))
		feature_set_bit(DE);
	    if (edx & (1 << 3))
		feature_set_bit(PSE);
	    if (edx & (1 << 4))
		feature_set_bit(TSC);
	    if (edx & (1 << 5))
		feature_set_bit(MSR);
	    if (edx & (1 << 6))
		feature_set_bit(PAE);
	    if (edx & (1 << 7))
		feature_set_bit(MCE);
	    if (edx & (1 << 8))
		feature_set_bit(CX8);
	    if (edx & (1 << 9))
		feature_set_bit(APIC);
	    if (edx & (1 << 11))
		feature_set_bit(SEP);
	    if (edx & (1 << 12))
		feature_set_bit(MTRR);
	    if (edx & (1 << 13))
		feature_set_bit(PGE);
	    if (edx & (1 << 14))
		feature_set_bit(MCA);
	    if (edx & (1 << 15))
		feature_set_bit(CMOV);
	    if (edx & (1 << 16))
		feature_set_bit(PAT);
	    if (edx & (1 << 17))
		feature_set_bit(PSE_36);
	    if (edx & (1 << 18))
		feature_set_bit(PSN);
	    if (edx & (1 << 19))
		feature_set_bit(CLFLUSH);
	    if (edx & (1 << 21))
		feature_set_bit(DS);
	    if (edx & (1 << 22))
		feature_set_bit(ACPI);
	    if (edx & (1 << 23))
		feature_set_bit(MMX);
	    if (edx & (1 << 24))
		feature_set_bit(FXSR);
	    if (edx & (1 << 25))
		feature_set_bit(SSE);
	    if (edx & (1 << 26))
		feature_set_bit(SSE2);
	    if (edx & (1 << 27))
		feature_set_bit(SS);
	    if (edx & (1 << 28))
		feature_set_bit(HTT);	
	    if (edx & (1 << 29))
		feature_set_bit(TM);
	    if (edx & (1 << 30))
		feature_set_bit(IA64);
	    if (edx & (1u << 31))
		feature_set_bit(PBE);	

	    if (ecx & (1 << 0))
		feature_set_bit(SSE3);
	    if (ecx & (1 << 1))
		feature_set_bit(PCLMULQDQ);
	    if (ecx & (1 << 2))
		feature_set_bit(DTES64);
	    if (ecx & (1 << 3))
		feature_set_bit(MONITOR);
	    if (ecx & (1 << 4))
		feature_set_bit(DS_CPL);
	    if (ecx & (1 << 5))
		feature_set_bit(VMX);
	    if (ecx & (1 << 6))
		feature_set_bit(SMX);
	    if (ecx & (1 << 7))
		feature_set_bit(EIST);
	    if (ecx & (1 << 8))
		feature_set_bit(TM2);
	    if (ecx & (1 << 9))
		feature_set_bit(SSSE3);
	    if (ecx & (1 << 10))
		feature_set_bit(CNXT_ID);
	    if (ecx & (1 << 12))
		feature_set_bit(FMA);
	    if (ecx & (1 << 13))
		feature_set_bit(CX16);
	    if (ecx & (1 << 14))
		feature_set_bit(XTPR);
	    if (ecx & (1 << 15))
		feature_set_bit(PDCM);
	    if (ecx & (1 << 17))
		feature_set_bit(PCID);
	    if (ecx & (1 << 18))
		feature_set_bit(DCA);
	    if (ecx & (1 << 19))
		feature_set_bit(SSE4_1);
	    if (ecx & (1 << 20))
		feature_set_bit(SSE4_2);
	    if (ecx & (1 << 21))
		feature_set_bit(X2APIC);
	    if (ecx & (1 << 22))
		feature_set_bit(MOVBE);
	    if (ecx & (1 << 23))
		feature_set_bit(POPCNT);
	    if (ecx & (1 << 24))
		feature_set_bit(TSC_DEADLINE);
	    if (ecx & (1 << 25))
		feature_set_bit(AES);
	    if (ecx & (1 << 26))
		feature_set_bit(XSAVE);
	    if (ecx & (1 << 27))
		feature_set_bit(OSXSAVE);
	    if (ecx & (1 << 28))
		feature_set_bit(AVX);
	    if (ecx & (1 << 29))
		feature_set_bit(F16C);
	    if (ecx & (1u << 31))
		feature_set_bit(HYPERVISOR);

	    if (cpuid_max(cip) >= 7) {
                uint32_t ebx;
                cpuid(cip, 7, &eax, &ebx, &ecx, &edx);
                if (ebx & (1u << 3)) feature_set_bit(BMI1);
                if (ebx & (1u << 5)) feature_set_bit(AVX2);
                if (ebx & (1u << 8)) feature_set_bit(BMI2);
                if (ebx & (1u << 16)) feature_set_bit(AVX512F);
                if (ebx & (1u << 17)) feature_set_bit(AVX512DQ);
                if (ebx & (1u << 28)) feature_set_bit(AVX512CD);
                if (ebx & (1u << 30)) feature_set_bit(AVX512BW);
                if (ebx & (1u << 31)) feature_set_bit(AVX512VL);
                if (ecx & (1u << 1)) feature_set_bit(AVX512VBMI);
                if (edx & (1u << 22)) feature_set_bit(AMX_BF16);
                if (edx & (1u << 24)) feature_set_bit(AMX_TILE);
                if (edx & (1u << 25)) feature_set_bit(AMX_INT8);
                if (eax >= 1) {
                    cpuid_count(cip, 7, 1, NULL, NULL, NULL, &edx);
                    if (edx & (1u << 19)) feature_set_bit(AVX10);
                }
            }
                cpuid(cip, 0x80000000, &eax, NULL, NULL, NULL);
	    if ((eax & 0xffff0000) == 0x80000000 && eax >= 0x80000001) {
		cpuid(cip, 0x80000001, NULL, NULL, &ecx, &edx);
                if (edx & (1u << 11)) feature_set_bit(SYSCALL);
		if (ecx & (1 << 0))
		    feature_set_bit(LAHF64);
		if (ecx & (1 << 1))
		    feature_set_bit(CMP_LEGACY);
		if (ecx & (1 << 2))
		    feature_set_bit(SVM);
		if (ecx & (1 << 3))
		    feature_set_bit(EXTAPIC);
		if (ecx & (1 << 4))
		    feature_set_bit(CR8_LEGACY);
		if (ecx & (1 << 5))
		    feature_set_bit(ABM);
		if (ecx & (1 << 6))
		    feature_set_bit(SSE4A);
		if (ecx & (1 << 7))
		    feature_set_bit(MISALIGNSSE);
		if (ecx & (1 << 8))
		    feature_set_bit(3DNOW_PREFETCH);
		if (ecx & (1 << 9))
		    feature_set_bit(OSVW);
		if (ecx & (1 << 10))
		    feature_set_bit(IBS);
		if (ecx & (1 << 11))
		    feature_set_bit(SSE5);
		if (ecx & (1 << 12))
		    feature_set_bit(SKINIT);
		if (ecx & (1 << 13))
		    feature_set_bit(WDT);
		if (ecx & (1 << 15))
		    feature_set_bit(LWP);
		if (ecx & (1 << 16))
		    feature_set_bit(FMA4);
		if (ecx & (1 << 19))
		    feature_set_bit(NODEID_MSR);
		if (ecx & (1 << 21))
		    feature_set_bit(TBM);
		if (ecx & (1 << 22))
		    feature_set_bit(TOPOEXT);

		if (edx & (1 << 20))
		    feature_set_bit(NX);
		// XXX not sure they are the same MMX extensions...
		if (cpuinfo_get_vendor(cip) == CPUINFO_VENDOR_AMD && (edx & (1 << 22)))
		    feature_set_bit(MMX_EXT);
		if (cpuinfo_get_vendor(cip) == CPUINFO_VENDOR_CYRIX && (edx & (1 << 24)))
		    feature_set_bit(MMX_EXT);
		if (edx & (1 << 25))
		    feature_set_bit(FFXSR);
		if (edx & (1 << 26))
		    feature_set_bit(PAGE1GB);		
		if (edx & (1 << 27))
		    feature_set_bit(RDTSCP);
		if (edx & (1 << 29))
		    feature_set_bit(LM);
		if (edx & (1 << 30))
		    feature_set_bit(3DNOW_EXT);
		if (edx & (1u << 31))
		    feature_set_bit(3DNOW);
	    }
	}

	if (bsf_clobbers_eflags())
	  feature_set_bit(BSFCC);

	/*
	 * FIXME: checking size_t size is lame and will be dependent on build,
	 * 	  is there any way to check EFER.LMA from userspace perhaps?
	 */
#if defined __linux__
	uname(&un);
	/* don't really know what identifier is used on other platforms.. */
	if (feature_get_bit(LM) && !strcmp(un.machine, "x86_64"))
#else
	if (feature_get_bit(LM)	&& sizeof(size_t) == 8)
#endif
	  cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_64BIT);

	if (feature_get_bit(MMX) ||
		feature_get_bit(MMX_EXT) ||
		feature_get_bit(3DNOW) ||
		feature_get_bit(3DNOW_EXT) ||
		feature_get_bit(SSE) ||
		feature_get_bit(SSE2) ||
		feature_get_bit(SSE3) ||
		feature_get_bit(SSSE3) ||
		feature_get_bit(SSE4A) ||
		feature_get_bit(SSE4_1) ||
		feature_get_bit(SSE4_2) ||
		feature_get_bit(SSE5))
	  cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_SIMD);

	if (feature_get_bit(POPCNT))
	  cpuinfo_feature_set_bit(cip, CPUINFO_FEATURE_POPCOUNT);
  }

  return cpuinfo_feature_get_bit(cip, feature);
}

#define HAS(id) cpuinfo_has_feature(cip, CPUINFO_FEATURE_X86_##id)

static const char *vector_state_reason(unsigned mask, uint32_t low)
{
    if ((low & 0x6) != 0x6) return "xcr0_xmm_ymm_disabled";
    return (low & mask) == mask ? NULL : "xcr0_opmask_zmm_disabled";
}

const char *cpuinfo_feature_reason(cpuinfo_t *cip, int feature)
{
    if (!cpuinfo_has_feature(cip, feature)) return "not_advertised";
    unsigned mask;
    switch (feature) {
    case CPUINFO_FEATURE_X86_AMX_TILE:
    case CPUINFO_FEATURE_X86_AMX_BF16:
    case CPUINFO_FEATURE_X86_AMX_INT8:
        /* XCR0 alone cannot establish tile data permission. */
        return "thread_permission_unverified";
    case CPUINFO_FEATURE_X86_XSAVE:
        return HAS(OSXSAVE) ? NULL : "missing_osxsave";
    case CPUINFO_FEATURE_X86_AVX:
    case CPUINFO_FEATURE_X86_AVX2:
    case CPUINFO_FEATURE_X86_F16C:
    case CPUINFO_FEATURE_X86_FMA:
    case CPUINFO_FEATURE_X86_FMA4:
        mask = 0x6; /* XMM, YMM */
        break;
    case CPUINFO_FEATURE_X86_AVX512DQ:
    case CPUINFO_FEATURE_X86_AVX512BW:
    case CPUINFO_FEATURE_X86_AVX512VL:
    case CPUINFO_FEATURE_X86_AVX512CD:
    case CPUINFO_FEATURE_X86_AVX512VBMI:
        if (!HAS(AVX512F)) return "missing_avx512f";
        /* fall through */
    case CPUINFO_FEATURE_X86_AVX512F:
    case CPUINFO_FEATURE_X86_AVX10:
        mask = 0xe6; /* XMM, YMM, opmask and ZMM */
        break;
    default:
        return NULL;
    }
    if (!HAS(AVX)) return "missing_avx";
    if (!HAS(XSAVE)) return "missing_xsave";
    if (!HAS(OSXSAVE)) return "missing_osxsave";
    /* XCR0 is execution state, not cacheable CPUID data. */
    uint32_t low, high;
    __asm__ volatile ("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
    return vector_state_reason(mask, low);
}

const char *cpuinfo_get_isa_level(cpuinfo_t *cip)
{
    if (!cpuinfo_has_feature(cip, CPUINFO_FEATURE_64BIT) ||
        !HAS(CMOV) || !HAS(CX8) || !HAS(FPU) || !HAS(FXSR) ||
        !HAS(MMX) || !HAS(SSE) || !HAS(SSE2) || !HAS(SYSCALL)) return NULL;
    if (!HAS(CX16) || !HAS(LAHF64) || !HAS(POPCNT) || !HAS(SSE3) ||
        !HAS(SSSE3) || !HAS(SSE4_1) || !HAS(SSE4_2)) return "x86-64-v1";
    if (!cpuinfo_can_use_feature(cip, CPUINFO_FEATURE_X86_AVX2) ||
        !HAS(BMI1) || !HAS(BMI2) || !HAS(F16C) || !HAS(FMA) ||
        !HAS(ABM) || !HAS(MOVBE)) return "x86-64-v2";
    if (!cpuinfo_can_use_feature(cip, CPUINFO_FEATURE_X86_AVX512F) ||
        !HAS(AVX512BW) || !HAS(AVX512CD) || !HAS(AVX512DQ) ||
        !HAS(AVX512VL)) return "x86-64-v3";
    return "x86-64-v4";
}

const char *cpuinfo_get_microarchitecture(cpuinfo_t *cip)
{
    if (!cip || !cpuinfo_has_cpuid(cip)) return NULL;
    uint32_t sig;
    cpuid(cip, 1, &sig, NULL, NULL, NULL);
    return cpuinfo_decode_x86(cpuinfo_get_vendor(cip), sig);
}
