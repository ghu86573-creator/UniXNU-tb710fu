// SPDX-License-Identifier: BSD-2-Clause-Patent
// TB710FU (SM8650Q-AB) USB OTG / Host driver using native AppleUSBXHCI on DWC3 (0x0a600000).
// Hardware addresses & wiring from TB710FU Ubuntu boot_a.img DTB (usb@a600000, phy@88e3000,
// pm8550b-eusb2-repeater @ SPMI 0x7fd, GIC SPI 133 -> INTID 165, SMMU SID 0x40).
// Runtime AppleUSBXHCI subclassing uses PAC-verified 427-slot vtable cloning (0/427 mismatches
// against macOS 27.3 26C5035r) with only slots 7 (getMetaClass), 292 (defaultPowerState=3),
// 419 (regRead64), 420 (regWrite32), and 421 (regWrite64 hi-lo quirk) overridden.
#include "Tb710fuOtgAbi.h"
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOInterruptController.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <kern/clock.h>
#include <kern/kalloc.h>
#include <kern/thread.h>
#include <libkern/kernel_mach_header.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSMetaClass.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>
#include <ptrauth.h>
#include <string.h>
#include <sys/errno.h>
#include <sys/sysctl.h>

extern "C" {
int armcpu_spi_attach(uint32_t intid, bool edge, void (*handler)(void *), void *context,
                      uint32_t *out_flags, uint64_t *out_token) __attribute__((weak_import));
int armcpu_spi_mask(uint32_t intid, bool mask) __attribute__((weak_import));
int tb710fu_cdc_yield_to_host(void) __attribute__((weak_import));
void tb710fu_cdc_reclaim_from_host(void) __attribute__((weak_import));
int tb710fu_cdc_hw_ready(void) __attribute__((weak_import));
int tb710fu_cdc_usb3_supply(int enable) __attribute__((weak_import));
int tb710fu_cdc_smmu_info(uint32_t *slot, uint32_t *bank) __attribute__((weak_import));
int tb710fu_cdc_repeater_boot_tune(uint8_t *t51, uint8_t *t54, uint8_t *t57) __attribute__((weak_import));
}

namespace {

constexpr uint64_t kDwc3Base = 0x0a600000ULL;
constexpr uint64_t kDwc3GlobalBase = kDwc3Base + 0xc000ULL;
constexpr uint64_t kQscratchBase = kDwc3Base + 0xf8800ULL;
constexpr uint64_t kSmmuBase = 0x15000000ULL;
constexpr uint64_t kSmmuBytes = 0x100000ULL;
constexpr uint64_t kSpmiCoreBase = 0x0c400000ULL;
constexpr uint64_t kSpmiCnfgBase = 0x0c42d000ULL;
constexpr uint64_t kSpmiObsBase  = 0x0c440000ULL;
constexpr uint64_t kSpmiChnBase  = 0x0c500000ULL;
constexpr uint64_t kGccEusb2Bcr  = 0x00112000ULL;
constexpr uint64_t kEusb2PhyBase = 0x088e3000ULL;
constexpr uint32_t kUsbIrq = 133u + 32u; // GIC SPI 133 -> INTID 165
constexpr uint32_t kUsbSid = 0x40u;
// /arm-io translates intc's 0x100000 offset through its 0x17000000 range.
constexpr uint64_t kGicDistributor = 0x17100000ULL;

constexpr uint32_t kCbSctlr = 0x000u;
constexpr uint32_t kCbTtbr0 = 0x020u;
constexpr uint32_t kCbTtbr1 = 0x028u;
constexpr uint32_t kCbTcr = 0x030u;
constexpr uint32_t kCbTcr2 = 0x010u;
constexpr uint32_t kCbMair0 = 0x038u;
constexpr uint32_t kCbMair1 = 0x03cu;
constexpr uint32_t kCbFsr = 0x058u;
constexpr uint32_t kCbTlbiAsid = 0x610u;
constexpr uint32_t kCbTlbSync = 0x7f0u;
constexpr uint32_t kCbTlbStatus = 0x7f4u;

enum OtgRole : int {
    kRoleDevice = 0,
    kRoleHost = 1,
    kRoleBlocked = 2,
};

struct MmioRegion {
    IOMemoryMap *map;
    volatile uint32_t *va;
};

void barrier() { __asm__ volatile("dsb sy" ::: "memory"); }

bool mapMmio(MmioRegion &r, uint64_t pa, uint64_t bytes)
{
    IODeviceMemory *d = IODeviceMemory::withRange(pa, bytes);
    r.map = d ? d->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    OSSafeReleaseNULL(d);
    r.va = r.map ? reinterpret_cast<volatile uint32_t *>(r.map->getVirtualAddress()) : nullptr;
    return r.va != nullptr;
}

void unmapMmio(MmioRegion &r)
{
    if (r.map) {
        r.map->release();
        r.map = nullptr;
    }
    r.va = nullptr;
}

// ---------------------------------------------------------------------------
// PM8550B eUSB2 Repeater (SPMI SID 7, 0xfd00) host/device mode switch
// ---------------------------------------------------------------------------
bool spmiWait(volatile uint32_t *reg)
{
    for (unsigned i = 0; i < 1000; ++i) {
        const uint32_t st = reg[0x8 / 4];
        if (st & 1u) {
            return (st & 0x1eu) == 0;
        }
        IODelay(10);
    }
    return false;
}

bool spmiWriteByte(volatile uint32_t *chn, uint8_t off, uint8_t val)
{
    chn[0x10 / 4] = val;
    barrier();
    chn[0x0 / 4] = (0u << 27) | (static_cast<uint32_t>(off) << 4); // EXT_WRITEL, 1 byte
    barrier();
    return spmiWait(chn);
}

static bool spmiReadByte(volatile uint32_t *obsApid, uint8_t off, uint8_t &out)
{
    obsApid[0x0 / 4] = (1u << 27) | (static_cast<uint32_t>(off) << 4); // EXT_READL, 1 byte
    barrier();
    if (!spmiWait(obsApid)) return false;
    out = static_cast<uint8_t>(obsApid[0x18 / 4] & 0xffu);
    return true;
}

struct Eusb2MaskWrite {
    uint16_t off;
    uint8_t mask;
    uint8_t val;
};

// Matches Lenovo TB710FU phy-msm-snps-eusb2.ko msm_eusb2_phy_init (38.4 MHz refclk, 0x58=0x02).
static constexpr Eusb2MaskWrite kEusb2PhyInit38p4M[] = {
    {0x094, 0x02, 0x02}, {0x050, 0x02, 0x02}, {0x054, 0x09, 0x09},
    {0x130, 0x04, 0x04}, {0x098, 0x40, 0x00}, {0x0b8, 0x01, 0x01},
    {0x054, 0x70, 0x40}, {0x05c, 0xff, 0xc8}, {0x060, 0xff, 0x00},
    {0x058, 0xfe, 0x02}, {0x068, 0xfc, 0x20}, {0x068, 0x03, 0x01},
    {0x06c, 0x1f, 0x10}, {0x070, 0x07, 0x00}, {0x06c, 0xc0, 0x40},
    {0x064, 0x10, 0x10}, {0x07c, 0x07, 0x00}, {0x07c, 0x60, 0x40},
    {0x07c, 0x18, 0x08}, {0x078, 0x38, 0x18}, {0x078, 0xc0, 0x00},
    {0x064, 0x0c, 0x0c}, {0x03c, 0x01, 0x01}, {0x054, 0x02, 0x02},
    {0x054, 0x04, 0x00}, {0x050, 0x02, 0x00}, {0x064, 0x08, 0x00},
    {0x094, 0x02, 0x00},
};

static void reinitSnpsEusb2Phy()
{
    MmioRegion bcr = {}, phy = {};
    if (mapMmio(bcr, kGccEusb2Bcr, 0x1000) && mapMmio(phy, kEusb2PhyBase, 0x1000)) {
        bcr.va[0] = bcr.va[0] | 1u;
        barrier();
        IODelay(150);
        bcr.va[0] = bcr.va[0] & ~1u;
        barrier();
        IODelay(20);
        for (const auto &e : kEusb2PhyInit38p4M) {
            const uint32_t cur = phy.va[e.off / 4u];
            phy.va[e.off / 4u] = (cur & ~static_cast<uint32_t>(e.mask)) |
                                 (static_cast<uint32_t>(e.val) & static_cast<uint32_t>(e.mask));
            barrier();
        }
        IODelay(1500);
    }
    unmapMmio(phy);
    unmapMmio(bcr);
}

bool repeaterSetHostMode(bool host)
{
    MmioRegion core = {}, cnfg = {}, chn = {}, obs = {};
    if (!mapMmio(core, kSpmiCoreBase, 0x3000) || !mapMmio(cnfg, kSpmiCnfgBase, 0x2000)) {
        unmapMmio(core);
        unmapMmio(cnfg);
        return false;
    }
    int apid = -1;
    const uint32_t count = core.va[0x4 / 4] & 0x7ffu;
    for (uint32_t i = 0; i < count && i < 1024; ++i) {
        const uint32_t m = core.va[(0x2000 + 4 * i) / 4];
        if (((m >> 8) & 0xfffu) != 0x7fdu) continue;
        const int owner = static_cast<int>(cnfg.va[i] & 7u);
        if (apid < 0 || owner == 0) apid = static_cast<int>(i);
    }
    bool ok = false;
    if (apid >= 0 && mapMmio(chn, kSpmiChnBase + 0x1000ULL * static_cast<uint64_t>(apid), 0x1000)) {
        const uint64_t obsBytes = 0x20ULL * (static_cast<uint64_t>(apid) + 1ULL);
        volatile uint32_t *obsApid = nullptr;
        if (mapMmio(obs, kSpmiObsBase, (obsBytes < 0x1000ULL) ? 0x1000ULL : obsBytes)) {
            obsApid = obs.va + (0x20u * static_cast<uint32_t>(apid)) / 4u;
        }

        static bool gLoggedPreRepeater = false;
        if (!gLoggedPreRepeater && obsApid) {
            uint8_t pre[12] = {};
            for (unsigned r = 0; r < 12u; ++r) {
                (void)spmiReadByte(obsApid, static_cast<uint8_t>(0x50u + r), pre[r]);
            }
            gLoggedPreRepeater = true;
            printf("TB710FU OTG: PM8550B boot tune[50..5b]=%02x.%02x.%02x.%02x.%02x.%02x.%02x.%02x.%02x.%02x.%02x.%02x\n",
                   pre[0], pre[1], pre[2], pre[3], pre[4], pre[5],
                   pre[6], pre[7], pre[8], pre[9], pre[10], pre[11]);
        }

        // Lenovo TB710FU factory DTBO (qcom,eusb2-repeater@fd00) defines ZERO qcom,param-override-seq
        // and ZERO qcom,param-override-seq-host: all 12 override registers 0x50..0x5b must be 0x00 in
        // Host mode so PM8550B uses its genuine internal OTP fuse calibration (Silicium UEFI pre-wrote
        // phone overrides 08/03/05 before XNU booted, causing 2-hop USB2 Hub RX squelch/CRC errors).
        const uint8_t force = host ? (1u << 6) : 0u; // F_CLK_19P2M_EN / V_CLK_19P2M_EN
        (void)spmiWriteByte(chn.va, 0x46u, 0x00u);
        IODelay(100);
        ok = spmiWriteByte(chn.va, 0x46u, 0x80u);
        for (uint8_t reg = 0x50u; reg <= 0x5bu && ok; ++reg) {
            uint8_t val = 0x00u;
            if (!host) {
                if (reg == 0x51u) val = 0x08u;
                else if (reg == 0x54u) val = 0x03u;
                else if (reg == 0x57u) val = 0x05u;
            }
            ok = spmiWriteByte(chn.va, reg, val);
        }
        ok = ok &&
             spmiWriteByte(chn.va, 0xe8u, force) &&
             spmiWriteByte(chn.va, 0xedu, force);

        uint8_t rptrSt = 0u, rd51 = 0xffu, rd54 = 0xffu, rd57 = 0xffu;
        if (obsApid) {
            for (unsigned p = 0; p < 50u; ++p) {
                if (spmiReadByte(obsApid, 0x08u, rptrSt) && (rptrSt & 0x80u) != 0u) break;
                IODelay(20);
            }
            (void)spmiReadByte(obsApid, 0x51u, rd51);
            (void)spmiReadByte(obsApid, 0x54u, rd54);
            (void)spmiReadByte(obsApid, 0x57u, rd57);
        }
        reinitSnpsEusb2Phy();
        printf("TB710FU OTG: PM8550B+eUSB2 host=%u force=%02x st=%02x tune=%02x/%02x/%02x ok=%u\n",
               host ? 1u : 0u, force, rptrSt, rd51, rd54, rd57, ok ? 1u : 0u);
    }
    unmapMmio(obs);
    unmapMmio(chn);
    unmapMmio(cnfg);
    unmapMmio(core);
    return ok;
}

// ---------------------------------------------------------------------------
// SMMU SID 0x40 coherent WB-ISH Stage-1 identity map for AppleUSBXHCI DMA
// (Exact v9 proven bank 62 configuration: Direct Type-C 5 Gbps U-disk & Hub DMA working)
// ---------------------------------------------------------------------------
IOBufferMemoryDescriptor *gSmmuTable = nullptr;
bool gSmmuCoherentActive = false;
bool gSmmuRestorePending = false;
uint32_t gSmmuSavedSctlr = 0;
uint32_t gSmmuSavedCbar = 0;
uint32_t gSmmuSavedCba2r = 0;
constexpr unsigned kContextRegs[] = {
    kCbTcr2, kCbTcr, kCbTtbr0, kCbTtbr0 + 4, kCbTtbr1, kCbTtbr1 + 4, kCbMair0, kCbMair1
};
constexpr unsigned kContextCount = sizeof(kContextRegs) / sizeof(kContextRegs[0]);
uint32_t gSavedContext[kContextCount] = {};
uint32_t gSmmuSlot = 0xffffffffu;
uint32_t gSmmuBank = 0xffffffffu;

bool ensureSmmuCoherent(bool enable)
{
    MmioRegion smmu = {};
    if (!mapMmio(smmu, kSmmuBase, kSmmuBytes)) return false;

    const uint32_t idr0 = smmu.va[0x20 / 4];
    const uint32_t idr1 = smmu.va[0x24 / 4];
    unsigned groups = idr0 & 0xffu;
    if (groups > 128u) groups = 128u;
    const unsigned banks = idr1 & 0xffu;
    const unsigned pages = 1u << (((idr1 >> 28) & 7u) + 1u);
    if (!groups || banks < 2u || banks > 128u || pages > 128u || (pages + banks) * 4096u > kSmmuBytes) {
        unmapMmio(smmu);
        return false;
    }

    // Locate the slot & bank CDC already claimed for SID 0x40, or find a free one.
    if (gSmmuBank == 0xffffffffu) {
        uint32_t cSlot = 0xffffffffu, cBank = 0xffffffffu;
        if (tb710fu_cdc_smmu_info && tb710fu_cdc_smmu_info(&cSlot, &cBank) && cBank < banks) {
            gSmmuSlot = cSlot;
            gSmmuBank = cBank;
        } else {
            for (unsigned i = 0; i < groups; ++i) {
                const uint32_t smr = smmu.va[(0x800 + 4 * i) / 4];
                if (!(smr & 0x80000000u)) continue;
                const uint32_t mask = (smr >> 16) & 0x7fffu;
                if (((smr ^ kUsbSid) & 0xffffu & ~mask) == 0 && (mask & kUsbSid) == 0) {
                    const uint32_t s2cr = smmu.va[(0xc00 + 4 * i) / 4];
                    if (((s2cr >> 16) & 3u) == 0u) {
                        gSmmuSlot = i;
                        gSmmuBank = s2cr & 0x7fu;
                        break;
                    }
                }
            }
        }
    }

    if (gSmmuBank == 0xffffffffu || gSmmuBank >= banks) {
        printf("TB710FU OTG: SMMU SID 0x40 bank not found\n");
        unmapMmio(smmu);
        return false;
    }

    volatile uint32_t *cb = smmu.va + (pages + gSmmuBank) * 1024u;
    if (enable) {
        if (!gSmmuTable) {
            gSmmuTable = IOBufferMemoryDescriptor::withOptions(
                static_cast<IOOptionBits>(kIODirectionInOut) | static_cast<IOOptionBits>(kIOMemoryPhysicallyContiguous),
                4096, 4096);
            if (!gSmmuTable || gSmmuTable->prepare() != kIOReturnSuccess) {
                OSSafeReleaseNULL(gSmmuTable);
                unmapMmio(smmu);
                return false;
            }
            uint64_t *table = static_cast<uint64_t *>(gSmmuTable->getBytesNoCopy());
            bzero(table, 4096);
            // 1 GiB blocks for 2..64 GiB: AF=1 (bit 10), SH=3 ISH (bits 9:8), AP=1 RW (bit 6), AttrIdx=0 (WB-RA-WA), Block=1.
            for (uint64_t i = 2; i < 64; ++i) {
                table[i] = (i << 30) | (1ULL << 10) | (3ULL << 8) | (1ULL << 6) | 1ULL;
            }
            for (uintptr_t at = reinterpret_cast<uintptr_t>(table);
                 at < reinterpret_cast<uintptr_t>(table) + 4096; at += 64) {
                __asm__ volatile("dc cvac, %0" :: "r"(at) : "memory");
            }
            barrier();
        }
        const uint64_t tablePa = gSmmuTable->getPhysicalSegment(0, nullptr, 0);
        if (!gSmmuRestorePending) {
            gSmmuSavedSctlr = cb[kCbSctlr / 4];
            if (gSmmuSavedSctlr & 1u) {
                unmapMmio(smmu);
                return false;
            }
            gSmmuSavedCbar = smmu.va[0x1000 / 4 + gSmmuBank];
            gSmmuSavedCba2r = smmu.va[0x1800 / 4 + gSmmuBank];
            for (unsigned index = 0; index < kContextCount; ++index)
                gSavedContext[index] = cb[kContextRegs[index] / 4];
            gSmmuRestorePending = true;
        }
        smmu.va[(0x1800 + 4 * gSmmuBank) / 4] = 1u;                             // CBA2R: VA64
        smmu.va[(0x1000 + 4 * gSmmuBank) / 4] = (1u << 16) | (0xfu << 12) | (2u << 8); // CBAR: S1 + S2 bypass, ISH
        cb[kCbTcr2 / 4] = 2u | (7u << 15);                                      // 40-bit PA, sign-extend
        cb[kCbTcr / 4] = 28u | (1u << 8) | (1u << 10) | (3u << 12) | (1u << 23);// T0SZ=28 (64G), WB-ISH walk, 4K, EPD1
        cb[kCbTtbr0 / 4] = static_cast<uint32_t>(tablePa);
        cb[kCbTtbr0 / 4 + 1] = static_cast<uint32_t>(tablePa >> 32);
        cb[kCbTtbr1 / 4] = 0;
        cb[kCbTtbr1 / 4 + 1] = 0;
        cb[kCbMair0 / 4] = 0xffu;                                               // Attr0: Normal WB-RA-WA
        cb[kCbMair1 / 4] = 0;
        barrier();
        cb[kCbTlbiAsid / 4] = 0;
        cb[kCbTlbSync / 4] = 0;
        barrier();
        for (unsigned i = 0; i < 1000 && (cb[kCbTlbStatus / 4] & 1u); ++i) IODelay(10);
        cb[kCbFsr / 4] = cb[kCbFsr / 4];
        cb[kCbSctlr / 4] = 1u | (1u << 1) | (1u << 2) | (1u << 5) | (1u << 8) | (1u << 12); // M, TRE, AFE, CFRE, HUPCF, ASIDPNE
        barrier();
        gSmmuCoherentActive = (cb[kCbSctlr / 4] & 1u) != 0;
        printf("TB710FU OTG: SMMU slot=%u bank=%u coherent=%u sctlr=%08x\n",
               gSmmuSlot, gSmmuBank, gSmmuCoherentActive ? 1u : 0u, cb[kCbSctlr / 4]);
    } else if (gSmmuRestorePending) {
        printf("TB710FU OTG: host SMMU exit bank=%u fsr=%08x\n",
               gSmmuBank, cb[kCbFsr / 4]);
        cb[kCbSctlr / 4] = gSmmuSavedSctlr;
        barrier();
        cb[kCbTlbiAsid / 4] = 0;
        cb[kCbTlbSync / 4] = 0;
        barrier();
        for (unsigned poll = 0; poll < 1000 && (cb[kCbTlbStatus / 4] & 1u); ++poll)
            IODelay(10);
        if ((cb[kCbTlbStatus / 4] & 1u) || cb[kCbSctlr / 4] != gSmmuSavedSctlr) {
            unmapMmio(smmu);
            return false;
        }
        smmu.va[0x1800 / 4 + gSmmuBank] = gSmmuSavedCba2r;
        smmu.va[0x1000 / 4 + gSmmuBank] = gSmmuSavedCbar;
        for (unsigned index = 0; index < kContextCount; ++index)
            cb[kContextRegs[index] / 4] = gSavedContext[index];
        barrier();
        if (smmu.va[0x1000 / 4 + gSmmuBank] != gSmmuSavedCbar ||
            smmu.va[0x1800 / 4 + gSmmuBank] != gSmmuSavedCba2r) {
            unmapMmio(smmu);
            return false;
        }
        gSmmuCoherentActive = false;
        gSmmuRestorePending = false;
    }

    unmapMmio(smmu);
    return enable ? gSmmuCoherentActive : true;
}

// Sample once per host entry. A write never resets an attached drive.
// Default 8: post-start SUSPHY + per-attempt early-U3 resume during SS enumeration
// (override via boot-arg tb710fu-otg-usb3=0..8 or sysctl kern.tb710fu_otg_usb3).
static int gUsb3Requested = 8;
static struct sysctl_oid gUsb3Oid;
// GUSB2PHYCFG[8,6] policy in Host mode:
//   0 (default) = both ENBLSLPM & SUSPHY cleared (~0x140) per TB710FU DT snps,dis_u2_susphy_quirk + snps,usb2-lpm-disable
//   1           = ENBLSLPM | SUSPHY (0x140)
//   2           = ENBLSLPM only (0x100)
static int gU2CfgRequested = 0;
static struct sysctl_oid gU2CfgOid;
// Control-transfer sparse scheduling policy in Host mode:
//   0 = GUCTL.SPRSCTRLTRANSEN=0, UsbHostControllerControlRequestPolicy=0
//   1 = GUCTL.SPRSCTRLTRANSEN=1, UsbHostControllerControlRequestPolicy=1 (default: AppleUSBXHCISparseRequestPool + DWC3 sparse)
//   2 = GUCTL.SPRSCTRLTRANSEN=0, UsbHostControllerControlRequestPolicy=1 (software sparse pool only)
//   3 = GUCTL.SPRSCTRLTRANSEN=1, UsbHostControllerControlRequestPolicy=0 (hardware sparse bit only)
static int gSparseRequested = 1;
static struct sysctl_oid gSparseOid;
static void applyLiveSparsePolicy(int mode);

static void applyLiveGusb2PhyCfg(int mode)
{
    MmioRegion gbl = {};
    if (!mapMmio(gbl, kDwc3GlobalBase, 0x1000)) return;
    const uint32_t cur = gbl.va[0x200 / 4];
    if (cur != UINT32_MAX) {
        const uint32_t bits = mode == 1 ? 0x140u : (mode == 2 ? 0x100u : 0u);
        gbl.va[0x200 / 4] = (cur & ~0x140u) | bits;
        barrier();
        printf("TB710FU OTG: live GUSB2PHYCFG=%08x->%08x (mode=%d)\n", cur, gbl.va[0x200 / 4], mode);
    }
    unmapMmio(gbl);
}

static int u2CfgControl(struct sysctl_oid *oid, void *, int, struct sysctl_req *req)
{
    int value = __atomic_load_n(&gU2CfgRequested, __ATOMIC_ACQUIRE);
    const int error = sysctl_handle_int(oid, &value, 0, req);
    if (error || !req->newptr) return error;
    if (value < 0 || value > 2) return EINVAL;
    __atomic_store_n(&gU2CfgRequested, value, __ATOMIC_RELEASE);
    applyLiveGusb2PhyCfg(value);
    return 0;
}

static int usb3Control(struct sysctl_oid *oid, void *, int, struct sysctl_req *req)
{
    int value = __atomic_load_n(&gUsb3Requested, __ATOMIC_ACQUIRE);
    const int error = sysctl_handle_int(oid, &value, 0, req);
    if (error || !req->newptr) return error;
    if (value < 0 || value > 8) return EINVAL;
    __atomic_store_n(&gUsb3Requested, value, __ATOMIC_RELEASE);
    return 0;
}

static int sparseControlSysctl(struct sysctl_oid *oid, void *, int, struct sysctl_req *req)
{
    int value = __atomic_load_n(&gSparseRequested, __ATOMIC_ACQUIRE);
    const int error = sysctl_handle_int(oid, &value, 0, req);
    if (error || !req->newptr) return error;
    if (value < 0 || value > 3) return EINVAL;
    __atomic_store_n(&gSparseRequested, value, __ATOMIC_RELEASE);
    applyLiveSparsePolicy(value);
    return 0;
}

static void registerUsb3Control()
{
    uint32_t usb3Arg = 0;
    if (PE_parse_boot_argn("tb710fu-otg-usb3", &usb3Arg, sizeof(usb3Arg)) && usb3Arg <= 8u) {
        __atomic_store_n(&gUsb3Requested, static_cast<int>(usb3Arg), __ATOMIC_RELEASE);
    }
    uint32_t u2Arg = 0;
    if (PE_parse_boot_argn("tb710fu-otg-u2cfg", &u2Arg, sizeof(u2Arg)) && u2Arg <= 2u) {
        __atomic_store_n(&gU2CfgRequested, static_cast<int>(u2Arg), __ATOMIC_RELEASE);
    }
    uint32_t sparseArg = 0;
    if (PE_parse_boot_argn("tb710fu-otg-sparse", &sparseArg, sizeof(sparseArg)) && sparseArg <= 3u) {
        __atomic_store_n(&gSparseRequested, static_cast<int>(sparseArg), __ATOMIC_RELEASE);
    }
    gUsb3Oid.oid_parent = &sysctl__kern_children;
    gUsb3Oid.oid_number = OID_AUTO;
    gUsb3Oid.oid_kind = int(CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED | CTLFLAG_OID2);
    gUsb3Oid.oid_name = "tb710fu_otg_usb3";
    gUsb3Oid.oid_handler = usb3Control;
    gUsb3Oid.oid_fmt = "I";
    gUsb3Oid.oid_descr = "Next host entry: 0 USB2, 1 SS, 2 invert, 3 PIPE reset, 4 Gen1, 5 combo, 6 sparse control, 7 post-start SUSPHY, 8 guard SS enumeration";
    gUsb3Oid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&gUsb3Oid);

