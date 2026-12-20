// SPDX-License-Identifier: LGPL-2.1-or-later
/* Pure ID decoders, also exercised on hosts of a different architecture.
 * Unknown IDs stay unknown. Never infer instruction support from a name.
 * Reference: Linux arch/x86/include/asm/intel-family.h and the Zen
 * generation ranges in arch/x86/kernel/cpu/amd.c. */
#ifndef CPUINFO_UARCH_H
#define CPUINFO_UARCH_H
#include <stdint.h>
#include <string.h>
#include "cpuinfo.h"

static inline const char *cpuinfo_decode_x86(int vendor, uint32_t signature)
{
    unsigned family = (signature >> 8) & 15;
    unsigned model = (signature >> 4) & 15;
    if (family == 6 || family == 15)
        model |= (signature >> 12) & 0xf0;
    if (family == 15)
        family += (signature >> 20) & 255;

    if (vendor == CPUINFO_VENDOR_INTEL) {
        if (family == 18) {
            if (model == 1 || model == 3) return "Nova Lake";
            if (model == 6 || model == 7 || model == 9 || model == 10) return "Razor Lake";
        }
        if (family == 19 && model == 1) return "Diamond Rapids";
        if (family == 19 && model == 8) return "Coral Rapids";
        if (family != 6) return NULL;
        /* Shared model IDs don't reliably distinguish individual products. */
        static const char *const core[256] = {
            [0x01]="Pentium Pro", [0x03]="Klamath", [0x05]="Deschutes",
            [0x0b]="Tualatin", [0x0d]="Dothan", [0x0e]="Yonah",
            [0x0f]="Merom", [0x16]="Merom", [0x17]="Penryn", [0x1d]="Dunnington",
            [0x1a]="Nehalem", [0x1e]="Nehalem", [0x1f]="Nehalem", [0x2e]="Nehalem",
            [0x25]="Westmere", [0x2c]="Westmere", [0x2f]="Westmere",
            [0x2a]="Sandy Bridge", [0x2d]="Sandy Bridge",
            [0x3a]="Ivy Bridge", [0x3e]="Ivy Bridge",
            [0x3c]="Haswell", [0x3f]="Haswell", [0x45]="Haswell", [0x46]="Haswell",
            [0x3d]="Broadwell", [0x47]="Broadwell", [0x4f]="Broadwell", [0x56]="Broadwell",
            [0x4e]="Skylake", [0x5e]="Skylake",
            [0x55]="Skylake/Cascade Lake/Cooper Lake",
            [0x8e]="Kaby Lake/Coffee Lake", [0x9e]="Kaby Lake/Coffee Lake",
            [0xa5]="Comet Lake", [0xa6]="Comet Lake", [0x66]="Cannon Lake",
            [0x6a]="Ice Lake", [0x6c]="Ice Lake", [0x7d]="Ice Lake",
            [0x7e]="Ice Lake", [0x9d]="Ice Lake", [0xa7]="Rocket Lake",
            [0x8c]="Tiger Lake", [0x8d]="Tiger Lake", [0x8a]="Lakefield",
            [0x97]="Alder Lake", [0x9a]="Alder Lake", [0xd7]="Bartlett Lake",
            [0xb7]="Raptor Lake", [0xba]="Raptor Lake", [0xbf]="Raptor Lake",
            [0xaa]="Meteor Lake", [0xac]="Meteor Lake", [0xbd]="Lunar Lake",
            [0xb5]="Arrow Lake", [0xc5]="Arrow Lake", [0xc6]="Arrow Lake",
            [0xcc]="Panther Lake", [0xe5]="Panther Lake", [0xd5]="Wildcat Lake",
            [0x8f]="Sapphire Rapids", [0xcf]="Emerald Rapids",
            [0xad]="Granite Rapids", [0xae]="Granite Rapids",
            [0x1c]="Bonnell", [0x26]="Bonnell", [0x27]="Saltwell",
            [0x35]="Saltwell", [0x36]="Saltwell", [0x37]="Silvermont",
            [0x4a]="Silvermont", [0x4d]="Silvermont", [0x5a]="Silvermont",
            [0x4c]="Airmont", [0x75]="Airmont", [0x5c]="Goldmont",
            [0x5f]="Goldmont", [0x7a]="Goldmont Plus", [0x86]="Tremont",
            [0x96]="Tremont", [0x9c]="Tremont", [0xbe]="Gracemont",
            [0xaf]="Crestmont", [0xb6]="Crestmont", [0xdd]="Darkmont",
            [0x57]="Knights Landing", [0x85]="Knights Mill",
        };
        return core[model];
    }
    if (vendor != CPUINFO_VENDOR_AMD) return NULL;
    static const struct {
        uint8_t family, first, last;
        const char *name;
    } amd[] = {
        {0x17, 0x00, 0x2f, "Zen"},   {0x17, 0x50, 0x5f, "Zen"},
        {0x17, 0x30, 0x4f, "Zen 2"}, {0x17, 0x60, 0x7f, "Zen 2"},
        {0x17, 0x90, 0x91, "Zen 2"}, {0x17, 0xa0, 0xaf, "Zen 2"},
        {0x19, 0x00, 0x0f, "Zen 3"}, {0x19, 0x20, 0x5f, "Zen 3"},
        {0x19, 0x10, 0x1f, "Zen 4"}, {0x19, 0x60, 0xaf, "Zen 4"},
        {0x1a, 0x00, 0x2f, "Zen 5"}, {0x1a, 0x40, 0x4f, "Zen 5"},
        {0x1a, 0x60, 0x7f, "Zen 5"}, {0x1a, 0xd0, 0xd7, "Zen 5"},
        {0x1a, 0x50, 0x5f, "Zen 6"}, {0x1a, 0x80, 0xaf, "Zen 6"},
        {0x1a, 0xc0, 0xcf, "Zen 6"}, {0x1a, 0xd8, 0xef, "Zen 6"},
    };
    for (size_t i = 0; i < sizeof(amd) / sizeof(*amd); ++i)
        if (family == amd[i].family && model >= amd[i].first && model <= amd[i].last)
            return amd[i].name;
    return NULL;
}