    gU2CfgOid.oid_parent = &sysctl__kern_children;
    gU2CfgOid.oid_number = OID_AUTO;
    gU2CfgOid.oid_kind = int(CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED | CTLFLAG_OID2);
    gU2CfgOid.oid_name = "tb710fu_otg_u2cfg";
    gU2CfgOid.oid_handler = u2CfgControl;
    gU2CfgOid.oid_fmt = "I";
    gU2CfgOid.oid_descr = "Host GUSB2PHYCFG[8,6]: 0=0x000 (default), 1=0x140, 2=0x100";
    gU2CfgOid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&gU2CfgOid);

    gSparseOid.oid_parent = &sysctl__kern_children;
    gSparseOid.oid_number = OID_AUTO;
    gSparseOid.oid_kind = int(CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED | CTLFLAG_OID2);
    gSparseOid.oid_name = "tb710fu_otg_sparse";
    gSparseOid.oid_handler = sparseControlSysctl;
    gSparseOid.oid_fmt = "I";
    gSparseOid.oid_descr = "Control transfer sparse policy: 0=off/off, 1=hw+sw (default), 2=sw-only, 3=hw-only";
    gSparseOid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&gSparseOid);
}

static bool selectPipeClock(volatile uint32_t *qs, bool superspeed)
{
    constexpr uint32_t selection = 1u | (1u << 3);
    constexpr uint32_t disable = 1u << 8;
    const uint32_t wanted = superspeed ? 0u : selection;
    volatile uint32_t &config = qs[0x8 / 4];
    config = config | disable;
    barrier();
    IODelay(100);
    config = (config & ~selection) | wanted;
    barrier();
    IODelay(100);
    config = config & ~disable;
    barrier();
    return (config & (selection | disable)) == wanted;
}

// Reference-counted LDOG3 0.88V supply + TCSR_CC (0x01ff1108 / 0x01ff1118) reference clocks
// shared between Usb3Phy and DpPhy on QMP Combo PHY (0x088e8000).
constexpr uint64_t kTcsrClkRefPage    = 0x01ff1000ULL;
constexpr uint32_t kTcsrUsb3ClkRefOff = 0x108u;
constexpr uint32_t kTcsrUsb2ClkRefOff = 0x118u;
constexpr uint32_t kComboUserUsb3     = 1u << 0;
constexpr uint32_t kComboUserDp       = 1u << 1;

static IOLock *gComboPhyLock = nullptr;
static uint32_t gComboSupplyUsers = 0u;
static uint32_t gComboRefClkUsers = 0u;
static uint32_t gOtgKnownOrient = 0xffu;

static bool comboHasActiveUser(uint32_t userBit)
{
    return (__atomic_load_n(&gComboSupplyUsers, __ATOMIC_ACQUIRE) & userBit) != 0u;
}

static bool comboKnownOrientation(bool &reverse)
{
    const uint32_t orient = __atomic_load_n(&gOtgKnownOrient, __ATOMIC_ACQUIRE);
    if (orient > 1u) return false;
    reverse = (orient == 1u);
    return true;
}

static bool comboSupplyAndRefClkRetain(uint32_t userBit)
{
    if (!gComboPhyLock) gComboPhyLock = IOLockAlloc();
    if (gComboPhyLock) IOLockLock(gComboPhyLock);

    if ((gComboSupplyUsers & userBit) == 0u) {
        if (gComboSupplyUsers == 0u) {
            if (!tb710fu_cdc_usb3_supply || !tb710fu_cdc_usb3_supply(1)) {
                if (gComboPhyLock) IOLockUnlock(gComboPhyLock);
                return false;
            }
        }
        __atomic_fetch_or(&gComboSupplyUsers, userBit, __ATOMIC_ACQ_REL);
    }

    if ((gComboRefClkUsers & userBit) == 0u) {
        if (gComboRefClkUsers == 0u) {
            MmioRegion tcsr = {};
            if (mapMmio(tcsr, kTcsrClkRefPage, 0x1000u)) {
                const uint32_t u3Before = tcsr.va[kTcsrUsb3ClkRefOff / 4u];
                const uint32_t u2Before = tcsr.va[kTcsrUsb2ClkRefOff / 4u];
                if ((u2Before & 1u) == 0u) {
                    tcsr.va[kTcsrUsb2ClkRefOff / 4u] = u2Before | 1u;
                    barrier();
                }
                if ((u3Before & 1u) == 0u) {
                    tcsr.va[kTcsrUsb3ClkRefOff / 4u] = u3Before | 1u;
                    barrier();
                }
                IODelay(25);
                printf("TB710FU OTG: TCSR clkref usb3=%08x->%08x usb2=%08x->%08x\n",
                       u3Before, tcsr.va[kTcsrUsb3ClkRefOff / 4u],
                       u2Before, tcsr.va[kTcsrUsb2ClkRefOff / 4u]);
                unmapMmio(tcsr);
            }
        }
        gComboRefClkUsers |= userBit;
    }

    if (gComboPhyLock) IOLockUnlock(gComboPhyLock);
    return true;
}

static void comboSupplyAndRefClkRelease(uint32_t userBit)
{
    if (!gComboPhyLock) return;
    IOLockLock(gComboPhyLock);
    gComboRefClkUsers &= ~userBit;
    if ((gComboSupplyUsers & userBit) != 0u) {
        const uint32_t left = __atomic_and_fetch(&gComboSupplyUsers, ~userBit, __ATOMIC_ACQ_REL);
        if (left == 0u && tb710fu_cdc_usb3_supply) {
            (void)tb710fu_cdc_usb3_supply(0);
        }
    }
    IOLockUnlock(gComboPhyLock);
}

#include "Tb710fuOtgDetach.h"
#include "Tb710fuUsb3Phy.h"
#include "Tb710fuDp.h"

// DWC_usb31 1.90a has a separate link register bank at 0xd000.
// Offsets here are relative to the global window at 0xc000.
constexpr unsigned kLinkLfpsRxTim = 0x1010 / 4; // DWC31_LINK_LU3LFPSRXTIM(0)
constexpr unsigned kLinkControl = 0x1024 / 4;
constexpr unsigned kLinkDebug = 0x1050 / 4;
constexpr unsigned kExtraInput = 0x1e4 / 4;
constexpr uint32_t kLfpsU3ExitMask = (0xffu << 16) | 0xffu;
// Qualcomm dwc3_msm: reduce U3 exit LFPS handshake timer (8 us -> ~300 ns: Gen2=6, Gen1=5).
constexpr uint32_t kLfpsU3Exit300ns = (6u << 16) | 5u;
// Qualcomm dwc3_msm host start: schedule control stages in separate microframes.
constexpr uint32_t kSparseControl = 1u << 17; // GUCTL.SPRSCTRLTRANSEN
static inline bool sparseHwWanted(int mode) { return mode == 1 || mode == 3; }
static inline uint32_t sparseSwPolicyWanted(int mode) { return (mode == 1 || mode == 2) ? 1u : 0u; }

static bool configureHostLink(volatile uint32_t *g, volatile uint32_t *qs, bool host, bool gen1)
{
    constexpr uint32_t forceUtmi = 1u << 26; // GUCTL1, set by CDC
    constexpr uint32_t disableSS = 1u << 5;  // Qualcomm EXTRA_INP_SS_DISABLE
    constexpr uint32_t forceGen1 = 1u << 10; // LLUCTL
    auto &st = Usb3Phy::state;
    if (!host && !st.linkConfigured) return true;
    volatile uint32_t &clock = g[0x11c / 4], &extra = qs[kExtraInput], &ll = g[kLinkControl];
    volatile uint32_t &lfps = g[kLinkLfpsRxTim];
    const uint32_t c = clock, e = extra, l = ll, t = lfps;
    if (c == UINT32_MAX || e == UINT32_MAX || l == UINT32_MAX || t == UINT32_MAX) return false;
    if (host) {
        st.savedClock = c & forceUtmi;
        st.savedExtra = e & disableSS;
        st.savedGen1 = l & forceGen1;
        st.savedLfpsTim = t & kLfpsU3ExitMask;
        st.linkConfigured = true;
    }
    const uint32_t wantC = (c & ~forceUtmi) | (host ? 0u : st.savedClock);
    const uint32_t wantE = (e & ~disableSS) | (host ? 0u : st.savedExtra);
    const uint32_t wantL = (l & ~forceGen1) | (host && gen1 ? forceGen1 : st.savedGen1);
    const uint32_t wantT = (t & ~kLfpsU3ExitMask) | (host ? kLfpsU3Exit300ns : st.savedLfpsTim);
    // Enter only with PIPE running. Restore CDC's clock request before
    // switching QSCRATCH back to UTMI and shutting down the QMP.
    if (l != wantL) ll = wantL;
    if (t != wantT) lfps = wantT;
    if (c != wantC) clock = wantC;
    if (e != wantE) extra = wantE;
    barrier();
    const uint32_t afterC = clock, afterE = extra, afterL = ll;
    if (!host) {
        st.linkConfigured = false;
    }
    printf("TB710FU OTG: link host=%u clk=%08x->%08x extra=%08x->%08x ll=%08x->%08x lfps=%08x->%08x ltssm=%08x\n",
           host ? 1u : 0u, c, afterC, e, afterE, l, afterL, t, lfps, g[kLinkDebug]);
    return !(((afterC ^ wantC) & forceUtmi) | ((afterE ^ wantE) & disableSS) |
             ((afterL ^ wantL) & forceGen1));
}

static bool gHostErrataSaved = false;
static uint32_t gSavedGuctl1 = 0u;
static uint32_t gSavedGuctl2 = 0u;
static uint32_t gSavedGuctl3 = 0u;
static uint32_t gSavedGfladj = 0u;

// Factory Lenovo SM8650 (19.2 MHz ref_clk -> 52 ns period) USB 2.0 125 us microframe GFLADJ (0xc630):
//   GFLADJ_30MHZ = 0x20 | GFLADJ_30MHZ_SDBND_SEL (0x80) = 0xa0
//   GFLADJ_REFCLK_FLADJ = ((125000 * 10^9) / (19200000 * 52)) - 125000 = 200 (0xc8 << 8)
//   GFLADJ_REFCLK_240MHZ_DECR = (480000000 / 19200000) >> 1 = 12 (0x0c << 24)
//   GFLADJ_REFCLK_240MHZDECR_PLS1 = 1 << 31 (0x80000000)
constexpr uint32_t kFactoryGfladj19p2M = 0x8c00c8a0u;
constexpr uint32_t kFactoryGfladjMask  = 0xffbfffbfu;
// Keep SuperSpeed bit 17 untouched so Direct Type-C 5 Gbps U-disk matches v9 100%,
// while disabling FSLS/HS ParkMode (bits 16:15) for USB 2.0 Hub multi-packet transfers.
constexpr uint32_t kHostGuctl1Mask     = (1u << 31) | (1u << 24) | (7u << 21) | (3u << 15) | (1u << 8);
constexpr uint32_t kHostGuctl1Set      = (1u << 31) | (1u << 24) | (1u << 21) | (3u << 15) | (1u << 8);

static void applyFactoryHostRegisters(volatile uint32_t *gblVa, uint32_t ip, bool host)
{
    const int u2Mode = __atomic_load_n(&gU2CfgRequested, __ATOMIC_ACQUIRE);
    const uint32_t u2Bits = host ? (u2Mode == 1 ? 0x140u : (u2Mode == 2 ? 0x100u : 0u)) : 0u;
    gblVa[0x200 / 4] = (gblVa[0x200 / 4] & ~0x140u) | u2Bits;

    if (host) {
        // Ensure GUCTL[31:22] REFCLKPER = 52 ns (0x34) for 19.2 MHz ref_clk.
        gblVa[0x12c / 4] = (gblVa[0x12c / 4] & ~(0x3ffu << 22)) | (52u << 22);
    }

    if (ip != 0x3331u) {
        barrier();
        return;
    }
    if (host) {
        if (!gHostErrataSaved) {
            gSavedGuctl1 = gblVa[0x11c / 4] & kHostGuctl1Mask;
            gSavedGuctl2 = gblVa[0x608 / 4] & (1u << 14);
            gSavedGuctl3 = gblVa[0x60c / 4] & (1u << 16);
            gSavedGfladj = gblVa[0x630 / 4] & kFactoryGfladjMask;
            gHostErrataSaved = true;
        }
        gblVa[0x11c / 4] = (gblVa[0x11c / 4] & ~kHostGuctl1Mask) | kHostGuctl1Set;
        gblVa[0x608 / 4] = gblVa[0x608 / 4] | (1u << 14);
        gblVa[0x60c / 4] = gblVa[0x60c / 4] | (1u << 16);
        gblVa[0x630 / 4] = (gblVa[0x630 / 4] & ~kFactoryGfladjMask) | kFactoryGfladj19p2M;
    } else if (gHostErrataSaved) {
        gblVa[0x11c / 4] = (gblVa[0x11c / 4] & ~kHostGuctl1Mask) | gSavedGuctl1;
        gblVa[0x608 / 4] = (gblVa[0x608 / 4] & ~(1u << 14)) | gSavedGuctl2;
        gblVa[0x60c / 4] = (gblVa[0x60c / 4] & ~(1u << 16)) | gSavedGuctl3;
        gblVa[0x630 / 4] = (gblVa[0x630 / 4] & ~kFactoryGfladjMask) | gSavedGfladj;
        gHostErrataSaved = false;
    }
    barrier();
}

bool switchDwc3Role(bool host)
{
    MmioRegion gbl = {}, scratch = {};
    if (!mapMmio(gbl, kDwc3GlobalBase, 0x2000) || !mapMmio(scratch, kQscratchBase & ~0xfffULL, 0x1000)) {
        unmapMmio(gbl);
        unmapMmio(scratch);
        return false;
    }
    volatile uint32_t *qs = scratch.va + ((kQscratchBase & 0xfffULL) / 4);
    const uint32_t gsnpsid = gbl.va[0x120 / 4];
    const uint32_t gver = gbl.va[0x1a0 / 4];
    const uint32_t ip = gsnpsid >> 16;
    const bool needsCoreReset = (ip == 0x5533u) || (ip == 0x3331u && gver < 0x3139302au);

    if (host) {
        // Mask device event interrupt and halt device controller if running
        gbl.va[0x408 / 4] = gbl.va[0x408 / 4] | (1u << 31);
        barrier();
        const uint32_t dctl0 = gbl.va[0x704 / 4] & ~(0xfu << 5);
        if (dctl0 & (1u << 31)) {
            gbl.va[0x704 / 4] = dctl0 & ~(1u << 31);
            barrier();
            for (unsigned i = 0; i < 1000 && !(gbl.va[0x70c / 4] & (1u << 22)); ++i) IODelay(100);
        }

        // Clear device VBUS override bits in QSCRATCH
        qs[0x30 / 4] = qs[0x30 / 4] & ~(1u << 24);
        qs[0x10 / 4] = qs[0x10 / 4] & ~((1u << 20) | (1u << 28));
        barrier();
    }
    const int usb3Mode = host ? __atomic_load_n(&gUsb3Requested, __ATOMIC_ACQUIRE) : 0;
    if (host && usb3Mode > 0 && !DpPhy::gPhy.dpOnly4Lane) {
        // Clear UX_EXIT_PX (bit 27) and SUSPHY (bit 17) before PHY init per Linux dwc3_ss_phy_setup.
        gbl.va[0x2c0 / 4] = gbl.va[0x2c0 / 4] & ~((1u << 27) | (1u << 17));
        barrier();
        /* Latch USB3+DP combo mode in QMP DP_COM during COM_SW_RESET on default mode 8 too,
         * so later DP Alt-Mode bring-up on a USB3+HDMI dock does not need to hot-flip PHY_MODE_CTRL. */
        (void)Usb3Phy::start(qs, usb3Mode == 2, usb3Mode == 5 || (usb3Mode == 8 && !DpCtrl::gDp.disabled));
    }
    if (!host && Usb3Phy::state.suspendAfterStart) {
        // Undo the host setting while PIPE is still selected, before CDC clock recovery.
        gbl.va[0x2c0 / 4] = gbl.va[0x2c0 / 4] & ~(1u << 17);
        barrier();
        printf("TB710FU OTG: SUSPHY exit pipe=%08x\n", gbl.va[0x2c0 / 4]);
    }
    // Lock SuperSpeed to 5 Gbps Gen 1 matching kTb710fuQmpInit SERDES table (except raw mode 1).
    const bool forceGen1 = (usb3Mode != 1);
    if (Usb3Phy::state.ready && ip == 0x3331u &&
        !configureHostLink(gbl.va, qs, host, forceGen1)) {
        printf("TB710FU OTG: USB31 link readback failed host=%u\n", host ? 1u : 0u);
        unmapMmio(scratch);
        unmapMmio(gbl);
        return false;
    }
    const bool restoreUtmi = host ? !Usb3Phy::state.ready : Usb3Phy::state.ready;
    if (restoreUtmi && !selectPipeClock(qs, false)) {
        unmapMmio(scratch);
        unmapMmio(gbl);
        return false;
    }

    if (host) {
        if (usb3Mode == 3 && Usb3Phy::state.ready) {
            gbl.va[0x2c0 / 4] = gbl.va[0x2c0 / 4] | (1u << 31);
            barrier();
            IOSleep(10);
            gbl.va[0x2c0 / 4] = gbl.va[0x2c0 / 4] & ~(1u << 31);
            barrier();
            IOSleep(10);
        }
        // Device-side soft reset (DCTL.CSFTRST) + 50 ms PHY domain settle
        gbl.va[0x704 / 4] = (gbl.va[0x704 / 4] & ~((1u << 31) | (0xfu << 5))) | (1u << 30);
        barrier();
        for (unsigned i = 0; i < 250 && (gbl.va[0x704 / 4] & (1u << 30)); ++i) IOSleep(1);
        IOSleep(50);
        if (Usb3Phy::state.linkConfigured) {
            printf("TB710FU OTG: USB31 reset mode=%d dctl=%08x ltssm=%08x hw3=%08x\n",
                   usb3Mode, gbl.va[0x704 / 4], gbl.va[kLinkDebug], gbl.va[0x14c / 4]);
        }
    }

    volatile uint32_t *gctl = gbl.va + (0x110 / 4);
    if (needsCoreReset) {
        *gctl = *gctl | (1u << 11);
        barrier();
        IOSleep(100);
        *gctl = *gctl & ~(1u << 11);
        barrier();
    }

    applyFactoryHostRegisters(gbl.va, ip, host);
    gbl.va[0x2c0 / 4] = gbl.va[0x2c0 / 4] & ~((1u << 27) | (1u << 17));
    barrier();

    auto &phy = Usb3Phy::state;
    if (host) {
        phy.guardEnumeration = usb3Mode == 8 && phy.ready && phy.linkConfigured;
        // Mode 7 tests post-start SUSPHY=1; Mode 8 keeps SUSPHY=0 while host is
        // active so PIPE clock gating never stalls U3->U0 LFPS exit on SCSI/Bulk I/O.
        phy.suspendAfterStart = usb3Mode == 7 && phy.ready && phy.linkConfigured;
    }
    // Match DWC3 GUCTL.SPRSCTRLTRANSEN (bit 17) to AppleUSBXHCISparseRequestPool
    // (UsbHostControllerControlRequestPolicy=1) so short-packet Control IN transfers
    // on Tier-2 devices behind USB 2.0 / 3.0 Hubs never arm Status Stage in the same doorbell.
    const int sparseMode = __atomic_load_n(&gSparseRequested, __ATOMIC_ACQUIRE);
    const bool hwSparse = sparseHwWanted(sparseMode);
    if (host && !phy.sparseControl) {
        phy.savedSparse = gbl.va[0x12c / 4] & kSparseControl;
        phy.sparseControl = true;
    }
    if (phy.sparseControl) {
        volatile uint32_t &reg = gbl.va[0x12c / 4];
        const uint32_t old = reg;
        const uint32_t wanted = host ? (hwSparse ? kSparseControl : 0u) : phy.savedSparse;
        reg = (old & ~kSparseControl) | wanted;
        barrier();
        const uint32_t actual = reg;
        if (!host) phy.sparseControl = false;
        printf("TB710FU OTG: sparse mode=%d host=%u hw=%u sw=%u guctl=%08x->%08x\n",
               sparseMode, host ? 1u : 0u, hwSparse ? 1u : 0u,
               sparseSwPolicyWanted(sparseMode), old, actual);
        if (host && ((actual & kSparseControl) != wanted)) {
            unmapMmio(scratch);
            unmapMmio(gbl);
            return false;
        }
    }

    // Set PRTCAPDIR (1=Host, 2=Device) + DSBLCLKGTNG (bit 0 per snps,disable-clk-gating)
    // Set GSBUSCFG0[31:16] = 0xbbbb (cacheable AXI reqinfo matching WB-ISH SMMU bank 62 + CPU WB buffers).
    if (host) {
        *gctl = (*gctl & ~((3u << 12) | (3u << 4))) | (1u << 12) | 1u;
        barrier();
        gbl.va[0x100 / 4] = (gbl.va[0x100 / 4] & 0x0000ffffu) | 0xbbbb0000u;
        const uint32_t sparseBit = hwSparse ? kSparseControl : 0u;
        gbl.va[0x12c / 4] = (gbl.va[0x12c / 4] & ~kSparseControl) | (1u << 14) | sparseBit; // GUCTL: HSTINAUTORETRY + configured SPRSCTRLTRANSEN
        barrier();
        for (unsigned i = 0; i < 100 && (gbl.va[0x118 / 4] & 3u) != 1u; ++i) IODelay(100);
    } else {
        *gctl = (*gctl & ~(3u << 12)) | (2u << 12);
        barrier();
        for (unsigned poll = 0; poll < 100 && (gbl.va[0x118 / 4] & 3u); ++poll)
            IODelay(100);
    }

    printf("TB710FU OTG: dwc3 role=%s id=%08x ver=%08x gctl=%08x guctl=%08x guctl1=%08x gfladj=%08x gsbus=%08x gsts=%08x pipe=%08x u2=%08x qs=%08x/%08x/%08x\n",
           host ? "host" : "device", gsnpsid, gver, *gctl, gbl.va[0x12c / 4], gbl.va[0x11c / 4],
           gbl.va[0x630 / 4], gbl.va[0x100 / 4],
           gbl.va[0x118 / 4], gbl.va[0x2c0 / 4], gbl.va[0x200 / 4],
           qs[0x8 / 4], qs[0x10 / 4], qs[0x30 / 4]);

    const bool switched = ((*gctl >> 12) & 3u) == (host ? 1u : 2u) &&
                          (gbl.va[0x118 / 4] & 3u) == (host ? 1u : 0u);
    unmapMmio(scratch);
    unmapMmio(gbl);
    return switched;
}

// ---------------------------------------------------------------------------
// Runtime AppleUSBXHCI subclass (PAC-verified 427-slot vtable cloning)
// ---------------------------------------------------------------------------
class Tb710fuXhciMetaClass;
static Tb710fuXhciMetaClass *gXhciMeta = nullptr;
static void *gXhciVtable[tb710fu_otg_abi::kXhciSlotCount] __attribute__((aligned(16)));
static bool gXhciVtableReady = false;
static uint32_t gXhciCapLen = 0x20u;
static uint32_t gXhciDboff = 0;
static uint32_t gDb1Count = 0;
static uint32_t gCmdDbCount = 0;
static uint32_t gSsResetRequests = 0;
static uint32_t gSsResetBefore = 0;
static uint32_t gSsResetWrite = 0;
static uint32_t gSsWriteCount = 0;
static uint32_t gSsWrites[8] = {};
static uint32_t gSsGuard = 0;
static uint32_t gSsBlocked = 0;
static bool gXhciPostResetPending = false;
static MmioRegion gHostDwc3Gbl = {};