/* Linux arch/{arm,arm64}/include/asm/cputype.h. Ignore variant and revision. */
static inline const char *cpuinfo_decode_midr(uint32_t midr)
{
    unsigned part = (midr >> 4) & 0xfff;
    switch (midr >> 24) {
    case 0x41:
        switch (part) {
        case 0xc05: return "Cortex-A5";
        case 0xc07: return "Cortex-A7";
        case 0xc08: return "Cortex-A8";
        case 0xc09: return "Cortex-A9";
        case 0xc0d: return "Cortex-A12";
        case 0xc0e: return "Cortex-A17";
        case 0xc0f: return "Cortex-A15";
        case 0xd03: return "Cortex-A53";
        case 0xd04: return "Cortex-A35";
        case 0xd05: return "Cortex-A55";
        case 0xd07: return "Cortex-A57";
        case 0xd08: return "Cortex-A72";
        case 0xd09: return "Cortex-A73";
        case 0xd0a: return "Cortex-A75";
        case 0xd0b: return "Cortex-A76";
        case 0xd0c: return "Neoverse N1";
        case 0xd0d: return "Cortex-A77";
        case 0xd0e: return "Cortex-A76AE";
        case 0xd40: return "Neoverse V1";
        case 0xd41: return "Cortex-A78";
        case 0xd42: return "Cortex-A78AE";
        case 0xd44: return "Cortex-X1";
        case 0xd46: return "Cortex-A510";
        case 0xd47: return "Cortex-A710";
        case 0xd48: return "Cortex-X2";
        case 0xd49: return "Neoverse N2";
        case 0xd4b: return "Cortex-A78C";
        case 0xd4c: return "Cortex-X1C";
        case 0xd4d: return "Cortex-A715";
        case 0xd4e: return "Cortex-X3";
        case 0xd4f: return "Neoverse V2";
        case 0xd80: return "Cortex-A520";
        case 0xd81: return "Cortex-A720";
        case 0xd82: return "Cortex-X4";
        case 0xd83: return "Neoverse V3AE";
        case 0xd84: return "Neoverse V3";
        case 0xd85: return "Cortex-X925";
        case 0xd87: return "Cortex-A725";
        case 0xd88: return "Cortex-A520AE";
        case 0xd89: return "Cortex-A720AE";
        case 0xd8e: return "Neoverse N3";
        }
        break;
    case 0x43:
        if (part >= 0xa1 && part <= 0xa3) return "ThunderX";
        if (part == 0xaf) return "ThunderX2";
        break;
    case 0x51:
        if (part == 1) return "Oryon X1";
        break;
    case 0x61:
        switch (part) {
        case 0x22: case 0x24: case 0x28: return "Icestorm";
        case 0x23: case 0x25: case 0x29: return "Firestorm";
        case 0x32: case 0x34: case 0x38: return "Blizzard";
        case 0x33: case 0x35: case 0x39: return "Avalanche";
        }
        break;
    case 0xc0:
        if (part == 0xac3) return "Ampere-1";
        if (part == 0xac4) return "Ampere-1A";
        break;
    }
    return NULL;
}

/* Linux arch/powerpc/include/asm/reg.h and arch/loongarch/include/asm/cpu.h. */
static inline const char *cpuinfo_decode_pvr(uint32_t pvr)
{
    switch (pvr >> 16) {
    case 0x3e: return "POWER6";
    case 0x3f: return "POWER7";
    case 0x4a: return "POWER7+";
    case 0x4b: case 0x4c: case 0x4d: return "POWER8";
    case 0x4e: return "POWER9";
    case 0x80: return "POWER10";
    case 0x82: return "POWER11";
    case 0x83: return "POWER12";
    default: return NULL;
    }
}

static inline const char *cpuinfo_decode_loongarch(uint32_t prid)
{
    if (((prid >> 16) & 255) != 0x14) return NULL;
    switch ((prid >> 12) & 15) {
    case 8: return "LA132";
    case 10: return "LA264";
    case 11: return "LA364";
    case 12: return "LA464";
    case 13: return "LA664";
    default: return NULL;
    }
}

/* Linux Documentation/devicetree/bindings/riscv/cpus.yaml. Match only the
 * most specific compatible string, never a generic ISA or vendor alone. */
static inline const char *cpuinfo_decode_riscv(const char *compatible)
{
    static const struct { const char *id, *name; } cores[] = {
        {"sifive,e51", "SiFive E51"}, {"sifive,e71", "SiFive E71"},
        {"sifive,u54", "SiFive U54"}, {"sifive,u54-mc", "SiFive U54"},
        {"sifive,u74", "SiFive U74"}, {"sifive,u74-mc", "SiFive U74"},
        {"sifive,p550", "SiFive P550"}, {"sifive,x280", "SiFive X280"},
        {"thead,c906", "T-Head C906"}, {"thead,c908", "T-Head C908"},
        {"thead,c910", "T-Head C910"}, {"thead,c920", "T-Head C920"},
        {"spacemit,x60", "SpacemiT X60"}, {"spacemit,x100", "SpacemiT X100"},
    };
    if (compatible)
        for (size_t i = 0; i < sizeof(cores) / sizeof(*cores); ++i)
            if (!strcmp(compatible, cores[i].id)) return cores[i].name;
    return NULL;
}
#endif