static void reassertDwc3HostAfterHcrst()
{
    volatile uint32_t *gva = gHostDwc3Gbl.va;
    if (!gva) return;
    const uint32_t ipPost = gva[0x120 / 4] >> 16;
    if (ipPost == 0u || ipPost == 0xffffu) return;
    const bool forceGen1Post = (__atomic_load_n(&gUsb3Requested, __ATOMIC_ACQUIRE) != 1);
    applyFactoryHostRegisters(gva, ipPost, true);
    const uint32_t suspend = Usb3Phy::state.suspendAfterStart ? (1u << 17) : 0u;
    gva[0x2c0 / 4] = (gva[0x2c0 / 4] & ~((1u << 27) | (1u << 17))) | suspend;
    if (Usb3Phy::state.linkConfigured) {
        if (forceGen1Post) {
            gva[kLinkControl] = gva[kLinkControl] | (1u << 10);
        }
        gva[kLinkLfpsRxTim] = (gva[kLinkLfpsRxTim] & ~kLfpsU3ExitMask) | kLfpsU3Exit300ns;
    }
    const int sparseMode = __atomic_load_n(&gSparseRequested, __ATOMIC_ACQUIRE);
    const uint32_t sparseBit = sparseHwWanted(sparseMode) ? kSparseControl : 0u;
    gva[0x100 / 4] = (gva[0x100 / 4] & 0x0000ffffu) | 0xbbbb0000u;
    gva[0x12c / 4] = (gva[0x12c / 4] & ~kSparseControl) | (1u << 14) | sparseBit;
    barrier();
}

// Slot 7: getMetaClass()
static const OSMetaClass *tb710fu_xhci_getMetaClass(const void *)
{
    return reinterpret_cast<const OSMetaClass *>(gXhciMeta);
}

// Slot 292: defaultPowerState() -> always kPowerStateOn (3) while host nub exists
static unsigned long tb710fu_xhci_defaultPowerState(const void *)
{
    return 3ul;
}

// Slot 350: getLPMExitLatencyGated(...) -> reject USB2 L1 & USB3 U1/U2 LPM per snps,usb2-lpm-disable
static IOReturn tb710fu_xhci_getLPMExitLatencyGated(void *, uint32_t, uint32_t, uint32_t, uint32_t *outLatency)
{
    if (outLatency) *outLatency = 0u;
    return kIOReturnUnsupported;
}

// Slot 419: regRead64(uint64_t base, uint32_t offset) -> 2x32-bit low first
static uint64_t tb710fu_xhci_regRead64(void *, uint64_t base, uint32_t offset)
{
    volatile uint32_t *at = reinterpret_cast<volatile uint32_t *>(base + offset);
    const uint32_t low = at[0];
    const uint32_t high = at[1];
    return static_cast<uint64_t>(low) | (static_cast<uint64_t>(high) << 32);
}

static uint32_t resolveXhciRegOffset(const void *self, uint64_t base, uint32_t offset,
                                     volatile uint32_t *&outOpBase)
{
    outOpBase = nullptr;
    const uint32_t capLen = __atomic_load_n(&gXhciCapLen, __ATOMIC_RELAXED);
    if (self && capLen >= 0x20u) {
        const uint64_t opBase = *reinterpret_cast<const uint64_t *>(
            reinterpret_cast<const uint8_t *>(self) + 0x658u);
        if (opBase > capLen) {
            outOpBase = reinterpret_cast<volatile uint32_t *>(opBase);
            const uint64_t xhciBase = opBase - capLen;
            const uint64_t addr = base + offset;
            if (addr >= xhciBase && (addr - xhciBase) < 0x8000ULL) {
                return static_cast<uint32_t>(addr - xhciBase);
            }
        }
    }
    return static_cast<uint32_t>((base + offset) & 0xfffu);
}

static void checkPendingPostHcrst(volatile uint32_t *opPtr)
{
    if (!opPtr || !__atomic_load_n(&gXhciPostResetPending, __ATOMIC_ACQUIRE)) return;
    if ((opPtr[0] & 2u) == 0u && (opPtr[1] & (1u << 11)) == 0u) {
        if (__atomic_exchange_n(&gXhciPostResetPending, false, __ATOMIC_ACQ_REL)) {
            reassertDwc3HostAfterHcrst();
            if (Usb3Phy::state.linkConfigured) {
                opPtr[0x414 / 4] = opPtr[0x414 / 4] & ~0x0001ffffu;
                barrier();
            }
        }
    }
}

// Slot 420: regWrite32(uint64_t base, uint32_t offset, uint32_t value)
// Enforce snps,usb2-lpm-disable, re-assert DWC3 Global/Link registers immediately after any
// USBCMD.HCRST completes, and ensure Normal-WB -> Device-MMIO ordering via pre/post barriers.
static void tb710fu_xhci_regWrite32(void *self, uint64_t base, uint32_t offset, uint32_t value)
{
    volatile uint32_t *opPtr = nullptr;
    const uint32_t regOff = resolveXhciRegOffset(self, base, offset, opPtr);
    const uint32_t capLen = __atomic_load_n(&gXhciCapLen, __ATOMIC_RELAXED);

    if (regOff == capLen && (value & 2u) != 0u) {
        __atomic_store_n(&gXhciPostResetPending, true, __ATOMIC_RELEASE);
    } else {
        checkPendingPostHcrst(opPtr);
    }

    if (gXhciDboff != 0u) {
        if (regOff == gXhciDboff) {
            __atomic_fetch_add(&gCmdDbCount, 1u, __ATOMIC_RELAXED);
        } else if (regOff >= gXhciDboff + 4u && regOff <= gXhciDboff + 256u) {
            __atomic_fetch_add(&gDb1Count, 1u, __ATOMIC_RELAXED);
        }
    }

    if (regOff == capLen + 0x410u) {
        const uint32_t idx = __atomic_fetch_add(&gSsWriteCount, 1u, __ATOMIC_RELAXED);
        if (idx < 8u) __atomic_store_n(&gSsWrites[idx], value, __ATOMIC_RELAXED);
        // Suppress only a software link-state write to U3 during initial SS enumeration.
        if ((value & 0x800101f2u) == 0x00010060u &&
            __atomic_load_n(&gSsGuard, __ATOMIC_ACQUIRE)) {
            value &= ~0x000101e0u;
            __atomic_fetch_add(&gSsBlocked, 1u, __ATOMIC_RELAXED);
        }
        if (value & ((1u << 31) | (1u << 4))) {
            if (__atomic_fetch_add(&gSsResetRequests, 1u, __ATOMIC_RELAXED) == 0) {
                const uint32_t before = *reinterpret_cast<volatile uint32_t *>(base + offset);
                __atomic_store_n(&gSsResetBefore, before, __ATOMIC_RELAXED);
                __atomic_store_n(&gSsResetWrite, value, __ATOMIC_RELAXED);
            }
        }
    } else if (regOff == capLen + 0x414u) {
        // PORTPMSC2: enforce snps,dis-u1-entry-quirk / snps,dis-u2-entry-quirk (clear U1/U2 timeouts & FLA)
        value &= ~0x0001ffffu;
    } else if (regOff == capLen + 0x404u) {
        // PORTPMSC1 (xHCI 5.4.9.2): clear HLE (bit 16), L1 Device Slot [15:8], and RWE (bit 3)
        value &= ~0x0001ff08u;
    } else if (regOff == capLen + 0x40cu) {
        // PORTHLPMC1: keep hardware BESL LPM disabled
        value = 0u;
    } else if (regOff == capLen + 0x400u) {
        // PORTSC1: block both L1 sleep (PLS=2) and U3 suspend (PLS=3) transitions when LWS=1
        const uint32_t pls = (value >> 5) & 0xfu;
        if ((value & (1u << 16)) && (pls == 2u || pls == 3u)) {
            value &= ~((1u << 16) | (0xfu << 5));
        }
    }
    barrier();
    volatile uint32_t *at = reinterpret_cast<volatile uint32_t *>(base + offset);
    *at = value;
    barrier();
}

// Slot 421: regWrite64(uint64_t base, uint32_t offset, uint64_t value) -> hi-lo quirk
static void tb710fu_xhci_regWrite64(void *self, uint64_t base, uint32_t offset, uint64_t value)
{
    volatile uint32_t *opPtr = nullptr;
    (void)resolveXhciRegOffset(self, base, offset, opPtr);
    checkPendingPostHcrst(opPtr);
    barrier();
    volatile uint32_t *at = reinterpret_cast<volatile uint32_t *>(base + offset);
    at[1] = static_cast<uint32_t>(value >> 32);
    barrier();
    at[0] = static_cast<uint32_t>(value);
    barrier();
}

// Placement-new helper: invokes IOService(const OSMetaClass *) only (AppleUSBHostController
// and AppleUSBXHCI ctors do nothing else except set their vtable pointer).
struct Tb710fuXhciCtorHelper : public IOService {
    explicit Tb710fuXhciCtorHelper(const OSMetaClass *m) : IOService(m) {}
    static void *operator new(size_t, void *p) noexcept { return p; }
};

static constexpr char kXhciBundle[] = "com.apple.driver.usb.AppleUSBXHCI";

static kalloc_type_view_t xhciAllocationType()
{
    auto *collection = static_cast<kernel_mach_header_t *>(PE_get_kc_header(KCKindPrimary));
    if (!collection || collection->magic != MH_MAGIC_64 || collection->filetype != MH_FILESET)
        return nullptr;
    const auto *cursor = reinterpret_cast<const uint8_t *>(collection + 1);
    size_t remaining = collection->sizeofcmds;
    for (uint32_t index = 0; index < collection->ncmds; ++index) {
        if (remaining < sizeof(load_command)) return nullptr;
        const auto *command = reinterpret_cast<const load_command *>(cursor);
        const size_t length = command->cmdsize;
        if (length < sizeof(load_command) || length > remaining || (length & 7u)) return nullptr;
        cursor += length;
        remaining -= length;
        if (command->cmd != LC_FILESET_ENTRY) continue;
        if (length < sizeof(fileset_entry_command)) return nullptr;
        const auto *entry = reinterpret_cast<const fileset_entry_command *>(command);
        const size_t offset = entry->entry_id.offset;
        if (offset < sizeof(*entry) || offset >= length) return nullptr;
        const auto *name = reinterpret_cast<const char *>(entry) + offset;
        if (length - offset < sizeof(kXhciBundle) ||
            memcmp(name, kXhciBundle, sizeof(kXhciBundle)) != 0) continue;
        auto *header = reinterpret_cast<kernel_mach_header_t *>(entry->vmaddr);
        if (!header || header->magic != MH_MAGIC_64) return nullptr;
        const auto *section = getsectbynamefromheader(header, KALLOC_TYPE_SEGMENT, "__kalloc_type");
        if (!section || !section->addr || section->size % sizeof(kalloc_type_view)) return nullptr;
        auto *views = reinterpret_cast<kalloc_type_view_t>(section->addr);
        kalloc_type_view_t match = nullptr;
        for (size_t slot = 0; slot < section->size / sizeof(*views); ++slot) {
            auto *view = &views[slot];
            if (!view->kt_zv.zv_name || strcmp(view->kt_zv.zv_name, "site.AppleUSBXHCI")) continue;
            if (match || kalloc_type_size(view) != tb710fu_otg_abi::kXhciInstanceSize) return nullptr;
            match = view;
        }
        return match;
    }
    return nullptr;
}

class Tb710fuXhciMetaClass : public OSMetaClass {
    kalloc_type_view_t const allocationType;
public:
    Tb710fuXhciMetaClass(const OSMetaClass *superMeta, kalloc_type_view_t type)
        : OSMetaClass("Tb710fuXhci", superMeta, tb710fu_otg_abi::kXhciInstanceSize),
          allocationType(type) {}
    static void *operator new(size_t, void *p) noexcept { return p; }

    OSObject *alloc() const override
    {
        if (!gXhciVtableReady || !allocationType) return nullptr;
        void *mem = OSObject_typed_operator_new(allocationType, tb710fu_otg_abi::kXhciInstanceSize);
        if (!mem) return nullptr;
        bzero(mem, tb710fu_otg_abi::kXhciInstanceSize);
        new (mem) Tb710fuXhciCtorHelper(this);
        void *signedVt = ptrauth_sign_unauthenticated(
            &gXhciVtable[0],
            ptrauth_key_cxx_vtable_pointer,
            ptrauth_blend_discriminator(mem, tb710fu_otg_abi::kXhciVtablePtrDiv));
        *reinterpret_cast<void **>(mem) = signedVt;
        instanceConstructed();
        printf("TB710FU OTG: xhci constructed instances=%u\n", getInstanceCount());
        return reinterpret_cast<OSObject *>(mem);
    }
};

static bool buildXhciVtable(const OSMetaClass *appleXhciMeta)
{
    using namespace tb710fu_otg_abi;
    if (!appleXhciMeta) return false;
    if (appleXhciMeta->getClassSize() != kXhciInstanceSize) {
        printf("TB710FU OTG: AppleUSBXHCI size mismatch got=0x%x want=0x%x\n",
               appleXhciMeta->getClassSize(), kXhciInstanceSize);
        return false;
    }

    const intptr_t origAddr = reinterpret_cast<intptr_t>(appleXhciMeta) + kXhciVtableDelta;
    void *const *origVtable = reinterpret_cast<void *const *>(origAddr);

    // Self-check: verify slot 2 (OSObject::release(int)) authenticates cleanly against our own IOService vtable!
    IOService *plat = IOService::getPlatform();
    void *platVtRaw = *reinterpret_cast<void **>(plat);
    void **ioSvcVtable = reinterpret_cast<void **>(
        ptrauth_auth_data(platVtRaw,
                          ptrauth_key_cxx_vtable_pointer,
                          ptrauth_blend_discriminator(plat, kXhciVtablePtrDiv)));
    void *expectRelease = ptrauth_auth_function(
        ioSvcVtable[kSlotReleaseInt],
        ptrauth_key_function_pointer,
        ptrauth_blend_discriminator(&ioSvcVtable[kSlotReleaseInt], kXhciSlotDiversity[kSlotReleaseInt]));
    void *gotRelease = ptrauth_auth_function(
        const_cast<void *>(origVtable[kSlotReleaseInt]),
        ptrauth_key_function_pointer,
        ptrauth_blend_discriminator(const_cast<void *>(static_cast<const void *>(&origVtable[kSlotReleaseInt])),
                                    kXhciSlotDiversity[kSlotReleaseInt]));
    if (expectRelease != gotRelease) {
        printf("TB710FU OTG: vtable self-check failed expect=%p got=%p\n", expectRelease, gotRelease);
        return false;
    }

    // Re-sign all 427 slots into gXhciVtable
    for (uint32_t i = 0; i < kXhciSlotCount; ++i) {
        const uint16_t div = kXhciSlotDiversity[i];
        void *src = const_cast<void *>(origVtable[i]);
        if (!src) {
            gXhciVtable[i] = nullptr;
            continue;
        }
        gXhciVtable[i] = ptrauth_auth_and_resign(
            src,
            ptrauth_key_function_pointer,
            ptrauth_blend_discriminator(const_cast<void *>(static_cast<const void *>(&origVtable[i])), div),
            ptrauth_key_function_pointer,
            ptrauth_blend_discriminator(&gXhciVtable[i], div));
    }

    // Override slots 7, 292, 419, 420, 421
    auto installOverride = [](uint32_t slot, void *fn) {
        const uint16_t div = kXhciSlotDiversity[slot];
        gXhciVtable[slot] = ptrauth_auth_and_resign(
            fn,
            ptrauth_key_function_pointer,
            0,
            ptrauth_key_function_pointer,
            ptrauth_blend_discriminator(&gXhciVtable[slot], div));
    };
    installOverride(kSlotGetMetaClass, reinterpret_cast<void *>(&tb710fu_xhci_getMetaClass));
    installOverride(kSlotDefaultPowerState, reinterpret_cast<void *>(&tb710fu_xhci_defaultPowerState));
    installOverride(kSlotGetLpmExitLatencyGated, reinterpret_cast<void *>(&tb710fu_xhci_getLPMExitLatencyGated));
    installOverride(kSlotRegRead64, reinterpret_cast<void *>(&tb710fu_xhci_regRead64));
    installOverride(kSlotRegWrite32, reinterpret_cast<void *>(&tb710fu_xhci_regWrite32));
    installOverride(kSlotRegWrite64, reinterpret_cast<void *>(&tb710fu_xhci_regWrite64));

    gXhciVtableReady = true;
    printf("TB710FU OTG: cloned AppleUSBXHCI vtable (427 slots verified, 6 overrides installed)\n");
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// USB Host Nub (device memory [0x0a600000, 0x8000) + GIC SPI 165)
// ---------------------------------------------------------------------------
static volatile uint32_t gOtgIrqCount = 0;
static volatile uint32_t gSecondaryKicks = 0;
static IOSimpleLock *gOtgIrqLock = nullptr;
constexpr unsigned kXhciIrCount = 3;
constexpr uint32_t kImanPendingEnabled = 3u;
constexpr unsigned kGicBank = kUsbIrq / 32u;
constexpr uint32_t kGicBit = 1u << (kUsbIrq % 32u);
constexpr unsigned kGicIspendr = 0x200u / 4u + kGicBank;
constexpr unsigned kGicIcpendr = 0x280u / 4u + kGicBank;
constexpr unsigned kGicIsactiver = 0x300u / 4u + kGicBank;

class Tb710fuUsbHostNub : public IOService {
    OSDeclareDefaultStructors(Tb710fuUsbHostNub)
    struct Source {
        IOInterruptAction handler;
        OSObject *target;
        void *refCon;
        uint32_t delivered;
        bool running;
    };
    static Tb710fuUsbHostNub *gActive;
    static bool gSpiAttached;
    static bool gSpiMasked;
    Source sources[kXhciIrCount] = {};
    uint32_t enabledMask = 0;
    const volatile uint32_t *runtime = nullptr;
    const volatile uint32_t *opRegs = nullptr;
    volatile uint32_t *gicDist = nullptr;
    bool softPending = false;

    // IOFilterInterruptEventSource masks its logical source until its work loop
    // drains that ring. Keep the physical line available to enabled siblings, but
    // mask it if hardware IMAN[0] is actively asserting SPI 165 while source 0 is disabled.
    static void updateSpiMask()
    {
        const bool iman0Blocked = gActive && gActive->runtime &&
                                  !(gActive->enabledMask & 1u) &&
                                  (gActive->runtime[8u] & kImanPendingEnabled) == kImanPendingEnabled;
        const bool masked = !gActive || !gActive->enabledMask || iman0Blocked;
        if (gSpiAttached && masked != gSpiMasked && !armcpu_spi_mask(kUsbIrq, masked)) {
            gSpiMasked = masked;
        }
    }

    // Must be called with gOtgIrqLock held and interrupts disabled.
    bool pendSecondaryLocked()
    {
        if (!gicDist || !runtime || gSpiMasked) return false;
        for (unsigned i = 1; i < kXhciIrCount; ++i) {
            if ((enabledMask & (1u << i)) && !sources[i].running &&
                (runtime[8u * (i + 1u)] & kImanPendingEnabled) == kImanPendingEnabled) {
                if (!((gicDist[kGicIspendr] | gicDist[kGicIsactiver]) & kGicBit)) {
                    softPending = true;
                    gicDist[kGicIspendr] = kGicBit;
                    barrier();
                    __atomic_fetch_add(&gSecondaryKicks, 1u, __ATOMIC_RELAXED);
                    return true;
                }
                break;
            }
        }
        return false;
    }

    static void spiIsr(void *)
    {
        __atomic_fetch_add(&gOtgIrqCount, 1u, __ATOMIC_RELAXED);
        auto state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
        Tb710fuUsbHostNub *nub = gActive;
        if (nub && nub->gicDist && nub->softPending) {
            // Clear GICD_ISPENDR software-pending latch on this level-sensitive SPI
            // so EOIR does not immediately re-fire spiIsr in an infinite storm.
            nub->gicDist[kGicIcpendr] = kGicBit;
            barrier();
            nub->softPending = false;
        }
        IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);

        bool dispatched = false;
        for (unsigned i = 0; i < kXhciIrCount; ++i) {
            state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
            nub = gActive;
            if (nub && nub->runtime && (nub->enabledMask & (1u << i)) && !nub->sources[i].running &&
                (nub->runtime[8u * (i + 1u)] & kImanPendingEnabled) == kImanPendingEnabled) {
                Source &entry = nub->sources[i];
                const IOInterruptAction handler = entry.handler;
                OSObject *target = entry.target;
                void *refCon = entry.refCon;
                entry.running = true;
                ++entry.delivered;
                dispatched = true;
                IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
                handler(target, refCon, nub, static_cast<int>(i));
                state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
                entry.running = false;
            }
            IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
        }

        state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
        (void)dispatched;
        updateSpiMask();
        if (gActive && !gSpiMasked) {
            (void)gActive->pendSecondaryLocked();
        }
        IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
    }

    // Deliver ready secondary interrupters (1..2: all Transfer Rings) directly whenever
    // GIC SPI 165 is temporarily masked by an un-drained Interrupter 0 event, preventing
    // any dual-hub or setAddress poll-loop starvation between Interrupter 0 and Interrupter 1.
    static void dispatchMaskedSecondaries()
    {
        for (unsigned i = 1; i < kXhciIrCount; ++i) {
            auto state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
            Tb710fuUsbHostNub *nub = gActive;
            if (nub && gSpiMasked && nub->runtime &&
                (nub->enabledMask & (1u << i)) && !nub->sources[i].running &&
                (nub->runtime[8u * (i + 1u)] & kImanPendingEnabled) == kImanPendingEnabled) {
                Source &entry = nub->sources[i];
                const IOInterruptAction handler = entry.handler;
                OSObject *target = entry.target;
                void *refCon = entry.refCon;
                entry.running = true;
                ++entry.delivered;
                __atomic_fetch_add(&gSecondaryKicks, 1u, __ATOMIC_RELAXED);
                IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
                handler(target, refCon, nub, static_cast<int>(i));
                state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
                entry.running = false;
            }
            IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
        }
    }

    void drain(unsigned index)
    {
        for (;;) {
            const auto state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
            const bool running = sources[index].running;
            IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
            if (!running) return;
            IOSleep(1);
        }
    }

    IOReturn setSourceEnabled(int source, bool enabled)
    {
        if (static_cast<unsigned>(source) >= kXhciIrCount) return kIOReturnBadArgument;
        bool needDirectDispatch = false;
        const auto state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
        if (enabled && sources[source].handler) {
            enabledMask |= 1u << source;
        } else {
            enabledMask &= ~(1u << source);
        }
        updateSpiMask();
        // Zero-latency chaining: if a secondary interrupter already has another event
        // pending when IOKit re-enables it after WorkLoop drain, kick immediately.
        if (enabled && this == gActive) {
            if (!gSpiMasked) {
                (void)pendSecondaryLocked();
            } else if (source > 0) {
                needDirectDispatch = true;
            }
        }
        IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
        if (needDirectDispatch) {
            dispatchMaskedSecondaries();
        }
        return kIOReturnSuccess;
    }

public:
    static void route(Tb710fuUsbHostNub *nub,
                      const volatile uint32_t *rtRegs = nullptr,
                      const volatile uint32_t *op = nullptr,
                      volatile uint32_t *gic = nullptr)
    {
        const auto state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
        Tb710fuUsbHostNub *old = gActive;
        if (old && !nub && old->gicDist && old->softPending) {
            old->gicDist[kGicIcpendr] = kGicBit;
            barrier();
            old->softPending = false;
        }
        if (nub) {
            nub->runtime = rtRegs;
            nub->opRegs = op;
            nub->gicDist = gic;
            nub->softPending = false;
        }
        gActive = nub;
        updateSpiMask();
        IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
        if (old && !nub) {
            for (unsigned i = 0; i < kXhciIrCount; ++i) old->drain(i);
            const auto st2 = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
            old->enabledMask = 0;
            for (auto &source : old->sources) source = {};
            old->runtime = nullptr;
            old->opRegs = nullptr;
            old->gicDist = nullptr;
            IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, st2);
        }
    }

    static bool pollSecondary()
    {
        bool connected = false;
        bool needDirect = false;
        const auto state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
        Tb710fuUsbHostNub *nub = gActive;
        if (nub && nub->opRegs) {
            connected = ((nub->opRegs[0x400u / 4u] | nub->opRegs[0x410u / 4u]) & 1u) != 0;
            if (connected) {
                if (!gSpiMasked) {
                    (void)nub->pendSecondaryLocked();
                } else {
                    needDirect = true;
                }
            }
        }
        IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
        if (needDirect) {
            dispatchMaskedSecondaries();
        }
        return connected;
    }

    IOReturn getInterruptType(int source, int *interruptType) override
    {
        if (static_cast<unsigned>(source) >= kXhciIrCount || !interruptType) return kIOReturnBadArgument;
        *interruptType = kIOInterruptTypeLevel;
        return kIOReturnSuccess;
    }

    IOReturn registerInterrupt(int source, OSObject *t, IOInterruptAction h, void *r) override
    {
        if (static_cast<unsigned>(source) >= kXhciIrCount || !h || !runtime) return kIOReturnBadArgument;
        if (!gSpiAttached) {
            if (!armcpu_spi_attach || !armcpu_spi_mask) return kIOReturnUnsupported;
            uint32_t flags = 0;
            uint64_t token = 0;
            const int rc = armcpu_spi_attach(kUsbIrq, false, &Tb710fuUsbHostNub::spiIsr, nullptr, &flags, &token);
            if (rc != 0) return kIOReturnError;
            const auto state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
            gSpiAttached = true;
            updateSpiMask();
            IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
        }
        const auto state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
        Source &entry = sources[source];
        entry.target = t;
        entry.refCon = r;
        entry.handler = h;
        IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
        return kIOReturnSuccess;
    }

    IOReturn unregisterInterrupt(int source) override
    {
        if (static_cast<unsigned>(source) >= kXhciIrCount) return kIOReturnBadArgument;
        const auto state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
        enabledMask &= ~(1u << source);
        sources[source].handler = nullptr;
        updateSpiMask();
        IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
        drain(static_cast<unsigned>(source));
        printf("TB710FU OTG: interrupt %d unregistered\n", source);
        return kIOReturnSuccess;
    }

    IOReturn enableInterrupt(int source) override
    {
        return setSourceEnabled(source, true);
    }

    IOReturn disableInterrupt(int source) override
    {
        return setSourceEnabled(source, false);
    }

    void snapshotInterrupts(uint32_t (&delivered)[kXhciIrCount], uint32_t &enabled)
    {
        const auto state = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
        enabled = enabledMask;
        for (unsigned i = 0; i < kXhciIrCount; ++i) delivered[i] = sources[i].delivered;
        IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, state);
    }
};
OSDefineMetaClassAndStructors(Tb710fuUsbHostNub, IOService)
Tb710fuUsbHostNub *Tb710fuUsbHostNub::gActive = nullptr;
bool Tb710fuUsbHostNub::gSpiAttached = false;
bool Tb710fuUsbHostNub::gSpiMasked = false;

// ---------------------------------------------------------------------------
// IORegistry Status Service (visible via `ioreg -r -c Tb710fuOtgStatus`)
// ---------------------------------------------------------------------------
class Tb710fuOtgStatus : public IOService {
    OSDeclareDefaultStructors(Tb710fuOtgStatus)
public:
    void publishState(int mode, int role, int stage, uint32_t ucsiStatus,
                      uint32_t usbcmd, uint32_t usbsts, uint32_t portsc1, uint32_t portsc2,
                      uint32_t devCount, uint32_t ifcCount, int sparseMode, uint32_t lastVidPid,
                      const uint32_t (&irqDelivered)[kXhciIrCount], uint32_t irqEnabledMask)
    {
        setProperty("Tb710fuOtgMode", static_cast<uint64_t>(mode), 32);
        setProperty("Tb710fuOtgRole", role == kRoleHost ? "host" :
                    role == kRoleDevice ? "device" : "blocked");
        setProperty("Tb710fuOtgStage", static_cast<uint64_t>(stage), 32);
        setProperty("Tb710fuOtgUcsiStatus", static_cast<uint64_t>(ucsiStatus), 32);
        setProperty("Tb710fuOtgXhciUsbcmd", static_cast<uint64_t>(usbcmd), 32);
        setProperty("Tb710fuOtgXhciUsbsts", static_cast<uint64_t>(usbsts), 32);
        setProperty("Tb710fuOtgXhciPortsc1", static_cast<uint64_t>(portsc1), 32);
        setProperty("Tb710fuOtgXhciPortsc2", static_cast<uint64_t>(portsc2), 32);
        setProperty("Tb710fuOtgDevices", static_cast<uint64_t>(devCount), 32);
        setProperty("Tb710fuOtgInterfaces", static_cast<uint64_t>(ifcCount), 32);
        setProperty("Tb710fuOtgSparseMode", static_cast<uint64_t>(sparseMode), 32);
        setProperty("Tb710fuOtgUsb3PhyReady", Usb3Phy::state.ready);
        setProperty("Tb710fuOtgUsb3Reverse", Usb3Phy::state.reverse);
        setProperty("Tb710fuOtgUsb3ResetRequests", static_cast<uint64_t>(__atomic_load_n(&gSsResetRequests, __ATOMIC_RELAXED)), 32);
        setProperty("Tb710fuOtgUsb3ResetBefore", static_cast<uint64_t>(__atomic_load_n(&gSsResetBefore, __ATOMIC_RELAXED)), 32);
        setProperty("Tb710fuOtgUsb3ResetWrite", static_cast<uint64_t>(__atomic_load_n(&gSsResetWrite, __ATOMIC_RELAXED)), 32);
        setProperty("Tb710fuOtgLastVidPid", static_cast<uint64_t>(lastVidPid), 32);
        setProperty("Tb710fuOtgIrqCount", static_cast<uint64_t>(__atomic_load_n(&gOtgIrqCount, __ATOMIC_RELAXED)), 32);
        setProperty("Tb710fuOtgSecondaryKicks", static_cast<uint64_t>(__atomic_load_n(&gSecondaryKicks, __ATOMIC_RELAXED)), 32);
        setProperty("Tb710fuOtgDb1Count", static_cast<uint64_t>(__atomic_load_n(&gDb1Count, __ATOMIC_RELAXED)), 32);
        uint32_t irqStats[kXhciIrCount + 1u] = { irqDelivered[0], irqDelivered[1], irqDelivered[2], irqEnabledMask };
        if (OSData *d = OSData::withBytes(irqStats, sizeof(irqStats))) {
            setProperty("Tb710fuOtgIrqStats", d);
            d->release();
        }
    }
};
OSDefineMetaClassAndStructors(Tb710fuOtgStatus, IOService)

namespace {

// ---------------------------------------------------------------------------
// Role Manager & Dedicated Secondary-Interrupter Threads
// ---------------------------------------------------------------------------
static uint32_t gOtgMode = 0;
static IOLock *gRoleLock = nullptr;
static int gRoleWanted = kRoleDevice;
static int gRoleApplied = kRoleDevice;
// Only valid UCSI reports set this, under gRoleLock. A missing report or a
// peripheral that has not enumerated yet is not a cable disconnect.
static OtgDetach::Cable gCable = {};
static int gOtgStage = 0;
static uint32_t gLastUcsiStatus = 0;
static Tb710fuUsbHostNub *gHostNub = nullptr;
static IOService *gHostCtrl = nullptr;
static Tb710fuOtgStatus *gStatusSvc = nullptr;
static MmioRegion gXhciRegs = {};
static MmioRegion gGicDist = {};

static void applyLiveSparsePolicy(int mode)
{
    const bool hwSparse = sparseHwWanted(mode);
    const uint32_t swPolicy = sparseSwPolicyWanted(mode);
    if (gRoleLock) IOLockLock(gRoleLock);
    if (gHostNub) {
        if (OSData *polData = OSData::withBytes(&swPolicy, sizeof(swPolicy))) {
            gHostNub->setProperty("usb-control-request-policy", polData);
            polData->release();
        }
    }
    if (gHostCtrl) {
        gHostCtrl->setProperty("UsbHostControllerControlRequestPolicy",
                               static_cast<uint64_t>(swPolicy), 32);
    }
    if (gRoleApplied == kRoleHost) {
        MmioRegion gbl = {};
        if (mapMmio(gbl, kDwc3GlobalBase, 0x1000)) {
            const uint32_t cur = gbl.va[0x12c / 4];
            if (cur != UINT32_MAX) {
                const uint32_t next = (cur & ~kSparseControl) | (hwSparse ? kSparseControl : 0u);
                gbl.va[0x12c / 4] = next;
                barrier();
                printf("TB710FU OTG: live sparse mode=%d hw=%u sw=%u guctl=%08x->%08x\n",
                       mode, hwSparse ? 1u : 0u, swPolicy, cur, gbl.va[0x12c / 4]);
            }
            unmapMmio(gbl);
        }
    }
    if (gRoleLock) IOLockUnlock(gRoleLock);
}

static void pinUsbPortsOn()
{
    static const char *const kPortClasses[2] = { "AppleUSB20XHCIPort", "AppleUSB30XHCIPort" };
    for (unsigned c = 0; c < 2; ++c) {
        OSDictionary *match = IOService::serviceMatching(kPortClasses[c]);
        OSIterator *it = match ? IOService::getMatchingServices(match) : nullptr;
        while (OSObject *obj = it ? it->getNextObject() : nullptr) {
            if (IOService *port = OSDynamicCast(IOService, obj)) {
                (void)port->setIdleTimerPeriod(0);
                if (port->getPowerState() != 3ul) {
                    (void)port->changePowerStateTo(3);
                    (void)port->changePowerStateToPriv(3);
                }
            }
        }
        OSSafeReleaseNULL(it);
        OSSafeReleaseNULL(match);
    }
}

static void updateHostTelemetry()
{
    uint32_t usbcmd = 0, usbsts = 0, p1 = 0, p2 = 0, devCount = 0, ifcCount = 0, lastVidPid = 0, devHash = 2166136261u;
    const int sparseMode = __atomic_load_n(&gSparseRequested, __ATOMIC_ACQUIRE);
    uint32_t irqDelivered[kXhciIrCount] = {};
    uint32_t irqEnabledMask = 0;
    static uint32_t sPrevDevCount = 0xffffffffu;
    static uint32_t sPrevDevHash = 0xffffffffu;
    if (gRoleApplied != kRoleHost) {
        sPrevDevCount = 0xffffffffu;
        sPrevDevHash = 0xffffffffu;
    } else if (gXhciRegs.va) {
        const uint32_t capLen = gXhciRegs.va[0] & 0xffu;
        const volatile uint32_t *op = gXhciRegs.va + (capLen / 4u);
        usbcmd = op[0];
        usbsts = op[1];
        p1 = op[0x400 / 4];
        p2 = op[0x410 / 4];
        if (gHostNub) gHostNub->snapshotInterrupts(irqDelivered, irqEnabledMask);

        struct DevSnap {
            uint32_t vidPid;
            uint32_t loc;
            uint32_t cfg;
            char name[32];
        } snaps[8] = {};

        OSDictionary *match = IOService::serviceMatching("IOUSBHostDevice");
        OSIterator *it = match ? IOService::getMatchingServices(match) : nullptr;
        while (OSObject *obj = it ? it->getNextObject() : nullptr) {
            const uint32_t idx = devCount++;
            IORegistryEntry *e = OSDynamicCast(IORegistryEntry, obj);
            OSObject *vidObj = e ? e->copyProperty("idVendor") : nullptr;
            OSObject *pidObj = e ? e->copyProperty("idProduct") : nullptr;
            OSObject *locObj = e ? e->copyProperty("locationID") : nullptr;
            OSObject *cfgObj = e ? e->copyProperty("kUSBCurrentConfiguration") : nullptr;
            if (!cfgObj && e) cfgObj = e->copyProperty("bConfigurationValue");
            OSObject *prdObj = e ? e->copyProperty("kUSBProductString") : nullptr;
            if (!prdObj && e) prdObj = e->copyProperty("USB Product Name");
            OSNumber *vid = OSDynamicCast(OSNumber, vidObj);
            OSNumber *pid = OSDynamicCast(OSNumber, pidObj);
            OSNumber *loc = OSDynamicCast(OSNumber, locObj);
            OSNumber *cfg = OSDynamicCast(OSNumber, cfgObj);
            OSString *prd = OSDynamicCast(OSString, prdObj);
            const uint32_t vp = (vid && pid)
                ? ((vid->unsigned32BitValue() << 16) | (pid->unsigned32BitValue() & 0xffffu))
                : 0u;
            const uint32_t locVal = loc ? loc->unsigned32BitValue() : 0u;
            const uint32_t cfgVal = cfg ? cfg->unsigned32BitValue() : 0xffu;
            if (vp) lastVidPid = vp;
            devHash = (devHash ^ vp ^ locVal ^ (cfgVal << 8)) * 16777619u;
            if (idx < 8u) {
                snaps[idx].vidPid = vp;
                snaps[idx].loc = locVal;
                snaps[idx].cfg = cfgVal;
                const char *s = prd ? prd->getCStringNoCopy() : nullptr;
                if (s && s[0]) {
                    unsigned k = 0;
                    for (; k < sizeof(snaps[idx].name) - 1u && s[k]; ++k) {
                        snaps[idx].name[k] = s[k];
                    }
                    snaps[idx].name[k] = '\0';
                } else {
                    snaps[idx].name[0] = '-';
                    snaps[idx].name[1] = '\0';
                }
            }
            OSSafeReleaseNULL(prdObj);
            OSSafeReleaseNULL(cfgObj);
            OSSafeReleaseNULL(locObj);
            OSSafeReleaseNULL(pidObj);
            OSSafeReleaseNULL(vidObj);
        }
        OSSafeReleaseNULL(it);
        OSSafeReleaseNULL(match);

        OSDictionary *ifcMatch = IOService::serviceMatching("IOUSBHostInterface");
        OSIterator *ifcIt = ifcMatch ? IOService::getMatchingServices(ifcMatch) : nullptr;
        while (ifcIt && ifcIt->getNextObject()) {
            ++ifcCount;
        }
        OSSafeReleaseNULL(ifcIt);
        OSSafeReleaseNULL(ifcMatch);
        devHash = (devHash ^ (ifcCount << 16) ^ static_cast<uint32_t>(sparseMode)) * 16777619u;

        if (devCount != sPrevDevCount || devHash != sPrevDevHash) {
            sPrevDevCount = devCount;
            sPrevDevHash = devHash;
            printf("TB710FU OTG: USB bus devices=%u ifcs=%u sparse=%d last=%04x:%04x p1=%08x p2=%08x irqs=%u/%u/%u mask=%x kicks=%u db=%u/%u\n",
                   devCount, ifcCount, sparseMode, lastVidPid >> 16, lastVidPid & 0xffffu, p1, p2,
                   irqDelivered[0], irqDelivered[1], irqDelivered[2], irqEnabledMask,
                   __atomic_load_n(&gSecondaryKicks, __ATOMIC_RELAXED),
                   __atomic_load_n(&gCmdDbCount, __ATOMIC_RELAXED),
                   __atomic_load_n(&gDb1Count, __ATOMIC_RELAXED));
            for (uint32_t i = 0; i < devCount && i < 8u; ++i) {
                printf("TB710FU OTG:   dev[%u] %04x:%04x loc=%08x cfg=%02x name=%s\n",
                       i, snaps[i].vidPid >> 16, snaps[i].vidPid & 0xffffu,
                       snaps[i].loc, snaps[i].cfg, snaps[i].name);
            }
        }
    }
    if (gStatusSvc) {
        gStatusSvc->publishState(static_cast<int>(gOtgMode), gRoleApplied, gOtgStage,
                                 __atomic_load_n(&gLastUcsiStatus, __ATOMIC_ACQUIRE),
                                 usbcmd, usbsts, p1, p2, devCount, ifcCount, sparseMode, lastVidPid,
                                 irqDelivered, irqEnabledMask);
    }
}

static void secondaryIrqWorker(void *, wait_result_t)
{
    for (;;) {
        const bool connected = Tb710fuUsbHostNub::pollSecondary();
        if (connected) {
            // 1 ms cadence while a USB peripheral is attached: ~0.01% CPU, <= 1 ms mouse latency
            // and 0 ms back-to-back chaining via setSourceEnabled() for U-disk Bulk transfers.
            IOSleep(1);
        } else {
            IOSleep(50);
        }
    }
}

static bool hostNubIdle()
{
    return !gHostNub->isInactive() && !gHostNub->getClient() && !gHostNub->isOpen();
}

static bool prepareHostNub()
{
    if (gHostNub) {
        if (!hostNubIdle()) return false;
        printf("TB710FU OTG: reusing usb-host0\n");
        return true;
    }

    Tb710fuUsbHostNub *nub = OSTypeAlloc(Tb710fuUsbHostNub);
    IODeviceMemory *range = IODeviceMemory::withRange(kDwc3Base, 0x8000);
    const OSObject *rangeObj = range;
    OSArray *ranges = rangeObj ? OSArray::withObjects(&rangeObj, 1) : nullptr;
    OSData *zero = OSData::withBytes("\0\0\0\0", 4);
    if (nub && nub->init() && ranges && zero) {
        nub->setDeviceMemory(ranges);
        nub->setName("usb-host0");
        nub->setProperty("bus-number", zero);
        nub->setProperty("built-in", zero);
        if (nub->attach(IOService::getPlatform())) {
            gHostNub = nub;
            nub->registerService();
            printf("TB710FU OTG: registered persistent usb-host0\n");
        }
    }
    OSSafeReleaseNULL(ranges);
    OSSafeReleaseNULL(range);
    OSSafeReleaseNULL(zero);
    if (!gHostNub) OSSafeReleaseNULL(nub);
    return gHostNub != nullptr;
}

static bool haltXhci(volatile uint32_t *op);

static int restoreDevice(bool restoreRepeater, bool restoreController)
{
    __atomic_store_n(&gXhciPostResetPending, false, __ATOMIC_RELEASE);
    unmapMmio(gHostDwc3Gbl);
    unmapMmio(gGicDist);
    if (restoreRepeater && !repeaterSetHostMode(false)) return -34;
    if (restoreController && !switchDwc3Role(false)) return -35;
    if (Usb3Phy::state.ready) Usb3Phy::stop();
    if (gSmmuRestorePending && !ensureSmmuCoherent(false)) return -36;
    printf("TB710FU OTG: CDC mapping restored bank=%u cbar=%08x sctlr=%08x\n",
           gSmmuBank, gSmmuSavedCbar, gSmmuSavedSctlr);
    if (tb710fu_cdc_reclaim_from_host) tb710fu_cdc_reclaim_from_host();
    return 5;
}

static OtgRole hostStartFailed(int failure, bool restoreRepeater, bool restoreController)
{
    const int restored = restoreDevice(restoreRepeater, restoreController);
    printf("TB710FU OTG: host start failed stage=%d restore=%d\n", failure, restored);
    gOtgStage = restored == 5 ? failure : restored;
    return restored == 5 ? kRoleDevice : kRoleBlocked;
}

static OtgRole enterHostMode()
{
    gOtgStage = 10;
    if (!gXhciVtableReady || !gXhciMeta) {
        gOtgStage = -10;
        printf("TB710FU OTG: AppleUSBXHCI runtime subclass not ready\n");
        return kRoleDevice;
    }

    if (gHostNub && !hostNubIdle()) {
        gOtgStage = -37;
        printf("TB710FU OTG: usb-host0 unavailable, keeping CDC\n");
        return kRoleDevice;
    }

    // Wait for CDC hardware bring-up if CDC is active
    if (tb710fu_cdc_hw_ready) {
        for (unsigned i = 0; i < 100 && !tb710fu_cdc_hw_ready(); ++i) {
            IOSleep(50);
        }
    }

    // Yield CDC device driver cleanly
    if (tb710fu_cdc_yield_to_host) {
        const int yielded = tb710fu_cdc_yield_to_host();
        printf("TB710FU OTG: cdc yield=%d\n", yielded);
        if (!yielded) {
            if (tb710fu_cdc_reclaim_from_host) tb710fu_cdc_reclaim_from_host();
            gOtgStage = -12;
            return kRoleDevice;
        }
    }
    gOtgStage = 11;

    // Coherent Stage-1 WB-ISH SMMU map for SID 0x40
    if (!ensureSmmuCoherent(true)) {
        return hostStartFailed(-11, false, false);
    }
    gOtgStage = 12;

    // PM8550B eUSB2 repeater -> Host mode + WCD939x Type-C USB2 D+/D- mux enable
    if (!repeaterSetHostMode(true)) {
        return hostStartFailed(-14, true, false);
    }
    const bool wcdRev = (DpCtrl::gDp.orientation == 1u);
    const bool keepDpAux = (DpCtrl::gDp.hpdState != 0u && DpCtrl::gDp.muxCtrl >= 2u);
    (void)Wcd939x::configure(wcdRev, keepDpAux, true);
    gOtgStage = 13;

    // DWC3 core soft reset + Host mode
    if (!switchDwc3Role(true)) {
        return hostStartFailed(-13, true, true);
    }
    gOtgStage = 14;

    if (!gXhciRegs.va) {
        mapMmio(gXhciRegs, kDwc3Base, 0x4000);
    }
    if (!gGicDist.va) {
        mapMmio(gGicDist, kGicDistributor, 0x1000);
    }
    if (!gHostDwc3Gbl.va) {
        mapMmio(gHostDwc3Gbl, kDwc3GlobalBase, 0x2000);
    }
    const uint32_t capLen = gXhciRegs.va ? (gXhciRegs.va[0] & 0xffu) : 0u;
    if (capLen >= 0x20u) {
        __atomic_store_n(&gXhciCapLen, capLen, __ATOMIC_RELAXED);
    }
    const uint32_t runtimeOffset = gXhciRegs.va ? (gXhciRegs.va[0x18 / 4] & ~0x1fu) : 0u;
    if (gXhciRegs.va) gXhciDboff = gXhciRegs.va[0x14 / 4] & ~3u;

    bool started = false;

    if (gGicDist.va && capLen >= 0x20u && !(capLen & 3u) &&
        runtimeOffset && runtimeOffset <= 0x4000u - 0x20u * (kXhciIrCount + 1u) &&
        prepareHostNub()) {
        __atomic_store_n(&gXhciPostResetPending, false, __ATOMIC_RELEASE);
        __atomic_store_n(&gSsResetRequests, 0u, __ATOMIC_RELAXED);
        __atomic_store_n(&gSsResetBefore, 0u, __ATOMIC_RELAXED);
        __atomic_store_n(&gSsResetWrite, 0u, __ATOMIC_RELAXED);
        __atomic_store_n(&gSsWriteCount, 0u, __ATOMIC_RELAXED);
        for (unsigned i = 0; i < 8u; ++i) __atomic_store_n(&gSsWrites[i], 0u, __ATOMIC_RELAXED);
        const volatile uint32_t *preOp = gXhciRegs.va + capLen / 4u;
        printf("TB710FU OTG: pre-xhci ports=%08x/%08x cmd=%08x sts=%08x\n",
               preOp[0x400 / 4], preOp[0x410 / 4], preOp[0], preOp[1]);
        const int sparseMode = __atomic_load_n(&gSparseRequested, __ATOMIC_ACQUIRE);
        const uint32_t swPolicy = sparseSwPolicyWanted(sparseMode);
        Tb710fuUsbHostNub::route(gHostNub, gXhciRegs.va + runtimeOffset / 4u,
                                 gXhciRegs.va + capLen / 4u, gGicDist.va);
        gHostNub->setProperty("UsbHostControllerUSB2LPMPolicy", kOSBooleanFalse);
        gHostNub->setProperty("UsbHostControllerUSB3LPMPolicy", kOSBooleanFalse);
        if (OSData *polData = OSData::withBytes(&swPolicy, sizeof(swPolicy))) {
            gHostNub->setProperty("usb-control-request-policy", polData);
            polData->release();
        }
        OSObject *object = gXhciMeta->alloc();
        IOService *host = OSDynamicCast(IOService, object);
        if (host && host->init()) {
            // Exact v9 proven coherent DMA options matching WB-ISH SMMU bank 62 + GSBUSCFG0=0xbbbb000e.
            auto *xhciBytes = reinterpret_cast<uint8_t *>(host);
            auto *ctrlBufOpts = reinterpret_cast<uint32_t *>(xhciBytes + 0x5acu);
            auto *ioBufOpts   = reinterpret_cast<uint32_t *>(xhciBytes + 0x5b0u);
            const uint32_t prevCtrlOpts = *ctrlBufOpts;
            const uint32_t prevIoOpts   = *ioBufOpts;
            *ctrlBufOpts = prevCtrlOpts & ~0x0f00u;
            *ioBufOpts   = (prevIoOpts & ~0x0f00u) | 0x2u;
            printf("TB710FU OTG: xhci coherent DMA opts ctrl=%08x->%08x io=%08x->%08x\n",
                   prevCtrlOpts, *ctrlBufOpts, prevIoOpts, *ioBufOpts);

            host->setProperty("UsbHostControllerUSB2LPMPolicy", kOSBooleanFalse);
            host->setProperty("UsbHostControllerUSB3LPMPolicy", kOSBooleanFalse);
            host->setProperty("UsbHostControllerControlRequestPolicy",
                              static_cast<uint64_t>(swPolicy), 32);
            printf("TB710FU OTG: xhci control request policy=%u (sparseMode=%d)\n",
                   swPolicy, sparseMode);
            if (host->attach(gHostNub)) {
                started = host->start(gHostNub);
                if (!started) {
                    host->detach(gHostNub);
                } else {
                    gHostCtrl = host;
                }
            }
        }
        if (!started) {
            Tb710fuUsbHostNub::route(nullptr);
            if (!hostNubIdle() || !haltXhci(gXhciRegs.va + capLen / 4u)) {
                gHostCtrl = host;
                if (!host) OSSafeReleaseNULL(object);
                gOtgStage = -33;
                printf("TB710FU OTG: failed host still busy, blocking handoff\n");
                return kRoleBlocked;
            }
            OSSafeReleaseNULL(object);
        }
    }

    if (started) {
        __atomic_store_n(&gSecondaryKicks, 0u, __ATOMIC_RELAXED);
        gOtgStage = 20;
        // Re-verify DWC3 global/PHY registers after AppleUSBXHCI's USBCMD.HCRST:
        // HCRST can reset GUSB3PIPECTL/GUSB2PHYCFG/GSBUSCFG0/GUCTL back to defaults.
        MmioRegion gbl = {}, scratch = {};
        if (mapMmio(gbl, kDwc3GlobalBase, 0x2000) && mapMmio(scratch, kQscratchBase & ~0xfffULL, 0x1000)) {
            volatile uint32_t *qs = scratch.va + ((kQscratchBase & 0xfffULL) / 4);
            const uint32_t pipeBefore = gbl.va[0x2c0 / 4];
            const uint32_t u2Before = gbl.va[0x200 / 4];
            const uint32_t gctlBefore = gbl.va[0x110 / 4];
            const uint32_t gsbusBefore = gbl.va[0x100 / 4];
            const uint32_t guctlBefore = gbl.va[0x12c / 4];
            const uint32_t ipPost = gbl.va[0x120 / 4] >> 16;
            const bool forceGen1Post = (__atomic_load_n(&gUsb3Requested, __ATOMIC_ACQUIRE) != 1);
            applyFactoryHostRegisters(gbl.va, ipPost, true);
            // Keep SUSPHY clear unless mode 7 explicitly tests post-start SUSPHY,
            // and re-apply LLUCTL Gen1 (5 Gbps) + LU3LFPSRXTIM (300 ns U3 exit) wiped by USBCMD.HCRST!
            const uint32_t suspend = Usb3Phy::state.suspendAfterStart ? (1u << 17) : 0u;
            gbl.va[0x2c0 / 4] = (pipeBefore & ~((1u << 27) | (1u << 17))) | suspend;
            if (Usb3Phy::state.linkConfigured) {
                if (forceGen1Post) {
                    gbl.va[kLinkControl] = gbl.va[kLinkControl] | (1u << 10);
                }
                gbl.va[kLinkLfpsRxTim] = (gbl.va[kLinkLfpsRxTim] & ~kLfpsU3ExitMask) | kLfpsU3Exit300ns;
            }
            const int postSparseMode = __atomic_load_n(&gSparseRequested, __ATOMIC_ACQUIRE);
            const uint32_t postSparseBit = sparseHwWanted(postSparseMode) ? kSparseControl : 0u;
            gbl.va[0x100 / 4] = (gsbusBefore & 0x0000ffffu) | 0xbbbb0000u;
            gbl.va[0x12c / 4] = (gbl.va[0x12c / 4] & ~kSparseControl) | (1u << 14) | postSparseBit;
            barrier();
            if (Usb3Phy::state.sparseControl)
                printf("TB710FU OTG: sparse post-xhci mode=%d guctl=%08x\n",
                       postSparseMode, gbl.va[0x12c / 4]);
            volatile uint32_t *op = gXhciRegs.va + capLen / 4u;
            if (Usb3Phy::state.linkConfigured) {
                // Clear U1/U2 LPM timeouts on SS Port 2 per SM8650 snps,dis-u1/u2-entry-quirk.
                op[0x414 / 4] = op[0x414 / 4] & ~0x0001ffffu;
                barrier();
            }
            const uint32_t p1a = op[0x400 / 4], p2a = op[0x410 / 4];
            if (Usb3Phy::state.linkConfigured) {
                // Sample the controller's own LTSSM during port power-up.
                // Never echo PORTSC.PR/PED or issue a second reset behind xHCI.
                const uint32_t first = gbl.va[kLinkDebug];
                uint32_t states = 1u << ((first >> 22) & 15u), delta = 0;
                uint32_t portStates = 1u << ((p2a >> 5) & 15u), events = 0;
                for (unsigned i = 0; i < 100; ++i) {
                    if (i < 50) IODelay(50); else IOSleep(1);
                    const uint32_t link = gbl.va[kLinkDebug], port = op[0x410 / 4];
                    states |= 1u << ((link >> 22) & 15u);
                    delta |= link ^ first;
                    portStates |= 1u << ((port >> 5) & 15u);
                    events |= port & 0x00fe0013u;
                }
                printf("TB710FU OTG: USB31 ltssm=%08x->%08x changed=%08x ls=%04x pls=%04x evt=%08x pcs=%08x pwr=%08x clk=%08x extra=%08x ll=%08x\n",
                       first, gbl.va[kLinkDebug], delta, states, portStates, events,
                       Usb3Phy::read(Usb3Phy::state.phy, Usb3Phy::kPcsStatus), qs[0x58 / 4],
                       gbl.va[0x11c / 4], qs[kExtraInput], gbl.va[kLinkControl]);
            } else {
                IOSleep(50);
            }
            const uint32_t p2b = op[0x410 / 4];
            printf("TB710FU OTG: post-xhci pipe=%08x->%08x u2=%08x->%08x gctl=%08x gsbus=%08x->%08x guctl=%08x->%08x guctl1=%08x gfladj=%08x qs=%08x ports=%08x/%08x->%08x/%08x\n",
                   pipeBefore, gbl.va[0x2c0 / 4], u2Before, gbl.va[0x200 / 4],
                   gctlBefore, gsbusBefore, gbl.va[0x100 / 4], guctlBefore, gbl.va[0x12c / 4],
                   gbl.va[0x11c / 4], gbl.va[0x630 / 4], qs[0x8 / 4],
                   p1a, p2a, op[0x400 / 4], p2b);
        }
        unmapMmio(scratch);
        unmapMmio(gbl);
        pinUsbPortsOn();
        printf("TB710FU OTG: AppleUSBXHCI host controller STARTED on usb-host0!\n");
        return kRoleHost;
    }
    return hostStartFailed(-20, true, true);
}

static bool waitForPortDisconnect(volatile uint32_t *op, bool unplug)
{
    OtgDetach::Window window = {};
    for (unsigned poll = 0; poll < 150; ++poll) {
        if (window.observe(op[0x400 / 4], op[0x410 / 4], unplug)) return true;
        if (unplug && !window.samples) return false;
        IOSleep(10);
    }
    return false;
}

static bool haltXhci(volatile uint32_t *op)
{
    constexpr uint32_t runAndInterrupts = 1u | (1u << 2) | (1u << 3) | (1u << 10);
    constexpr uint32_t reset = 1u << 1;
    constexpr uint32_t notReady = 1u << 11;
    const uint32_t command = op[0];
    if (command == 0xffffffffu || (command & reset) || (op[1] & notReady)) return false;
    op[0] = command & ~runAndInterrupts;
    barrier();
    for (unsigned poll = 0; poll < 100; ++poll) {
        const uint32_t status = op[1];
        if ((status & (notReady | 1u)) == 1u && !(op[0] & (reset | runAndInterrupts)))
            return true;
        IOSleep(1);
    }
    return false;
}

static bool terminateAndWaitForDetach(IOService *service, const char *label)
{
    printf("TB710FU OTG: %s terminate begin busy=%u\n", label,
           static_cast<unsigned>(service->getBusyState()));
    if (!service->isInactive() && !service->terminate()) {
        printf("TB710FU OTG: %s termination rejected\n", label);
        return false;
    }
    printf("TB710FU OTG: %s termination requested\n", label);
    for (unsigned poll = 0; poll < 900; ++poll) {
        if (service->isInactive() && !service->getBusyState() && !service->getProvider()) {
            printf("TB710FU OTG: %s detached\n", label);
            return true;
        }
        IOSleep(10);
    }
    printf("TB710FU OTG: %s detach timeout inactive=%d busy=%u attached=%d\n",
           label, service->isInactive(), static_cast<unsigned>(service->getBusyState()),
           service->getProvider() != nullptr);
    return false;
}

static int leaveHostMode(bool unplug, unsigned epoch)
{
    if (!gHostNub || !gHostCtrl || !gXhciRegs.va) return -30;
    const unsigned capLen = gXhciRegs.va[0] & 0xffu;
    if (capLen < 0x20 || (capLen & 3u)) return -30;
    volatile uint32_t *op = gXhciRegs.va + capLen / 4;
    printf("TB710FU OTG: leave begin cmd=%08x sts=%08x ports=%08x/%08x\n",
           op[0], op[1], op[0x400 / 4], op[0x410 / 4]);
    // Do not publish Device until the debounced unplug commits. The port
    // manager can still cancel this handoff, including detach/attach/detach.
    if (!waitForPortDisconnect(op, unplug) || !DpCtrl::parkForUsb()) {
        IOSleep(50);
        return 20; // still Host; no termination, no resets, retry after DP drains
    }
    IOLockLock(gRoleLock);
    const bool wanted = unplug ? gRoleWanted == kRoleHost && gCable.stillOut(epoch)
                               : gRoleWanted == kRoleDevice && gCable.epoch == epoch;
    const bool commit = wanted && OtgDetach::quiet(op[0x400 / 4], op[0x410 / 4], unplug);
    if (commit && unplug) gRoleWanted = kRoleDevice;
    IOLockUnlock(gRoleLock);
    if (!commit) {
        DpCtrl::resumeAfterUsb();
        return 20;
    }
    if (unplug) printf("TB710FU OTG: confirmed USB3 detach, releasing lane selection\n");
    if (!terminateAndWaitForDetach(gHostCtrl, "xhci")) return -32;
    Tb710fuUsbHostNub::route(nullptr);
    printf("TB710FU OTG: IRQ route drained\n");
    for (unsigned poll = 0; poll < 200 && !hostNubIdle(); ++poll) {
        IOSleep(10);
    }
    if (!hostNubIdle()) return -37;
    printf("TB710FU OTG: usb-host0 idle, halting xhci\n");
    const bool halted = haltXhci(op);
    printf("TB710FU OTG: host detached halt=%u cmd=%08x sts=%08x\n",
           halted ? 1u : 0u, op[0], op[1]);
    if (!halted) return -33;
    printf("TB710FU OTG: xhci releasing instances=%u refs=%d\n",
           gXhciMeta->getInstanceCount(), gHostCtrl->getRetainCount());
    IOSleep(250);
    OSSafeReleaseNULL(gHostCtrl);
    printf("TB710FU OTG: xhci released, usb-host0 retained instances=%u\n",
           gXhciMeta->getInstanceCount());
    IOSleep(250);
    return restoreDevice(true, true);
}

// v19 hardware: U3 entry before the first EP0 doorbell bypasses regWrite32
// (guard writes=0). Request U0 if we observe a suspended, enabled SS port.
// Carry forward only PP/PIC/wake enables, never PED, resets or W1C flags.
static bool resumeEarlySs(volatile uint32_t *port)
{
    const uint32_t live = *port;
    if ((live & 0x800003fbu) != 0x263u) return false;
    *port = (live & 0x0e00c200u) | (1u << 16);
    barrier();
    return true;
}

// Automatic live SuperSpeed recovery when a non-DP Type-C peripheral/U-disk fails to link
// on either Root Port 2 (SS) or Root Port 1 (HS):
//   Phase 1 (~900 ms): switch PIPE->UTMI, restart QMP on opposite Type-C CC lane (!prevRev), re-lock Gen1.
//   Phase 2 (~1800 ms): run Qualcomm dwc3_msm_host_ss_powerdown while keeping AppleUSBXHCI running
//                       so stuck Type-C flash drives drop immediately onto USB 2.0 (480 Mbps) with zero commands.
static bool flipLiveUsb3Polarity()
{
    if (!Usb3Phy::state.ready) return false;
    const bool prevRev = Usb3Phy::state.reverse;
    const int usb3Mode = __atomic_load_n(&gUsb3Requested, __ATOMIC_ACQUIRE);
    const bool forceGen1 = (usb3Mode != 1);
    const bool combo = (usb3Mode == 5) || (usb3Mode == 8 && !DpCtrl::gDp.disabled);
    MmioRegion gbl = {}, scratch = {};
    bool ok = false;
    if (mapMmio(gbl, kDwc3GlobalBase, 0x2000) && mapMmio(scratch, kQscratchBase & ~0xfffULL, 0x1000)) {
        volatile uint32_t *qs = scratch.va + ((kQscratchBase & 0xfffULL) / 4);
        if ((gbl.va[0x120 / 4] >> 16) == 0x3331u) {
            (void)configureHostLink(gbl.va, qs, false, forceGen1);
        }
        (void)selectPipeClock(qs, false);
        Usb3Phy::stop();

        bool baseRev = false;
        const bool inv = Usb3Phy::orientation(baseRev) ? (baseRev == prevRev) : true;
        if (Usb3Phy::start(qs, inv, combo)) {
            Usb3Phy::state.guardEnumeration = (usb3Mode == 8);
            if ((gbl.va[0x120 / 4] >> 16) == 0x3331u &&
                configureHostLink(gbl.va, qs, true, forceGen1)) {
                if (forceGen1) gbl.va[kLinkControl] = gbl.va[kLinkControl] | (1u << 10);
                gbl.va[kLinkLfpsRxTim] = (gbl.va[kLinkLfpsRxTim] & ~kLfpsU3ExitMask) | kLfpsU3Exit300ns;
                barrier();
                ok = true;
            }
        }
        if (!Usb3Phy::state.ready) {
            (void)selectPipeClock(qs, false);
        }
        printf("TB710FU OTG: auto-flipped QMP USB3 polarity %u->%u ok=%u\n",
               prevRev ? 1u : 0u, Usb3Phy::state.reverse ? 1u : 0u, ok ? 1u : 0u);
    }
    unmapMmio(scratch);
    unmapMmio(gbl);
    return ok;
}

static void fallbackLiveUsb3ToUsb2()
{
    if (!Usb3Phy::state.ready) return;
    MmioRegion gbl = {}, scratch = {};
    if (mapMmio(gbl, kDwc3GlobalBase, 0x2000) && mapMmio(scratch, kQscratchBase & ~0xfffULL, 0x1000)) {
        volatile uint32_t *qs = scratch.va + ((kQscratchBase & 0xfffULL) / 4);
        if ((gbl.va[0x120 / 4] >> 16) == 0x3331u) {
            (void)configureHostLink(gbl.va, qs, false, true);
        }
        const auto irqState = IOSimpleLockLockDisableInterrupt(gOtgIrqLock);
        (void)selectPipeClock(qs, false);
        IOSimpleLockUnlockEnableInterrupt(gOtgIrqLock, irqState);
    }
    unmapMmio(scratch);
    unmapMmio(gbl);
    Usb3Phy::stop();
    printf("TB710FU OTG: auto-powered down idle SuperSpeed PHY -> instant USB 2.0 fallback active\n");
}

// Mode 8 enumeration window, in ~1 ms worker ticks. AppleUSBHostPort retries a
// failed SS attempt roughly every 1.4 s (v18: 8 attempts), so cover all of them.
static constexpr uint32_t kSsEnumTraceTicks = 500;
static constexpr uint32_t kSsEnumBudgetTicks = 15000;
// A failed attempt rings slot 1 once; a successful one >= 10 times (v19).
static constexpr uint32_t kSsEnumDoneDb = 4;
static constexpr uint32_t kSsMaxResumes = 64;
static constexpr uint32_t kSsResumeGapTicks = 20;

static void otgWorker(void *, wait_result_t)
{
    if (gOtgMode == 2) {
        // Force host mode after short settle so boot & Wi-Fi come up cleanly first
        IOSleep(8000);
        IOLockLock(gRoleLock);
        gRoleWanted = kRoleHost;
        IOLockUnlock(gRoleLock);
    }

    for (;;) {
        IOLockLock(gRoleLock);
        uint32_t telemetryTicks = 0;
        bool unplug = false;
        unsigned samples = 0;
        unsigned enumerationTicks = 0;
        uint32_t enumerationStates = 0, enumerationChanges = 0, maxErrors = 0;
        uint32_t initialDb = 0, initialIrq = 0;
        uint32_t firstDbPort = 0, firstDbTick = 0, firstSuspendTick = 0;
        uint32_t resumeTick = 0, lastResumeTick = 0, resumeCount = 0;
        uint32_t enumerationTick = 0, prevPls = 0;
        bool ssSeen = false;
        bool usb2Logged = false;
        bool ssFlipTried = false;
        uint32_t emptyNoDpSamples = 0;
        uint32_t states = 0;
        uint32_t events = 0;
        while (gRoleWanted == gRoleApplied) {
            uint64_t deadline;
            const bool host = gRoleApplied == kRoleHost;
            // Capture short Polling/Recovery states missed by 2 s snapshots.
            // No register writes or logging from the interrupt handler.
            const bool trace = host && Usb3Phy::state.ready && !gCable.detached && samples < 220;
            const bool enumerating = host && enumerationTicks && !gCable.detached;
            const uint32_t intervalMs = enumerating ? 1u : (trace ? 10u : (host ? 500u : 2000u));
            clock_interval_to_deadline(intervalMs, kMillisecondScale, &deadline);
            IOLockSleepDeadline(gRoleLock, &gRoleWanted, deadline, THREAD_UNINT);
            if (gRoleWanted == gRoleApplied) {
                if (host && Usb3Phy::state.ready && gXhciRegs.va) {
                    const uint32_t cap = gXhciRegs.va[0] & 0xffu;
                    const volatile uint32_t *op = gXhciRegs.va + cap / 4;
                    const uint32_t p1 = op[0x400 / 4], p2 = op[0x410 / 4];
                    if (gCable.detached && OtgDetach::quiet(p1, p2, true)) {
                        unplug = true;
                        break;
                    }
                    // Decouple USB2 (p1) and USB3 (p2) attachment so a dual-speed USB-C hub
                    // bringing up its USB2 hub first never skips SS U3-resume protection on p2.
                    if (gCable.detached) {
                        __atomic_store_n(&gSsGuard, 0u, __ATOMIC_RELEASE);
                        enumerationTicks = 0;
                        ssSeen = false;
                        usb2Logged = false;
                    } else {
                        if (!(p2 & 1u)) {
                            ssSeen = false;
                        } else if (!ssSeen) {
                            ssSeen = true;
                            initialDb = __atomic_load_n(&gDb1Count, __ATOMIC_RELAXED);
                            initialIrq = __atomic_load_n(&gOtgIrqCount, __ATOMIC_RELAXED);
                            __atomic_store_n(&gSsBlocked, 0u, __ATOMIC_RELAXED);
                            __atomic_store_n(&gSsGuard, Usb3Phy::state.guardEnumeration ? 1u : 0u, __ATOMIC_RELEASE);
                            enumerationTicks = Usb3Phy::state.guardEnumeration ? kSsEnumBudgetTicks
                                                                               : kSsEnumTraceTicks;
                            enumerationTick = prevPls = 0;
                            resumeTick = lastResumeTick = resumeCount = 0;
                            printf("TB710FU OTG: SS port connected p1=%08x p2=%08x -> arming guard=%u\n",
                                   p1, p2, Usb3Phy::state.guardEnumeration ? 1u : 0u);
                        } else if (Usb3Phy::state.guardEnumeration && !enumerating &&
                                   ((p2 >> 5) & 15u) == 3u) {
                            // Keep an active SS port/hub in U0 so post-enumeration SCSI/hub I/O
                            // never stalls on a U3 wake timeout.
                            (void)resumeEarlySs(gXhciRegs.va + (cap + 0x410u) / 4u);
                        }
                    }
                    if (enumerating && !gCable.detached) {
                        enumerationStates |= 1u << ((p2 >> 5) & 15u);
                        enumerationChanges |= p2 & 0x00fe0000u;
                        const uint32_t errors = op[0x418 / 4] & 0xffffu;
                        if (errors > maxErrors) maxErrors = errors;
                        const uint32_t db = __atomic_load_n(&gDb1Count, __ATOMIC_RELAXED);
                        const uint32_t dbDelta = db - initialDb;
                        const uint32_t tick = ++enumerationTick;
                        const uint32_t pls = (p2 >> 5) & 15u;
                        const bool suspendWake = pls == 3u &&
                            (prevPls != 3u || (resumeCount > 0u && tick - lastResumeTick >= 100u));
                        prevPls = pls;
                        if (db != initialDb && firstDbTick == 0) {
                            firstDbTick = tick;
                            firstDbPort = p2;
                        }
                        if (!firstSuspendTick && pls == 3u)
                            firstSuspendTick = tick;
                        // Resume any U3 entry during the enumeration window regardless of Slot 1
                        // doorbell activity (a dual-speed hub rings Slot 1 for USB2 while USB3
                        // enumerates on Slot 2).
                        if (Usb3Phy::state.guardEnumeration &&
                            resumeCount < kSsMaxResumes && suspendWake &&
                            (!resumeCount || tick - lastResumeTick >= kSsResumeGapTicks) &&
                            resumeEarlySs(gXhciRegs.va + (cap + 0x410u) / 4u)) {
                            if (!resumeCount) resumeTick = tick;
                            lastResumeTick = tick;
                            ++resumeCount;
                        }
                        // Leave 1 ms loop once past 3 s of clean U0 with active doorbells;
                        // steady-state 500 ms keep-awake continues above.
                        if (dbDelta >= kSsEnumDoneDb && pls == 0u && tick >= 3000u) {
                            enumerationTicks = 1;
                        }
                        --enumerationTicks;
                        const bool report = !enumerationTicks ||
                            (tick <= kSsEnumTraceTicks ? tick % 100u == 0u : tick % 1000u == 0u);
                        if (report) {
                            if (!enumerationTicks) __atomic_store_n(&gSsGuard, 0u, __ATOMIC_RELEASE);
                            const uint32_t irq = __atomic_load_n(&gOtgIrqCount, __ATOMIC_RELAXED);
                            const uint32_t pm = op[0x414 / 4], status = op[1];
                            IOLockUnlock(gRoleLock);
                            printf("TB710FU OTG: SS enum tick=%u p2=%08x pm=%08x pls=%04x changes=%08x maxLEC=%u sts=%08x dbDelta=%u irqDelta=%u firstDb=%u/%08x firstU3=%u\n",
                                   tick, p2, pm, enumerationStates, enumerationChanges, maxErrors, status,
                                   db - initialDb, irq - initialIrq, firstDbTick, firstDbPort, firstSuspendTick);
                            if (Usb3Phy::state.guardEnumeration && !enumerationTicks)
                                printf("TB710FU OTG: SS guard blocked=%u resumeTick=%u resumes=%u lastResume=%u writes=%u tick=%u dbDelta=%u\n",
                                       __atomic_load_n(&gSsBlocked, __ATOMIC_RELAXED), resumeTick,
                                       resumeCount, lastResumeTick,
                                       __atomic_load_n(&gSsWriteCount, __ATOMIC_RELAXED), tick, dbDelta);
                            IOLockLock(gRoleLock);
                        }
                        if (enumerationTicks || gRoleWanted != gRoleApplied) continue;
                    }
                    if (trace && !gCable.detached) {
                        states |= 1u << ((p2 >> 5) & 15u);
                        events |= p2 & 0x00fe0003u;
                        if ((p1 & 1u) && !usb2Logged) {
                            usb2Logged = true;
                            printf("TB710FU OTG: USB2 port connected at sample=%u ports=%08x/%08x (keeping SS watch)\n",
                                   samples, p1, p2);
                        }
                        const bool dpWanted = DpScanout::isActive() || DpCtrl::gDp.stage > 0 ||
                                              DpCtrl::gDp.hpdState != 0u || DpCtrl::gDp.muxCtrl >= 2u ||
                                              comboHasActiveUser(kComboUserDp);
                        if (((p1 | p2) & 1u) || dpWanted) {
                            emptyNoDpSamples = 0;
                        } else {
                            ++emptyNoDpSamples;
                            if (emptyNoDpSamples == 90u && !ssFlipTried) {
                                ssFlipTried = true;
                                IOLockUnlock(gRoleLock);
                                (void)flipLiveUsb3Polarity();
                                IOLockLock(gRoleLock);
                                continue;
                            } else if (emptyNoDpSamples >= 180u) {
                                emptyNoDpSamples = 0;
                                samples = 220;
                                IOLockUnlock(gRoleLock);
                                fallbackLiveUsb3ToUsb2();
                                IOLockLock(gRoleLock);
                                continue;
                            }
                        }
                        if (++samples == 220 || (p2 & 1u)) {
                            const uint32_t wc = __atomic_load_n(&gSsWriteCount, __ATOMIC_RELAXED);
                            printf("TB710FU OTG: USB3 training samples=%u plsMask=%04x events=%08x ports=%08x/%08x p2w=%u(%08x,%08x,%08x,%08x)\n",
                                   samples, states, events, p1, p2, wc,
                                   gSsWrites[0], gSsWrites[1], gSsWrites[2], gSsWrites[3]);
                            samples = 220;
                        } else if (samples % 50u) {
                            continue;
                        }
                    }
                }
                IOLockUnlock(gRoleLock);
                if (host) {
                    pinUsbPortsOn();
                    if ((++telemetryTicks % 4u) == 0u) {
                        updateHostTelemetry();
                    }
                } else {
                    updateHostTelemetry();
                }
                IOLockLock(gRoleLock);
            }
        }
        const int targetRole = unplug ? kRoleDevice : gRoleWanted;
        const unsigned epoch = gCable.epoch;
        __atomic_store_n(&gSsGuard, 0u, __ATOMIC_RELEASE);
        IOLockUnlock(gRoleLock);

        if (targetRole == kRoleHost && gRoleApplied != kRoleHost) {
            // DP stays parked from CDC ownership through all QMP/reset writes.
            // Never wait on the display gate while holding the UCSI role lock.
            gRoleApplied = enterHostMode();
            if (gRoleApplied == kRoleHost) {
                DpCtrl::resumeAfterUsb();
            } else {
                IOLockLock(gRoleLock);
                gRoleWanted = gRoleApplied;
                IOLockUnlock(gRoleLock);
            }
        } else if (targetRole == kRoleDevice && gRoleApplied == kRoleHost) {
            gOtgStage = leaveHostMode(unplug, epoch);
            if (gOtgStage == 5) {
                gRoleApplied = kRoleDevice;
                printf("TB710FU OTG: device role ready, CDC reclaim requested\n");
            } else if (gOtgStage < 0) {
                printf("TB710FU OTG: handoff stopped stage=%d\n", gOtgStage);
                IOLockLock(gRoleLock);
                gRoleApplied = gRoleWanted = kRoleBlocked;
                IOLockUnlock(gRoleLock);
            }
        }
        updateHostTelemetry();
    }
}

} // namespace

extern "C" void tb710fu_otg_meta_init(void) __asm__("__GLOBAL__sub_I_Tb710fuOtg.cpp");

extern "C" void tb710fu_otg_ucsi_update(int connected, int usb, int partner, uint32_t status)
{
    __atomic_store_n(&gLastUcsiStatus, status, __ATOMIC_RELEASE);
    if (!connected) {
        __atomic_store_n(&gOtgKnownOrient, 0xffu, __ATOMIC_RELEASE);
    }
    if (gOtgMode != 1 || !gRoleLock) return;
    // partner: 1=DFP (PC/charger), 2=UFP (peripheral), 4=Cable+UFP
    // The worker debounces unplug and checks both ports before releasing QMP.
    IOLockLock(gRoleLock);
    if (gRoleWanted == kRoleBlocked) {
        if (!gHostCtrl && (!gHostNub || hostNubIdle())) {
            printf("TB710FU OTG: usb-host0 recovered from blocked state\n");
            gRoleApplied = gRoleWanted = kRoleDevice;
        } else {
            IOLockUnlock(gRoleLock);
            return;
        }
    }
    int nextRole = gRoleWanted;
    const bool edge = gCable.update(connected != 0);
    if (connected != 0 && (partner == 2 || partner == 4)) {
        nextRole = kRoleHost;
    } else if (connected != 0 && partner == 1) {
        nextRole = kRoleDevice;
    }
    if (gRoleWanted != nextRole) {
        printf("TB710FU OTG: UCSI conn=%d usb=%d partner=%d status=%08x -> role=%s\n",
               connected, usb, partner, status, nextRole == kRoleHost ? "host" : "device");
        gRoleWanted = nextRole;
        IOLockWakeup(gRoleLock, &gRoleWanted, false);
    } else if (edge) {
        // A physical disconnect alone does not request a role change.
        IOLockWakeup(gRoleLock, &gRoleWanted, false);
    }
    IOLockUnlock(gRoleLock);
}

extern "C" void tb710fu_dp_altmode_update(uint8_t port, uint8_t orientation, uint8_t mux_ctrl,
                                          uint16_t svid, uint8_t pin_assignment,
                                          uint8_t hpd_state, uint8_t hpd_irq)
{
    __atomic_store_n(&gOtgKnownOrient, orientation <= 1u ? static_cast<uint32_t>(orientation) : 0xffu,
                     __ATOMIC_RELEASE);
    if (DpCtrl::gDp.disabled) return;
    if (!DpCtrl::gDp.started || !DpCtrl::gDp.lock) {
        DpCtrl::gDp.port = port;
        DpCtrl::gDp.orientation = orientation;
        DpCtrl::gDp.muxCtrl = mux_ctrl;
        DpCtrl::gDp.svid = svid;
        DpCtrl::gDp.pinAssignment = pin_assignment;
        DpCtrl::gDp.hpdState = hpd_state;
        DpCtrl::gDp.hpdIrq = hpd_irq;
        DpCtrl::gDp.altNotifyCount++;
        DpCtrl::gDp.workPending = true;
        return;
    }
    IOLockLock(DpCtrl::gDp.lock);
    const bool linkCfgChanged = (DpCtrl::gDp.port != port) ||
                                (DpCtrl::gDp.orientation != orientation) ||
                                (DpCtrl::gDp.muxCtrl != mux_ctrl) ||
                                (DpCtrl::gDp.svid != svid) ||
                                (DpCtrl::gDp.pinAssignment != pin_assignment);
    const bool newConfig = linkCfgChanged || DpCtrl::gDp.hpdState != hpd_state;
    const bool changed = newConfig || hpd_irq != 0u;
    DpCtrl::gDp.port = port;
    DpCtrl::gDp.orientation = orientation;
    DpCtrl::gDp.muxCtrl = mux_ctrl;
    DpCtrl::gDp.svid = svid;
    DpCtrl::gDp.pinAssignment = pin_assignment;
    DpCtrl::gDp.hpdState = hpd_state;
    DpCtrl::gDp.hpdIrq = hpd_irq;
    DpCtrl::gDp.altNotifyCount++;
    if (changed) {
        /* Never let a following HPD IRQ coalesce away an unplug or mode change. */
        if (newConfig) DpCtrl::gDp.faultHold = 0;
        DpCtrl::gDp.retrainReq |= newConfig;
        DpCtrl::gDp.workPending = true;
        IOLockWakeup(DpCtrl::gDp.lock, &DpCtrl::gDp.workPending, false);
    }
    IOLockUnlock(DpCtrl::gDp.lock);
}

extern "C" void tb710fu_otg_start(void)
{
    uint32_t mode = 1;
    (void)PE_parse_boot_argn("tb710fu-otg", &mode, sizeof(mode));
    if (!mode) {
        return;
    }
    gOtgMode = mode;
    gOtgStage = 1;

    // Load AppleUSBXHCI kext so its OSMetaClass is registered
    const OSReturn loadRc = OSKextLoadKextWithIdentifier(kXhciBundle);
    const OSSymbol *sym = OSSymbol::withCString("AppleUSBXHCI");
    const OSMetaClass *xhciMeta = sym ? OSMetaClass::getMetaClassWithName(sym) : nullptr;
    OSSafeReleaseNULL(sym);
    printf("TB710FU OTG: mode=%u AppleUSBXHCI load=%x meta=%p size=0x%x\n",
           mode, loadRc, xhciMeta, xhciMeta ? xhciMeta->getClassSize() : 0u);

    const auto allocationType = xhciAllocationType();
    if (!allocationType) {
        printf("TB710FU OTG: AppleUSBXHCI allocation type unavailable, keeping CDC\n");
        gOtgStage = -4;
        return;
    }
    printf("TB710FU OTG: allocation type=%s size=%u\n",
           allocationType->kt_zv.zv_name, kalloc_type_size(allocationType));
    if (!xhciMeta || !buildXhciVtable(xhciMeta)) {
        gOtgStage = -2;
        return;
    }

    // Register dynamic Tb710fuXhciMetaClass
    static uint8_t gXhciMetaStorage[sizeof(Tb710fuXhciMetaClass)] __attribute__((aligned(16)));
    extern kmod_info_t g_kernel_kmod_info;
    void *h = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (h) {
        gXhciMeta = new (gXhciMetaStorage) Tb710fuXhciMetaClass(xhciMeta, allocationType);
        const OSReturn postRc = OSMetaClass::postModLoad(h);
        if (postRc != kOSReturnSuccess) {
            printf("TB710FU OTG: postModLoad failed %x\n", postRc);
            gOtgStage = -3;
            return;
        }
    }

    // Publish status IOService on IOResources
    if (IOService *res = IOService::getResourceService()) {
        gStatusSvc = OSTypeAlloc(Tb710fuOtgStatus);
        if (gStatusSvc && gStatusSvc->init() && gStatusSvc->attach(res)) {
            gStatusSvc->setName("Tb710fuOtgStatus");
            gStatusSvc->registerService();
        } else {
            OSSafeReleaseNULL(gStatusSvc);
        }
    }

    gRoleLock = IOLockAlloc();
    if (!gComboPhyLock) gComboPhyLock = IOLockAlloc();
    registerUsb3Control();
    DpCtrl::start();
    gOtgStage = 5;
    updateHostTelemetry();

    thread_t th = nullptr;
    gOtgIrqLock = IOSimpleLockAlloc();
    if (gRoleLock && gOtgIrqLock && kernel_thread_start(otgWorker, nullptr, &th) == KERN_SUCCESS) {
        thread_deallocate(th);
        thread_t irqTh = nullptr;
        if (kernel_thread_start(secondaryIrqWorker, nullptr, &irqTh) == KERN_SUCCESS) {
            thread_deallocate(irqTh);
        }
        printf("TB710FU OTG: role manager started (mode=%u)\n", mode);
    }
}
