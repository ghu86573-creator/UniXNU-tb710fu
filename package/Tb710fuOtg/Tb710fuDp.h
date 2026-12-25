/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * TB710FU (SM8650) USB-C DisplayPort Alt-Mode controller driver (mdss_dp0 @ 0x0af54000).
 * Register sequences, clock gating safety, MSA MVID/NVID, and 32.32 fixed-point TU calculation
 * verified 1:1 against Linux v6.10 drivers/gpu/drm/msm/dp/{dp_ctrl.c,dp_catalog.c,dp_reg.h}.
 */
#pragma once

#include "Tb710fuDpPhy.h"
#include "Tb710fuDpScanout.h"

namespace DpCtrl {

constexpr uint64_t kMdssHwBase = 0x0ae00000ULL;
constexpr uint32_t kMdssHwBytes = 0x1000u;
constexpr uint32_t kRegMdssHwIntrEn = 0x0010u;
constexpr uint32_t kMdssIntrDp0Bit = (1u << 12); /* dtbo_12: qcom,dp_display interrupts = <12 0> */

constexpr uint64_t kDpBase = 0x0af54000ULL;
constexpr uint32_t kDpBytes = 0x4000u;

/* Sub-block offsets within 0x0af54000 */
constexpr uint32_t kAhb = 0x0000u;
constexpr uint32_t kAux = 0x0200u;
constexpr uint32_t kLink = 0x1000u;
constexpr uint32_t kP0 = 0x2000u;

/* AHB registers */
constexpr uint32_t kRegHwVersion = 0x00u;
constexpr uint32_t kRegSwReset = 0x10u;
constexpr uint32_t kRegPhyCtrl = 0x14u;
constexpr uint32_t kRegClkCtrl = 0x18u;
constexpr uint32_t kRegIntrStatus = 0x20u;
constexpr uint32_t kRegIntrStatus2 = 0x24u;
constexpr uint32_t kRegIntrStatus3 = 0x28u;
constexpr uint32_t kRegIntrMask4 = 0x34u;
constexpr uint32_t kRegIntrMask5 = 0x38u;

/* HPD & AUX registers (relative to kAux) */
constexpr uint32_t kRegHpdCtrl = 0x00u;
constexpr uint32_t kRegHpdIntStatus = 0x04u;
constexpr uint32_t kRegHpdIntAck = 0x08u;
constexpr uint32_t kRegHpdIntMask = 0x0cu;
constexpr uint32_t kRegHpdRefTimer = 0x18u;
constexpr uint32_t kRegHpdPlugTime = 0x1cu;
constexpr uint32_t kRegHpdTimer = 0x20u;
constexpr uint32_t kRegAuxCtrl = 0x30u;
constexpr uint32_t kRegAuxData = 0x34u;
constexpr uint32_t kRegAuxTransCtrl = 0x38u;
constexpr uint32_t kRegTimeoutCount = 0x3cu;
constexpr uint32_t kRegAuxLimits = 0x40u;
constexpr uint32_t kRegAuxPhyIntClr = 0x4cu;
constexpr uint32_t kRegAuxPhyIntSt = 0xbcu;

/* Link registers (relative to kLink) */
constexpr uint32_t kRegMainlinkCtrl = 0x00u;
constexpr uint32_t kRegStateCtrl = 0x04u;
constexpr uint32_t kRegConfigCtrl = 0x08u;
constexpr uint32_t kRegSwMvid = 0x10u;
constexpr uint32_t kRegSwNvid = 0x18u;
constexpr uint32_t kRegTotalHorVer = 0x1cu;
constexpr uint32_t kRegStartHorVer = 0x20u;
constexpr uint32_t kRegSyncWidthPol = 0x24u;
constexpr uint32_t kRegActiveHorVer = 0x28u;
constexpr uint32_t kRegMisc1Misc0 = 0x2cu;
constexpr uint32_t kRegValidBoundary = 0x30u;
constexpr uint32_t kRegValidBoundary2 = 0x34u;
constexpr uint32_t kRegLaneMapping = 0x38u;
constexpr uint32_t kRegMainlinkReady = 0x40u;
constexpr uint32_t kRegMainlinkLevels = 0x44u;
constexpr uint32_t kRegTu = 0x4cu;

/* P0 stream registers (relative to kP0) */
constexpr uint32_t kRegBistEnable = 0x00u;
constexpr uint32_t kRegTimingEngineEn = 0x10u;
constexpr uint32_t kRegIntfConfig = 0x14u;
constexpr uint32_t kRegIntfHsyncCtl = 0x18u;
constexpr uint32_t kRegIntfVsyncPerF0 = 0x1cu;
constexpr uint32_t kRegIntfVsyncPwF0 = 0x24u;
constexpr uint32_t kRegIntfDispVStartF0 = 0x2cu;
constexpr uint32_t kRegIntfDispVEndF0 = 0x34u;
constexpr uint32_t kRegIntfActVStartF0 = 0x3cu;
constexpr uint32_t kRegIntfActVEndF0 = 0x44u;
constexpr uint32_t kRegIntfDispHctl = 0x4cu;
constexpr uint32_t kRegIntfActHctl = 0x50u;
constexpr uint32_t kRegIntfPolCtl = 0x58u;
constexpr uint32_t kRegTpgMainCtrl = 0x60u;
constexpr uint32_t kRegTpgVideoCfg = 0x64u;
constexpr uint32_t kRegDscDto = 0x7cu;

/* INTR_STATUS bits */
constexpr uint32_t kIntrAuxDone = 1u << 3;
constexpr uint32_t kIntrWrongAddr = 1u << 6;
constexpr uint32_t kIntrTimeout = 1u << 9;
constexpr uint32_t kIntrNackDefer = 1u << 12;
constexpr uint32_t kIntrWrongCnt = 1u << 15;
constexpr uint32_t kIntrI2cNack = 1u << 18;
constexpr uint32_t kIntrI2cDefer = 1u << 21;
constexpr uint32_t kIntrAuxErr = 1u << 27;
constexpr uint32_t kIntrAuxAll = kIntrAuxDone | kIntrWrongAddr | kIntrTimeout |
                                 kIntrNackDefer | kIntrWrongCnt | kIntrI2cNack |
                                 kIntrI2cDefer | kIntrAuxErr;
/* ACK & MASK bits in REG_DP_INTR_STATUS..3 per msm_drm.ko dp_catalog_ctrl_enable_irq (0x10240)
 * & dp_catalog_aux_get_irq (0xf108): MDSS DP v1.5 gates internal STATUS bit latching on MASK!
 * Top-level MDSS_HW_INTR_EN bit 12 (0x0ae00010) is masked so internal latching never triggers GIC IRQ. */
constexpr uint32_t kIntrAckMask = 0x12492490u;
constexpr uint32_t kIntrStatus1Mask = 0x24924920u;
constexpr uint32_t kIntrStatus2Mask = 0x40000924u;
constexpr uint32_t kIntrStatus3Mask = 0x24924000u;

/* MAINLINK_CTRL bits (dp_reg.h + dp_catalog.c) */
constexpr uint32_t kMainlinkEnable = 0x00000001u;
constexpr uint32_t kMainlinkReset  = 0x00000002u;
constexpr uint32_t kMainlinkFlushPeriph = (3u << 23); /* DP_MAINLINK_FLUSH_MODE_SDE_PERIPH_UPDATE */
constexpr uint32_t kMainlinkFbBoundary  = 0x02000000u; /* DP_MAINLINK_FB_BOUNDARY_SEL */

struct ModeTiming {
    uint32_t pclkKhz;
    uint32_t hActive, hBlank, hFront, hSync;
    uint32_t vActive, vBlank, vFront, vSync;
    uint32_t refreshHz;
    bool hSyncNeg, vSyncNeg;
    bool valid;
};

struct State {
    MmioRegion dp;
    MmioRegion mdssHw;
    IOLock *lock;
    bool started;
    bool mapped;
    bool workPending;
    bool retrainReq;
    bool bistWanted;
    bool bistActive;
    bool scanoutWanted;
    bool scanoutActive;

    /* AltMode state from PMIC GLINK */
    uint8_t port;
    uint8_t orientation; /* 0=normal, 1=reverse, 2=none */
    uint8_t muxCtrl;
    uint16_t svid;
    uint8_t pinAssignment;
    uint8_t hpdState;
    uint8_t hpdIrq;
    uint32_t altNotifyCount;

    /* Hardware & link state */
    uint32_t hwVersion;
    int stage; /* 0=idle, 1=aux, 2=dpcd, 3=edid, 4=trained, 5=video/bist, <0=error */
    int lastErr;
    uint8_t dpcd[16];
    uint8_t edid[256];
    uint32_t edidBytes;
    bool edidValid;
    char monitorName[16];
    ModeTiming mode;
    uint32_t trainedRateMbps;
    uint32_t trainedLanes;
    bool trainedEnhanced;
    uint8_t swingLvl;
    uint8_t preLvl;

    /* Persistent black-box snapshot of the most recent DP AltMode session (NEVER wiped on unplug!) */
    struct LastSession {
        uint32_t seq;
        int maxStage;
        int finalStage;
        int lastNonZeroErr;
        uint8_t altOrient;
        uint8_t altMux;
        uint8_t altPin;
        uint8_t altHpd;
        uint32_t altCnt;
        uint32_t hwVer;
        uint32_t mdssGdsc;
        uint32_t hpdIntSt;
        uint32_t intrSt;
        uint32_t auxPhyInt;
        uint32_t dpPhySt;
        uint32_t cReady;
        uint32_t cmnSt;
        uint32_t mainlinkReady;
        uint8_t dpcd[16];
        uint8_t sinkCount;
        uint8_t linkStatus[6];
        bool edidOk;
        uint32_t edidBytes;
        char monitor[16];
        uint32_t hAct;
        uint32_t vAct;
        uint32_t refresh;
        uint32_t pclkKhz;
        uint32_t trainedLanes;
        uint32_t trainedRateMbps;
        uint8_t swing;
        uint8_t pre;
        uint8_t ssc;
        uint32_t maxFrames;
    } hist;
};

static State gDp = {};
static struct sysctl_oid gDpStatusOid;
static struct sysctl_oid gDpBistOid;
static struct sysctl_oid gDpRetrainOid;
static struct sysctl_oid gDpScanoutOid;

static inline uint32_t rd(uint32_t off) { return gDp.dp.va[off / 4u]; }
static inline void wr(uint32_t off, uint32_t v) { gDp.dp.va[off / 4u] = v; barrier(); }

/* Mask DP0 (bit 12) at MDSS_HW_INTR_EN (0x0ae00010) so internal DP_INTR_STATUS / HPD_INT_MASK
 * status latching can be enabled 1:1 with msm_drm.ko without firing an unhandled MDSS GIC interrupt. */
static void maskMdssDp0CombinerIrq() {
    if (!gDp.mdssHw.va) return;
    const uint32_t cur = gDp.mdssHw.va[kRegMdssHwIntrEn / 4u];
    if ((cur & kMdssIntrDp0Bit) != 0u) {
        gDp.mdssHw.va[kRegMdssHwIntrEn / 4u] = cur & ~kMdssIntrDp0Bit;
        barrier();
    }
}

/* Matches dp_catalog_ctrl_enable_irq (0x10240) in Lenovo TB710FU msm_drm.ko 1:1 */
static void dpEnableCtrlIrq(bool enable) {
    if (!gDp.mapped || !DpPhy::gPhy.auxClkOn) return;
    maskMdssDp0CombinerIrq();
    if (enable) {
        wr(kAhb + kRegIntrStatus, kIntrStatus1Mask);
        wr(kAhb + kRegIntrStatus2, kIntrStatus2Mask);
        wr(kAhb + kRegIntrStatus3, kIntrStatus3Mask);
        wr(kAhb + kRegIntrMask4, 0x24u);
        wr(kAhb + kRegIntrMask5, 0x4ccu);
    } else {
        wr(kAhb + kRegIntrStatus, 0u);
        wr(kAhb + kRegIntrStatus2, 0u);
        wr(kAhb + kRegIntrStatus3, 0u);
        wr(kAhb + kRegIntrMask4, 0u);
        wr(kAhb + kRegIntrMask5, 0u);
        wr(kAhb + kRegIntrStatus, kIntrAckMask);
    }
}

static void auxClearHwIrq() {
    if (!gDp.mapped || !DpPhy::gPhy.auxClkOn) return;
    DpPhy::clearAuxHwIrq();
    const uint32_t st = rd(kAhb + kRegIntrStatus) & kIntrAuxAll;
    wr(kAhb + kRegIntrStatus, ((st << 1) & kIntrAckMask) | kIntrStatus1Mask);
}

/* Matches dp_catalog_hpd_config_hpd() (0x126b4) in msm_drm.ko (MDSS_HW_INTR_EN bit 12 masked) */
static void dpConfigHpd(bool enable) {
    if (!gDp.mapped || !DpPhy::gPhy.auxClkOn) return;
    maskMdssDp0CombinerIrq();
    if (enable) {
        const uint32_t ref = rd(kAux + kRegHpdRefTimer);
        wr(kAux + kRegHpdIntAck, 0x0fu);
        wr(kAux + kRegHpdIntMask, 0x0fu);
        wr(kAux + kRegHpdRefTimer, ref | 0x10000u);
        wr(kAux + kRegHpdPlugTime, 0x03e800fau);
        wr(kAux + kRegHpdTimer, 0x01f407d0u);
        wr(kAux + kRegHpdCtrl, 0x01u);
    } else {
        wr(kAux + kRegHpdIntMask, 0x00u);
        wr(kAux + kRegHpdCtrl, 0x00u);
    }
}

static void auxResetAndEnable() {
    if (!gDp.mapped || !DpPhy::gPhy.auxClkOn) return;
    wr(kAux + kRegAuxCtrl, 0x02u);
    IODelay(1100);
    wr(kAux + kRegAuxCtrl, 0x00u);
    wr(kAux + kRegTimeoutCount, 0xffffu);
    wr(kAux + kRegAuxLimits, 0xffffu);
    wr(kAux + kRegAuxCtrl, 0x01u);
    auxClearHwIrq();
}

static int auxTransferOnce(bool native, bool isRead, uint32_t addr, uint8_t *buf, uint32_t size,
                           bool noSendAddr, bool noSendStop) {
    if (!gDp.mapped || !DpPhy::gPhy.auxClkOn || size == 0u || size > 16u) return -22;
    uint8_t hdr[4];
    hdr[0] = static_cast<uint8_t>(((addr >> 16) & 0x0fu) | (isRead ? 0x10u : 0x00u));
    hdr[1] = static_cast<uint8_t>((addr >> 8) & 0xffu);
    hdr[2] = static_cast<uint8_t>(addr & 0xffu);
    hdr[3] = static_cast<uint8_t>((size - 1u) & 0xffu);

    const uint32_t txLen = isRead ? 0u : size;
    for (uint32_t i = 0; i < 4u + txLen; ++i) {
        const uint8_t b = (i < 4u) ? hdr[i] : buf[i - 4u];
        uint32_t reg = (static_cast<uint32_t>(b) << 8) & 0xff00u;
        if (i == 0u) reg |= 0x80000000u; /* INDEX_WRITE, index=0 */
        wr(kAux + kRegAuxData, reg);
    }

    wr(kAux + kRegAuxTransCtrl, 0u);
    auxClearHwIrq();

    uint32_t ctrl = 0x200u; /* GO */
    if (!native) {
        ctrl |= 0x100u; /* I2C */
        if (noSendAddr) ctrl |= 0x400u;
        if (noSendStop) ctrl |= 0x800u;
    }
    wr(kAux + kRegAuxTransCtrl, ctrl);

    uint32_t st = 0u;
    for (unsigned i = 0; i < 500u; ++i) {
        st = rd(kAhb + kRegIntrStatus) & kIntrAuxAll;
        if (st) break;
        IODelay(100);
    }
    wr(kAux + kRegAuxTransCtrl, ctrl & ~0x200u);
    if (st) wr(kAhb + kRegIntrStatus, ((st << 1) & kIntrAckMask) | kIntrStatus1Mask);

    if (!st || (st & kIntrTimeout)) return -60;
    if (st & (kIntrAuxErr | kIntrWrongAddr | kIntrWrongCnt)) {
        auxClearHwIrq();
        return -5;
    }
    if (st & (kIntrNackDefer | kIntrI2cDefer)) return -11; /* retryable DEFER */
    if (st & kIntrI2cNack) return -6;
    if (!(st & kIntrAuxDone)) return -5;

    if (isRead) {
        wr(kAux + kRegAuxData, 0x80000001u); /* INDEX_WRITE | READ */
        (void)rd(kAux + kRegAuxData);        /* discard first dummy read */
        for (uint32_t i = 0; i < size; ++i) {
            const uint32_t d = rd(kAux + kRegAuxData);
            buf[i] = static_cast<uint8_t>((d >> 8) & 0xffu);
        }
    }
    return static_cast<int>(size);
}

static int auxDpcdRead(uint32_t addr, uint8_t *buf, uint32_t size) {
    for (int retry = 0; retry < 12; ++retry) {
        const int rc = auxTransferOnce(true, true, addr, buf, size, false, false);
        if (rc >= 0) return rc;
        if (rc != -11 && rc != -60) return rc;
        IODelay(600);
    }
    return -11;
}

static int auxDpcdWrite(uint32_t addr, const uint8_t *buf, uint32_t size) {
    uint8_t tmp[16];
    if (size > sizeof(tmp)) return -22;
    memcpy(tmp, buf, size);
    for (int retry = 0; retry < 12; ++retry) {
        const int rc = auxTransferOnce(true, false, addr, tmp, size, false, false);
        if (rc >= 0) return rc;
        if (rc != -11 && rc != -60) return rc;
        IODelay(600);
    }
    return -11;
}

static bool readEdidBlocks(uint8_t out[256], uint32_t &outBytes) {
    outBytes = 0u;
    uint8_t offset = 0u;
    int rc = -1;
    for (int retry = 0; retry < 8; ++retry) {
        rc = auxTransferOnce(false, false, 0x50u, &offset, 1u, false, true);
        if (rc >= 0) break;
        IODelay(1000);
    }
    if (rc < 0) return false;
    for (uint32_t pos = 0; pos < 128u; pos += 16u) {
        const bool last = (pos + 16u >= 128u);
        rc = -1;
        for (int retry = 0; retry < 8; ++retry) {
            rc = auxTransferOnce(false, true, 0x50u, out + pos, 16u, pos > 0u, !last);
            if (rc >= 0) break;
            IODelay(1000);
        }
        if (rc < 0) return false;
    }
    static constexpr uint8_t kHdr[8] = {0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00};
    if (memcmp(out, kHdr, 8) != 0) return false;
    uint8_t sum0 = 0;
    for (int i = 0; i < 128; ++i) sum0 = static_cast<uint8_t>(sum0 + out[i]);
    if (sum0 != 0u) return false;
    outBytes = 128u;

    /* Read CEA-861 Extension Block 1 (bytes 128..255) if advertised */
    if (out[126] >= 1u) {
        uint8_t off128 = 128u;
        rc = -1;
        for (int retry = 0; retry < 6; ++retry) {
            rc = auxTransferOnce(false, false, 0x50u, &off128, 1u, false, true);
            if (rc >= 0) break;
            IODelay(800);
        }
        if (rc >= 0) {
            bool extOk = true;
            for (uint32_t pos = 128u; pos < 256u; pos += 16u) {
                const bool last = (pos + 16u >= 256u);
                rc = -1;
                for (int retry = 0; retry < 6; ++retry) {
                    rc = auxTransferOnce(false, true, 0x50u, out + pos, 16u, pos > 128u, !last);
                    if (rc >= 0) break;
                    IODelay(800);
                }
                if (rc < 0) {
                    extOk = false;
                    break;
                }
            }
            if (extOk) {
                uint8_t sum1 = 0;
                for (int i = 128; i < 256; ++i) sum1 = static_cast<uint8_t>(sum1 + out[i]);
                if (sum1 == 0u) outBytes = 256u;
            }
        }
    }
    return true;
}

static ModeTiming makeStandard1080p60() {
    ModeTiming m = {};
    m.pclkKhz = 148500u;
    m.hActive = 1920u; m.hBlank = 280u; m.hFront = 88u; m.hSync = 44u;
    m.vActive = 1080u; m.vBlank = 45u;  m.vFront = 4u;  m.vSync = 5u;
    m.refreshHz = 60u;
    m.hSyncNeg = false; m.vSyncNeg = false;
    m.valid = true;
    return m;
}

static ModeTiming makeStandard720p60() {
    ModeTiming m = {};
    m.pclkKhz = 74250u;
    m.hActive = 1280u; m.hBlank = 370u; m.hFront = 110u; m.hSync = 40u;
    m.vActive = 720u;  m.vBlank = 30u;  m.vFront = 5u;   m.vSync = 5u;
    m.refreshHz = 60u;
    m.hSyncNeg = false; m.vSyncNeg = false;
    m.valid = true;
    return m;
}

static bool parseDtdAt(const uint8_t *d, ModeTiming &m) {
    memset(&m, 0, sizeof(m));
    const uint32_t pclk10k = static_cast<uint32_t>(d[0]) | (static_cast<uint32_t>(d[1]) << 8);
    if (pclk10k == 0u) return false;
    if ((d[17] & 0x80u) != 0u) return false; /* skip interlaced DTDs */
    m.pclkKhz = pclk10k * 10u;
    m.hActive = static_cast<uint32_t>(d[2]) | ((static_cast<uint32_t>(d[4]) & 0xf0u) << 4);
    m.hBlank  = static_cast<uint32_t>(d[3]) | ((static_cast<uint32_t>(d[4]) & 0x0fu) << 8);
    m.vActive = static_cast<uint32_t>(d[5]) | ((static_cast<uint32_t>(d[7]) & 0xf0u) << 4);
    m.vBlank  = static_cast<uint32_t>(d[6]) | ((static_cast<uint32_t>(d[7]) & 0x0fu) << 8);
    m.hFront  = static_cast<uint32_t>(d[8]) | ((static_cast<uint32_t>(d[11]) & 0xc0u) << 2);
    m.hSync   = static_cast<uint32_t>(d[9]) | ((static_cast<uint32_t>(d[11]) & 0x30u) << 4);
    m.vFront  = (static_cast<uint32_t>(d[10]) >> 4) | ((static_cast<uint32_t>(d[11]) & 0x0cu) << 2);
    m.vSync   = (static_cast<uint32_t>(d[10]) & 0x0fu) | ((static_cast<uint32_t>(d[11]) & 0x03u) << 4);
    m.hSyncNeg = (d[17] & 0x02u) == 0u;
    m.vSyncNeg = (d[17] & 0x04u) == 0u;
    const uint64_t totalPx = static_cast<uint64_t>(m.hActive + m.hBlank) *
                             static_cast<uint64_t>(m.vActive + m.vBlank);
    if (m.hActive < 640u || m.vActive < 480u || m.hSync == 0u || m.vSync == 0u ||
        m.hBlank <= m.hFront + m.hSync || m.vBlank <= m.vFront + m.vSync || totalPx == 0u) {
        return false;
    }
    m.refreshHz = static_cast<uint32_t>((static_cast<uint64_t>(m.pclkKhz) * 1000ULL + totalPx / 2ULL) / totalPx);
    m.valid = (m.refreshHz >= 24u && m.refreshHz <= 144u);
    return m.valid;
}

/* Select the highest-resolution EDID timing that fits both SM8650 single Layer Mixer LM_4
 * (hActive <= 2560) and the trained/available DP link pixel clock budget (maxPclkKhz). */
static void selectBestMode(const uint8_t *e, uint32_t edidBytes, uint32_t maxPclkKhz,
                           ModeTiming &outMode, char nameOut[16]) {
    strlcpy(nameOut, "DP-Monitor", 16);
    if (edidBytes >= 128u) {
        for (int off = 54; off <= 108; off += 18) {
            if (e[off] == 0 && e[off + 1] == 0 && e[off + 2] == 0 && e[off + 3] == 0xfc) {
                int j = 0;
                for (int k = 0; k < 13 && j < 15; ++k) {
                    const char c = static_cast<char>(e[off + 5 + k]);
                    if (c == '\n' || c == '\r' || c == '\0') break;
                    if (c >= 32 && c < 127) nameOut[j++] = c;
                }
                while (j > 0 && nameOut[j - 1] == ' ') --j;
                if (j > 0) nameOut[j] = '\0';
            }
        }
    }

    ModeTiming best = {};
    uint64_t bestScore = 0ULL;
    auto consider = [&](const ModeTiming &cand, bool preferred) {
        if (!cand.valid || cand.hActive > 2560u || cand.pclkKhz > maxPclkKhz) return;
        /* Prefer higher pixel resolution, and prefer 50..65 Hz standard refresh */
        uint64_t score = static_cast<uint64_t>(cand.hActive) * static_cast<uint64_t>(cand.vActive);
        if (cand.refreshHz >= 50u && cand.refreshHz <= 65u) score += 500000ULL;
        if (preferred) score += 250000ULL;
        if (score > bestScore) {
            bestScore = score;
            best = cand;
        }
    };

    if (edidBytes >= 128u) {
        for (int off = 54; off <= 108; off += 18) {
            ModeTiming dtd = {};
            if (parseDtdAt(e + off, dtd)) {
                consider(dtd, off == 54);
            }
        }
    }
    if (edidBytes >= 256u && e[128] == 0x02u) {
        const uint8_t dtdStart = e[130];
        if (dtdStart >= 4u && dtdStart <= 110u) {
            for (uint32_t off = 128u + dtdStart; off + 18u <= 255u; off += 18u) {
                ModeTiming dtd = {};
                if (parseDtdAt(e + off, dtd)) {
                    consider(dtd, false);
                }
            }
        }
    }

    if (best.valid) {
        outMode = best;
        return;
    }
    /* Every DP / HDMI 1080p/2K/4K display supports CEA-861 VIC 16 (1080p60) or VIC 4 (720p60) */
    const ModeTiming m1080 = makeStandard1080p60();
    if (m1080.pclkKhz <= maxPclkKhz) {
        outMode = m1080;
    } else {
        outMode = makeStandard720p60();
    }
}

static bool crDone(const uint8_t st[6], uint32_t lanes) {
    for (uint32_t i = 0; i < lanes; ++i) {
        const uint8_t b = (st[i / 2u] >> ((i & 1u) * 4u)) & 0x0fu;
        if ((b & 0x01u) == 0u) return false;
    }
    return true;
}

static bool eqDone(const uint8_t st[6], uint32_t lanes) {
    if ((st[2] & 0x01u) == 0u) return false; /* INTERLANE_ALIGN_DONE */
    for (uint32_t i = 0; i < lanes; ++i) {
        const uint8_t b = (st[i / 2u] >> ((i & 1u) * 4u)) & 0x0fu;
        if ((b & 0x07u) != 0x07u) return false;
    }
    return true;
}

static void extractAdjust(const uint8_t st[6], uint32_t lanes, uint8_t &vOut, uint8_t &pOut) {
    uint8_t v = 0u, p = 0u;
    for (uint32_t i = 0; i < lanes; ++i) {
        const uint8_t adj = (st[4u + (i / 2u)] >> ((i & 1u) * 4u)) & 0x0fu;
        const uint8_t lv = adj & 0x03u;
        const uint8_t lp = (adj >> 2) & 0x03u;
        if (lv > v) v = lv;
        if (lp > p) p = lp;
    }
    if (v + p > 3u) p = static_cast<uint8_t>(3u - v);
    vOut = v;
    pOut = p;
}

static inline uint32_t buildConfigCtrl(uint32_t lanes, bool enhanced, bool assr) {
    /* Matches dp_ctrl_config_ctrl() in drivers/gpu/drm/msm/dp/dp_ctrl.c:
     * LSCLK_DIV = 1/4 LCLK (2 << 13), 8 BPC (1 << 8), NUM_OF_LANES ((lanes-1) << 4),
     * ENHANCED_FRAMING (0x40), P_INTERLACED progressive (0x04), STATIC_CN (0x02), SYNC_CLK (0x01) */
    uint32_t cfg = (2u << 13) | (1u << 8) | ((lanes - 1u) << 4) | 0x07u;
    if (enhanced) cfg |= 0x40u;
    if (assr) cfg |= 0x400u;
    return cfg;
}

static void setPatternStateBit(uint32_t stateBit) {
    const uint32_t hwBit = 1u << (stateBit - 1u);
    wr(kLink + kRegStateCtrl, hwBit);
    const uint32_t readyMask = hwBit << 3;
    for (unsigned i = 0; i < 100u; ++i) {
        if ((rd(kLink + kRegMainlinkReady) & readyMask) != 0u) break;
        IODelay(20);
    }
}

static bool trainLink(uint32_t linkRateMbps, uint32_t lanes, bool reverse, bool dpOnly4Lane,
                      bool enhanced, bool tps3, bool tps4, bool downspread) {
    gDp.hist.ssc = downspread ? 1u : 0u;
    if (!DpPhy::configureLink(linkRateMbps, lanes, reverse, dpOnly4Lane, downspread)) {
        gDp.lastErr = -101;
        gDp.hist.lastNonZeroErr = -101;
        gDp.hist.cReady = DpPhy::gPhy.lastCReady;
        gDp.hist.cmnSt = DpPhy::gPhy.lastCmnStatus;
        gDp.hist.dpPhySt = DpPhy::gPhy.lastPhyStatus;
        return false;
    }
    gDp.hist.cReady = DpPhy::gPhy.lastCReady;
    gDp.hist.cmnSt = DpPhy::gPhy.lastCmnStatus;
    gDp.hist.dpPhySt = DpPhy::gPhy.lastPhyStatus;

    /* Reset & enable DP mainlink controller while link clocks are running (dp_catalog_ctrl_mainlink_ctrl) */
    wr(kLink + kRegMainlinkCtrl, 0x00u);
    wr(kLink + kRegMainlinkCtrl, kMainlinkReset);
    IODelay(200);
    wr(kLink + kRegMainlinkCtrl, 0x00u);
    wr(kLink + kRegLaneMapping, 0xe4u); /* 0->0, 1->1, 2->2, 3->3 */

    const uint32_t cfg = buildConfigCtrl(lanes, enhanced, false);
    wr(kLink + kRegConfigCtrl, cfg);
    wr(kLink + kRegMainlinkCtrl, kMainlinkEnable | kMainlinkFbBoundary | kMainlinkFlushPeriph);
    wr(kLink + kRegStateCtrl, 0x00u);

    /* Wake sink (SET_POWER = D0) */
    const uint8_t d0 = 0x01u;
    (void)auxDpcdWrite(0x00600u, &d0, 1u);
    IODelay(2000);

    /* Configure DP_DOWNSPREAD_CTRL (0x107) & DP_MAIN_LINK_CHANNEL_CODING_SET = ANSI_8B10B (0x108 = 0x01) */
    const uint8_t codingCfg[2] = { static_cast<uint8_t>(downspread ? 0x10u : 0x00u), 0x01u };
    (void)auxDpcdWrite(0x00107u, codingCfg, 2u);

    /* Write LINK_BW_SET (0x100) & LANE_COUNT_SET (0x101) */
    uint8_t linkCfg[2];
    linkCfg[0] = static_cast<uint8_t>(linkRateMbps / 270u); /* 0x06=1.62, 0x0a=2.7, 0x14=5.4 */
    linkCfg[1] = static_cast<uint8_t>(lanes | (enhanced ? 0x80u : 0x00u));
    if (auxDpcdWrite(0x00100u, linkCfg, 2u) < 0) {
        gDp.lastErr = -102;
        return false;
    }

    /* Stage 1: Clock Recovery (TPS1, state_bit = 1) */
    setPatternStateBit(1u);
    uint8_t v = 0u, p = 0u;
    uint8_t prevV = 0xffu, sameVCnt = 0u;
    uint8_t st[6] = {};
    bool okCr = false;
    for (int iter = 0; iter < 10; ++iter) {
        DpPhy::setSwingPre(linkRateMbps, v, p);
        uint8_t train[5];
        train[0] = 0x21u; /* SCRAMBLING_DISABLE | TPS1 */
        const uint8_t laneByte = static_cast<uint8_t>(
            static_cast<uint32_t>(v) | (v == 3u ? 0x04u : 0u) |
            (static_cast<uint32_t>(p) << 3u) | (p == 3u ? 0x20u : 0u));
        for (uint32_t i = 0; i < lanes; ++i) train[1u + i] = laneByte;
        if (auxDpcdWrite(0x00102u, train, 1u + lanes) < 0) {
            gDp.lastErr = -103;
            return false;
        }
        IODelay(1200);
        if (auxDpcdRead(0x00202u, st, 6u) < 0) {
            gDp.lastErr = -104;
            gDp.hist.lastNonZeroErr = -104;
            return false;
        }
        memcpy(gDp.hist.linkStatus, st, 6u);
        if (crDone(st, lanes)) {
            okCr = true;
            break;
        }
        if (v == 3u) break;
        if (v == prevV) {
            if (++sameVCnt >= 5u) break;
        } else {
            prevV = v;
            sameVCnt = 1u;
        }
        extractAdjust(st, lanes, v, p);
    }
    if (!okCr) {
        const uint8_t patOff = 0x00u;
        (void)auxDpcdWrite(0x00102u, &patOff, 1u);
        wr(kLink + kRegStateCtrl, 0x00u);
        gDp.lastErr = -105;
        gDp.hist.lastNonZeroErr = -105;
        return false;
    }

    /* Stage 2: Channel Equalization (TPS4 > TPS3 > TPS2 per dp_ctrl_link_train_2) */
    uint32_t stateBit = 2u;
    uint8_t eqPatDpcd = 0x22u; /* SCRAMBLING_DISABLE | TPS2 */
    if (tps4 && linkRateMbps >= 5400u) {
        stateBit = 4u;         /* DP_STATE_CTRL_LINK_TRAINING_PATTERN4 = BIT(3) */
        eqPatDpcd = 0x07u;     /* DP_TRAINING_PATTERN_4 (TPS4 is scrambled: NO 0x20 bit!) */
    } else if (tps3) {
        stateBit = 3u;         /* DP_STATE_CTRL_LINK_TRAINING_PATTERN3 = BIT(2) */
        eqPatDpcd = 0x23u;     /* SCRAMBLING_DISABLE | TPS3 */
    }
    setPatternStateBit(stateBit);

    bool okEq = false;
    for (int iter = 0; iter < 6; ++iter) {
        DpPhy::setSwingPre(linkRateMbps, v, p);
        uint8_t train[5];
        train[0] = eqPatDpcd;
        const uint8_t laneByte = static_cast<uint8_t>(
            static_cast<uint32_t>(v) | (v == 3u ? 0x04u : 0u) |
            (static_cast<uint32_t>(p) << 3u) | (p == 3u ? 0x20u : 0u));
        for (uint32_t i = 0; i < lanes; ++i) train[1u + i] = laneByte;
        if (auxDpcdWrite(0x00102u, train, 1u + lanes) < 0) {
            gDp.lastErr = -106;
            return false;
        }
        IODelay(4000);
        if (auxDpcdRead(0x00202u, st, 6u) < 0) {
            gDp.lastErr = -107;
            gDp.hist.lastNonZeroErr = -107;
            return false;
        }
        memcpy(gDp.hist.linkStatus, st, 6u);
        if (!crDone(st, lanes)) {
            gDp.lastErr = -108;
            gDp.hist.lastNonZeroErr = -108;
            break;
        }
        if (eqDone(st, lanes)) {
            okEq = true;
            break;
        }
        extractAdjust(st, lanes, v, p);
    }
    if (!okEq) {
        const uint8_t patOff = 0x00u;
        (void)auxDpcdWrite(0x00102u, &patOff, 1u);
        wr(kLink + kRegStateCtrl, 0x00u);
        if (gDp.lastErr != -108) gDp.lastErr = -109;
        gDp.hist.lastNonZeroErr = gDp.lastErr;
        return false;
    }

    /* Per dp_ctrl_on_link(): keep training pattern active until pixel_clk is started in on_stream! */
    gDp.trainedRateMbps = linkRateMbps;
    gDp.trainedLanes = lanes;
    gDp.trainedEnhanced = enhanced;
    gDp.swingLvl = v;
    gDp.preLvl = p;
    return true;
}

/* ---------------------------------------------------------------------------
 * Qualcomm MDSS DP 32.32 fixed-point Transfer Unit (TU) calculation
 * Exact port of _dp_ctrl_calc_tu() in drivers/gpu/drm/msm/dp/dp_ctrl.c
 * --------------------------------------------------------------------------- */
namespace TuCalc {

static inline int64_t fpFrac(int64_t a, int64_t b) {
    if (b == 0) return 0;
    const bool neg = (a < 0) != (b < 0);
    const uint64_t ua = (a < 0) ? static_cast<uint64_t>(-a) : static_cast<uint64_t>(a);
    const uint64_t ub = (b < 0) ? static_cast<uint64_t>(-b) : static_cast<uint64_t>(b);
    const uint64_t q = ua / ub;
    const uint64_t r = ua % ub;
    const uint64_t f = ((r << 32) + (ub >> 1)) / ub;
    const int64_t res = static_cast<int64_t>((q << 32) + f);
    return neg ? -res : res;
}

static inline int64_t fpMul(int64_t a, int64_t b) {
    return static_cast<int64_t>((static_cast<__int128>(a) * static_cast<__int128>(b)) >> 32);
}

static inline int64_t fpDiv(int64_t a, int64_t b) {
    if (b == 0) return 0;
    return static_cast<int64_t>((static_cast<__int128>(a) << 32) / static_cast<__int128>(b));
}

static inline int fp2Int(int64_t a) {
    return static_cast<int>(a >> 32);
}

static inline int fp2IntCeil(int64_t a) {
    return (a > 0) ? static_cast<int>((a + ((1LL << 32) - 1LL)) >> 32) : static_cast<int>(a >> 32);
}

static inline int fpCompare(int64_t a, int64_t b) {
    if (a == b) return 0;
    return (a > b) ? 1 : 2;
}

struct Result {
    uint32_t validBoundaryLink;
    uint32_t delayStartLink;
    bool boundaryModEn;
    uint32_t validLowerBoundaryLink;
    uint32_t upperBoundaryCount;
    uint32_t lowerBoundaryCount;
    uint32_t tuSizeMinus1;
};

struct Algo {
    int64_t lclk_fp, pclk_fp, lwidth_fp, hbp_fp;
    int nlanes, bpp;
    uint32_t delay_start_link_extra_pixclk;
    int extra_buffer_margin;
    int64_t ratio_fp, original_ratio_fp;
    int64_t err_fp, n_err_fp, n_n_err_fp;
    int tu_size, tu_size_desired, tu_size_minus1;
    int valid_boundary_link;
    int64_t resulting_valid_fp, total_valid_fp, effective_valid_fp;
    int n_tus, n_tus_per_lane, paired_tus, remainder_tus, remainder_tus_upper, remainder_tus_lower;
    int extra_bytes, filler_size, delay_start_link;
    int extra_pclk_cycles, extra_pclk_cycles_in_link_clk;
    int64_t ratio_by_tu_fp, average_valid2_fp;
    int new_valid_boundary_link, remainder_symbols_exist, n_symbols;
    int64_t n_remainder_symbols_per_lane_fp, last_partial_tu_fp;
    int n_tus_incl_last_incomplete_tu;
    int extra_pclk_cycles_tmp, extra_pclk_cycles_in_link_clk_tmp, extra_required_bytes_new_tmp;
    int filler_size_tmp, lower_filler_size_tmp, delay_start_link_tmp;
    bool boundary_moderation_en;
    int boundary_mod_lower_err;
    int upper_boundary_count, lower_boundary_count, i_upper_boundary_count, i_lower_boundary_count;
    int valid_lower_boundary_link;
    int even_distribution_BF, even_distribution_legacy, even_distribution;
    int min_hblank_violated;
    int64_t delay_start_time_fp, hbp_time_fp, hactive_time_fp, diff_abs_fp;
    int64_t ratio;
};

static void validBoundaryStep(Algo &tu) {
    int64_t temp1_fp = fpFrac(tu.tu_size, 1);
    int64_t temp2_fp = fpMul(tu.ratio_fp, temp1_fp);
    tu.new_valid_boundary_link = fp2IntCeil(temp2_fp);

    const int64_t temp = static_cast<int64_t>(tu.i_upper_boundary_count) * tu.new_valid_boundary_link +
                         static_cast<int64_t>(tu.i_lower_boundary_count) * (tu.new_valid_boundary_link - 1);
    tu.average_valid2_fp = fpFrac(temp, tu.i_upper_boundary_count + tu.i_lower_boundary_count);

    temp1_fp = fpMul(tu.lwidth_fp, fpFrac(tu.bpp, 8));
    temp2_fp = fpDiv(temp1_fp, tu.average_valid2_fp);
    tu.n_tus = fp2Int(temp2_fp);
    if ((static_cast<uint64_t>(temp2_fp) & 0xFFFFFFFFULL) > 0xFFFFF000ULL) tu.n_tus += 1;

    temp1_fp = fpFrac(tu.n_tus, 1);
    temp2_fp = fpMul(temp1_fp, tu.average_valid2_fp);
    temp2_fp = fpFrac(tu.n_symbols, 1) - temp2_fp;
    tu.n_remainder_symbols_per_lane_fp = fpDiv(temp2_fp, fpFrac(tu.nlanes, 1));
    tu.last_partial_tu_fp = fpDiv(tu.n_remainder_symbols_per_lane_fp, fpFrac(tu.tu_size, 1));
    tu.remainder_symbols_exist = (tu.n_remainder_symbols_per_lane_fp != 0) ? 1 : 0;

    tu.n_tus_per_lane = fp2Int(fpFrac(tu.n_tus, tu.nlanes));
    const int sumBoundary = tu.i_upper_boundary_count + tu.i_lower_boundary_count;
    tu.paired_tus = tu.n_tus_per_lane / sumBoundary;
    tu.remainder_tus = tu.n_tus_per_lane - tu.paired_tus * sumBoundary;
    if ((tu.remainder_tus - tu.i_upper_boundary_count) > 0) {
        tu.remainder_tus_upper = tu.i_upper_boundary_count;
        tu.remainder_tus_lower = tu.remainder_tus - tu.i_upper_boundary_count;
    } else {
        tu.remainder_tus_upper = tu.remainder_tus;
        tu.remainder_tus_lower = 0;
    }

    const int64_t totalTmp = static_cast<int64_t>(tu.paired_tus) * temp +
                             static_cast<int64_t>(tu.remainder_tus_upper) * tu.new_valid_boundary_link +
                             static_cast<int64_t>(tu.remainder_tus_lower) * (tu.new_valid_boundary_link - 1);
    tu.total_valid_fp = fpFrac(totalTmp, 1);

    if (tu.remainder_symbols_exist) {
        temp1_fp = tu.total_valid_fp + tu.n_remainder_symbols_per_lane_fp;
        temp2_fp = fpFrac(tu.n_tus_per_lane, 1) + tu.last_partial_tu_fp;
        tu.effective_valid_fp = fpDiv(temp1_fp, temp2_fp);
    } else {
        tu.effective_valid_fp = fpDiv(tu.total_valid_fp, fpFrac(tu.n_tus_per_lane, 1));
    }

    temp2_fp = fpMul(tu.ratio_fp, fpFrac(tu.tu_size, 1));
    tu.n_n_err_fp = tu.effective_valid_fp - temp2_fp;
    tu.n_err_fp = tu.average_valid2_fp - temp2_fp;
    tu.even_distribution = (tu.n_tus % tu.nlanes == 0) ? 1 : 0;

    temp2_fp = fpDiv(fpMul(tu.lwidth_fp, fpFrac(tu.bpp, 8)), tu.average_valid2_fp);
    tu.n_tus_incl_last_incomplete_tu = temp2_fp ? fp2IntCeil(temp2_fp) : 0;

    int64_t temp1 = 0;
    temp1_fp = tu.average_valid2_fp - fpMul(tu.original_ratio_fp, fpFrac(tu.tu_size, 1));
    temp1_fp = fpMul(fpFrac(tu.n_tus_incl_last_incomplete_tu, 1), temp1_fp);
    if (temp1_fp) temp1 = fp2IntCeil(temp1_fp);

    const int64_t upLanes = static_cast<int64_t>(tu.i_upper_boundary_count) * tu.nlanes;
    temp2_fp = fpFrac(tu.new_valid_boundary_link, 1) - fpMul(tu.original_ratio_fp, fpFrac(tu.tu_size, 1));
    temp2_fp = fpMul(fpFrac(upLanes, 1), temp2_fp);
    const int64_t temp2 = temp2_fp ? fp2IntCeil(temp2_fp) : 0;
    tu.extra_required_bytes_new_tmp = static_cast<int>(temp1 + temp2);

    temp1_fp = fpMul(fpFrac(tu.extra_required_bytes_new_tmp, 1), fpFrac(8, tu.bpp));
    tu.extra_pclk_cycles_tmp = temp1_fp ? fp2IntCeil(temp1_fp) : 0;

    temp1_fp = fpMul(fpFrac(tu.extra_pclk_cycles_tmp, 1), fpDiv(tu.lclk_fp, tu.pclk_fp));
    tu.extra_pclk_cycles_in_link_clk_tmp = temp1_fp ? fp2IntCeil(temp1_fp) : 0;

    tu.filler_size_tmp = tu.tu_size - tu.new_valid_boundary_link;
    tu.lower_filler_size_tmp = tu.filler_size_tmp + 1;
    tu.delay_start_link_tmp = tu.extra_pclk_cycles_in_link_clk_tmp +
                              tu.lower_filler_size_tmp + tu.extra_buffer_margin;
    tu.delay_start_time_fp = fpDiv(fpFrac(tu.delay_start_link_tmp, 1), tu.lclk_fp);

    const bool cmp1 = (fpCompare(tu.n_n_err_fp, tu.diff_abs_fp) == 2);
    const bool cmp2 = (fpCompare(tu.n_n_err_fp, tu.err_fp) == 2);
    const bool cmp3 = (fpCompare(tu.hbp_time_fp, tu.delay_start_time_fp) != 2);

    if (((tu.even_distribution == 1) ||
         ((tu.even_distribution_BF == 0) && (tu.even_distribution_legacy == 0))) &&
        tu.n_err_fp >= 0 && tu.n_n_err_fp >= 0 && cmp2 &&
        (cmp1 || (tu.min_hblank_violated == 1)) &&
        (tu.new_valid_boundary_link - 1) > 0 && cmp3 &&
        (tu.delay_start_link_tmp <= 1023)) {
        tu.upper_boundary_count = tu.i_upper_boundary_count;
        tu.lower_boundary_count = tu.i_lower_boundary_count;
        tu.err_fp = tu.n_n_err_fp;
        tu.boundary_moderation_en = true;
        tu.tu_size_desired = tu.tu_size;
        tu.valid_boundary_link = tu.new_valid_boundary_link;
        tu.even_distribution_BF = 1;
        tu.delay_start_link = tu.delay_start_link_tmp;
    } else if (tu.boundary_mod_lower_err == 0) {
        if (fpCompare(tu.n_n_err_fp, tu.diff_abs_fp) == 2) {
            tu.boundary_mod_lower_err = 1;
        }
    }
}

static Result compute(uint32_t linkRateMbps, uint32_t pclkKhz, uint32_t hActive,
                      uint32_t hBlank, uint32_t nLanes) {
    Algo tu = {};
    /* lclk in MHz = linkRateMbps / 10 (e.g. 5400 -> 540, 2700 -> 270, 1620 -> 162) */
    tu.lclk_fp = fpFrac(linkRateMbps / 10u, 1);
    tu.pclk_fp = fpFrac(pclkKhz, 1000);
    tu.lwidth_fp = fpFrac(hActive, 1);
    tu.hbp_fp = fpFrac(hBlank, 1);
    tu.nlanes = static_cast<int>(nLanes);
    tu.bpp = 24;

    tu.err_fp = fpFrac(1000, 1);
    tu.extra_buffer_margin = fp2IntCeil(fpDiv(fpMul(fpFrac(4, 1), tu.lclk_fp), tu.pclk_fp));
    tu.ratio_fp = fpDiv(fpDiv(fpMul(tu.pclk_fp, fpFrac(tu.bpp, 8)), fpFrac(tu.nlanes, 1)), tu.lclk_fp);
    tu.original_ratio_fp = tu.ratio_fp;
    tu.ratio = fp2Int(tu.ratio_fp);

    if ((hActive % nLanes) != 0u && !tu.ratio) {
        tu.ratio_fp = fpMul(tu.ratio_fp, fpFrac(1001, 1000));
        tu.ratio = fp2Int(tu.ratio_fp);
        if (tu.ratio) tu.ratio_fp = fpFrac(1, 1);
    }
    if (tu.ratio > 1) tu.ratio = 1;

    tu.tu_size_desired = 64;
    for (tu.tu_size = 32; tu.tu_size <= 64; ++tu.tu_size) {
        const int64_t t2 = fpMul(tu.ratio_fp, fpFrac(tu.tu_size, 1));
        tu.n_err_fp = fpFrac(fp2IntCeil(t2), 1) - t2;
        if (tu.n_err_fp < tu.err_fp) {
            tu.err_fp = tu.n_err_fp;
            tu.tu_size_desired = tu.tu_size;
        }
    }
    tu.tu_size_minus1 = tu.tu_size_desired - 1;
    tu.valid_boundary_link = fp2IntCeil(fpMul(tu.ratio_fp, fpFrac(tu.tu_size_desired, 1)));
    if (tu.valid_boundary_link < 1) tu.valid_boundary_link = 1;

    int64_t t2 = fpDiv(fpMul(tu.lwidth_fp, fpFrac(tu.bpp, 8)), fpFrac(tu.valid_boundary_link, 1));
    tu.n_tus = fp2Int(t2);
    if ((static_cast<uint64_t>(t2) & 0xFFFFFFFFULL) > 0xFFFFF000ULL) tu.n_tus += 1;
    tu.even_distribution_legacy = (tu.n_tus % tu.nlanes == 0) ? 1 : 0;

    t2 = fpFrac(tu.valid_boundary_link, 1) - fpMul(tu.original_ratio_fp, fpFrac(tu.tu_size_desired, 1));
    t2 = fpMul(fpFrac(tu.n_tus + 1, 1), t2);
    const int tempInt = fp2Int(t2);
    tu.extra_bytes = (tempInt && t2) ? fp2IntCeil(t2) : 0;

    const int64_t t1 = fpMul(fpFrac(tu.extra_bytes, 1), fpFrac(8, tu.bpp));
    tu.extra_pclk_cycles = (tempInt && t1) ? fp2IntCeil(t1) : fp2Int(t1);
    const int64_t tLink = fpMul(fpFrac(tu.extra_pclk_cycles, 1), fpDiv(tu.lclk_fp, tu.pclk_fp));
    tu.extra_pclk_cycles_in_link_clk = tLink ? fp2IntCeil(tLink) : fp2Int(tLink);

    tu.filler_size = tu.tu_size_desired - tu.valid_boundary_link;
    tu.ratio_by_tu_fp = fpMul(tu.ratio_fp, fpFrac(tu.tu_size_desired, 1));
    tu.delay_start_link = tu.extra_pclk_cycles_in_link_clk + tu.filler_size + tu.extra_buffer_margin;
    tu.resulting_valid_fp = fpFrac(tu.valid_boundary_link, 1);

    tu.hbp_time_fp = fpDiv(tu.hbp_fp - fpFrac(4, 1), tu.pclk_fp);
    tu.delay_start_time_fp = fpDiv(fpFrac(tu.delay_start_link, 1), tu.lclk_fp);
    if (fpCompare(tu.hbp_time_fp, tu.delay_start_time_fp) == 2) tu.min_hblank_violated = 1;
    tu.hactive_time_fp = fpDiv(tu.lwidth_fp, tu.pclk_fp);
    if (fpCompare(tu.hactive_time_fp, tu.delay_start_time_fp) == 2) tu.min_hblank_violated = 1;
    tu.delay_start_time_fp = 0;

    tu.delay_start_link_extra_pixclk = 4u;
    tu.diff_abs_fp = tu.resulting_valid_fp - tu.ratio_by_tu_fp;
    if (!fp2Int(tu.diff_abs_fp) && tu.diff_abs_fp <= 0xffff) tu.diff_abs_fp = 0;
    if (tu.diff_abs_fp < 0) tu.diff_abs_fp = -tu.diff_abs_fp;

    tu.boundary_mod_lower_err = 0;
    if (tu.diff_abs_fp != 0 || tu.min_hblank_violated == 1) {
        do {
            tu.err_fp = fpFrac(1000, 1);
            const int64_t marginFp = fpMul(fpFrac(tu.delay_start_link_extra_pixclk, 1),
                                           fpDiv(tu.lclk_fp, tu.pclk_fp));
            tu.extra_buffer_margin = marginFp ? fp2IntCeil(marginFp) : 0;
            const int64_t symFp = fpMul(tu.lwidth_fp, fpFrac(tu.bpp, 8));
            tu.n_symbols = symFp ? fp2IntCeil(symFp) : 0;

            for (tu.tu_size = 32; tu.tu_size <= 64; ++tu.tu_size) {
                for (tu.i_upper_boundary_count = 1; tu.i_upper_boundary_count <= 15; ++tu.i_upper_boundary_count) {
                    for (tu.i_lower_boundary_count = 1; tu.i_lower_boundary_count <= 15; ++tu.i_lower_boundary_count) {
                        validBoundaryStep(tu);
                    }
                }
            }
            tu.delay_start_link_extra_pixclk--;
        } while (!tu.boundary_moderation_en &&
                 tu.boundary_mod_lower_err == 1 &&
                 tu.delay_start_link_extra_pixclk != 0u);

        if (tu.boundary_moderation_en) {
            tu.valid_lower_boundary_link = tu.valid_boundary_link - 1;
            tu.tu_size_minus1 = tu.tu_size_desired - 1;
        }
    }

    if (tu.delay_start_link < 1) tu.delay_start_link = 1;
    if (tu.delay_start_link > 1023) tu.delay_start_link = 1023;
    if (tu.valid_boundary_link > 64) tu.valid_boundary_link = 64;

    Result r = {};
    r.validBoundaryLink = static_cast<uint32_t>(tu.valid_boundary_link);
    r.delayStartLink = static_cast<uint32_t>(tu.delay_start_link);
    r.boundaryModEn = tu.boundary_moderation_en;
    r.validLowerBoundaryLink = static_cast<uint32_t>(tu.valid_lower_boundary_link);
    r.upperBoundaryCount = static_cast<uint32_t>(tu.upper_boundary_count);
    r.lowerBoundaryCount = static_cast<uint32_t>(tu.lower_boundary_count);
    r.tuSizeMinus1 = static_cast<uint32_t>(tu.tu_size_minus1 & 0x3f);
    return r;
}

} // namespace TuCalc

static bool configureVideoOutput(const ModeTiming &m, bool enableBist, bool enableScanout) {
    if (!m.valid || gDp.trainedRateMbps == 0u || gDp.trainedLanes == 0u || !DpPhy::gPhy.linkClksOn) {
        return false;
    }
    if (!DpPhy::configurePixelClock(m.pclkKhz, gDp.trainedRateMbps)) {
        gDp.lastErr = -120;
        return false;
    }

    /* Stop training pattern now that stream pixel clock is running (dp_ctrl_on_stream line 1998) */
    const uint8_t patOff = 0x00u;
    (void)auxDpcdWrite(0x00102u, &patOff, 1u);
    wr(kLink + kRegStateCtrl, 0x00u);
    IODelay(200);

    /* Configure source params (dp_ctrl_configure_source_params) */
    wr(kLink + kRegLaneMapping, 0xe4u);
    wr(kLink + kRegConfigCtrl, buildConfigCtrl(gDp.trainedLanes, gDp.trainedEnhanced, false));
    wr(kLink + kRegMainlinkLevels, 0x00000006u); /* safe_to_exit_level = 6 */
    wr(kLink + kRegMainlinkCtrl, kMainlinkEnable | kMainlinkFbBoundary | kMainlinkFlushPeriph);

    const uint32_t hTotal = m.hActive + m.hBlank;
    const uint32_t vTotal = m.vActive + m.vBlank;
    const uint32_t hBack = (m.hBlank > m.hFront + m.hSync) ? (m.hBlank - m.hFront - m.hSync) : 16u;
    const uint32_t vBack = (m.vBlank > m.vFront + m.vSync) ? (m.vBlank - m.vFront - m.vSync) : 4u;
    const uint32_t hStart = m.hSync + hBack;
    const uint32_t vStart = m.vSync + vBack;

    /* Program DP link MSA timing registers & non-widebus P0 INTF_CONFIG (dp_catalog_panel_timing_cfg) */
    wr(kLink + kRegTotalHorVer, hTotal | (vTotal << 16));
    wr(kLink + kRegStartHorVer, hStart | (vStart << 16));
    const uint32_t pol = (m.hSyncNeg ? 0x8000u : 0u) | (m.vSyncNeg ? 0x80000000u : 0u);
    wr(kLink + kRegSyncWidthPol, m.hSync | (m.vSync << 16) | pol);
    wr(kLink + kRegActiveHorVer, m.hActive | (m.vActive << 16));
    wr(kLink + kRegMisc1Misc0, (1u << 5) | 0x01u); /* 8bpc RGB, synchronous clock */

    /* Exact MSA MVID / NVID matching dp_catalog_ctrl_config_msa() */
    const uint32_t pixelM = DpPhy::gPhy.pixelM & 0xffffu;
    const uint32_t pixelN = DpPhy::gPhy.pixelN & 0xffffu;
    uint32_t mvid = pixelM * 5u;
    uint32_t nvid = (0xffffu & (~pixelN)) + pixelM;
    if (nvid > 0u && nvid < 0x8000u) {
        const uint32_t mult = 0x8000u / nvid;
        mvid *= mult;
        nvid *= mult;
    }
    if (gDp.trainedRateMbps == 5400u) nvid *= 2u;
    else if (gDp.trainedRateMbps == 8100u) nvid *= 3u;
    wr(kLink + kRegSwMvid, mvid);
    wr(kLink + kRegSwNvid, nvid);
    wr(kP0 + kRegDscDto, 0u);
    wr(kP0 + kRegIntfConfig, 0u); /* wide_bus_en = 0 -> 1 pixel/clk matching INTF_0 */

    /* Exact Transfer Unit (TU) & Valid Boundary registers (dp_ctrl_setup_tr_unit) */
    const TuCalc::Result tu = TuCalc::compute(gDp.trainedRateMbps, m.pclkKhz,
                                              m.hActive, m.hBlank, gDp.trainedLanes);
    const uint32_t vb1 = tu.validBoundaryLink | (tu.delayStartLink << 16);
    const uint32_t vb2 = tu.boundaryModEn
        ? (1u | (tu.validLowerBoundaryLink << 1) |
           (tu.upperBoundaryCount << 16) | (tu.lowerBoundaryCount << 20))
        : 0u;
    wr(kLink + kRegValidBoundary, vb1);
    wr(kLink + kRegTu, tu.tuSizeMinus1);
    wr(kLink + kRegValidBoundary2, vb2);

    /* Reset P0 TPG/BIST before switching output mode (safe because pixelClkOn == true) */
    wr(kP0 + kRegTimingEngineEn, 0u);
    wr(kP0 + kRegTpgMainCtrl, 0u);
    wr(kP0 + kRegBistEnable, 0u);

    if (enableBist) {
        DpScanout::stop();
        gDp.scanoutActive = false;
        const uint32_t dispVStart = ((m.vSync + vBack) * hTotal) + hStart;
        const uint32_t dispVEnd = ((vTotal - m.vFront) * hTotal) - m.hFront - 1u;
        wr(kP0 + kRegIntfHsyncCtl, (hTotal << 16) | m.hSync);
        wr(kP0 + kRegIntfVsyncPerF0, vTotal * hTotal);
        wr(kP0 + kRegIntfVsyncPwF0, m.vSync * hTotal);
        wr(kP0 + kRegIntfDispVStartF0, dispVStart);
        wr(kP0 + kRegIntfDispVEndF0, dispVEnd);
        wr(kP0 + kRegIntfActVStartF0, 0u);
        wr(kP0 + kRegIntfActVEndF0, 0u);
        wr(kP0 + kRegIntfDispHctl, ((hStart + m.hActive - 1u) << 16) | hStart);
        wr(kP0 + kRegIntfActHctl, 0u);
        wr(kP0 + kRegIntfPolCtl, 0u);
        wr(kP0 + kRegIntfConfig, 0u);
        wr(kP0 + kRegTpgMainCtrl, 0x100u); /* CHECKERED_RECT_PATTERN */
        wr(kP0 + kRegTpgVideoCfg, 0x05u);  /* BPP_8BIT | RGB */
        wr(kP0 + kRegBistEnable, 0x01u);
        wr(kP0 + kRegTimingEngineEn, 0x01u);
        wr(kLink + kRegStateCtrl, 0x80u);  /* DP_STATE_CTRL_SEND_VIDEO */
        gDp.bistActive = true;
        gDp.stage = 5;
    } else if (enableScanout) {
        gDp.bistActive = false;
        if (DpScanout::start(m.hActive, m.hBlank, m.hFront, m.hSync,
                             m.vActive, m.vBlank, m.vFront, m.vSync,
                             m.hSyncNeg, m.vSyncNeg)) {
            wr(kLink + kRegStateCtrl, 0x80u); /* DP_STATE_CTRL_SEND_VIDEO from DPU INTF_0 */
            for (unsigned i = 0; i < 100u; ++i) {
                if ((rd(kLink + kRegMainlinkReady) & 1u) != 0u) break;
                IODelay(100);
            }
            const uint32_t mlReady = rd(kLink + kRegMainlinkReady);
            printf("TB710FU DP: SEND_VIDEO ready=%08x mvid=0x%x nvid=0x%x tu=%u vb=0x%08x/0x%08x\n",
                   mlReady, mvid, nvid, tu.tuSizeMinus1 + 1u, vb1, vb2);
            gDp.scanoutActive = true;
            gDp.stage = 5;
            gDp.hist.mainlinkReady = mlReady;
            gDp.hist.finalStage = 5;
            if (gDp.hist.maxStage < 5) gDp.hist.maxStage = 5;
        } else {
            wr(kLink + kRegStateCtrl, 0x100u); /* PUSH_IDLE until GopDisplay settles */
            gDp.scanoutActive = false;
            gDp.stage = 4;
            gDp.lastErr = -121;
            gDp.hist.lastNonZeroErr = -121;
            return false;
        }
    } else {
        DpScanout::stop();
        wr(kLink + kRegStateCtrl, 0x100u); /* PUSH_IDLE */
        gDp.bistActive = false;
        gDp.scanoutActive = false;
        gDp.stage = 4;
    }
    return true;
}

/* Safely tear down DP stream & link WITHOUT ever writing unclocked kP0 / kLink MMIO!
 * If fullPowerOff == false (e.g. HDMI cable unplugged from dock while dock stays connected),
 * stops pixel & link clocks cleanly while keeping AUX ready for gentle SINK_COUNT polling. */
static void teardownDpLocked(bool fullPowerOff) {
    DpScanout::stop();
    if (gDp.mapped) {
        if (DpPhy::gPhy.pixelClkOn) {
            wr(kP0 + kRegTpgMainCtrl, 0u);
            wr(kP0 + kRegTimingEngineEn, 0u);
            wr(kP0 + kRegBistEnable, 0u);
        }
        if (DpPhy::gPhy.linkClksOn) {
            wr(kLink + kRegStateCtrl, 0x100u); /* PUSH_IDLE */
            IODelay(500);
            wr(kLink + kRegStateCtrl, 0u);
            wr(kLink + kRegMainlinkCtrl, 0u);
            /* Per Qualcomm dp_ctrl.c: REG_DP_SW_RESET requires DP link clocks to be running! */
            wr(kAhb + kRegSwReset, 1u);
            IODelay(200);
            wr(kAhb + kRegSwReset, 0u);
        }
    }
    if (fullPowerOff) {
        if (gDp.mapped && DpPhy::gPhy.auxClkOn) {
            dpConfigHpd(false);
            wr(kAux + kRegAuxCtrl, 0u);
            dpEnableCtrlIrq(false);
        }
        DpPhy::powerOff();
        (void)WcdUsbss::setDpAux(false, false);
        gDp.stage = 0;
        gDp.lastErr = 0;
    } else {
        DpPhy::stopLinkAndStream();
        if (gDp.mapped && DpPhy::gPhy.auxClkOn) {
            dpEnableCtrlIrq(true);
            dpConfigHpd(true);
            auxResetAndEnable();
        }
        gDp.stage = 2;
        gDp.lastErr = -61;
    }
    gDp.edidValid = false;
    gDp.edidBytes = 0u;
    gDp.bistActive = false;
    gDp.scanoutActive = false;
    gDp.trainedRateMbps = 0u;
    gDp.trainedLanes = 0u;
    gDp.trainedEnhanced = false;
}

static void runBringupLocked() {
    const bool dpAltActive = (gDp.svid == 0xff01u && gDp.muxCtrl != 0u);
    if (!dpAltActive) {
        if (gDp.stage != 0 || DpPhy::gPhy.auxReady || DpPhy::gPhy.rail) {
            teardownDpLocked(true);
            printf("TB710FU DP: disconnected\n");
        }
        return;
    }

    if (!gDp.mapped) {
        if (!mapMmio(gDp.dp, kDpBase, kDpBytes) ||
            !mapMmio(gDp.mdssHw, kMdssHwBase, kMdssHwBytes)) {
            unmapMmio(gDp.dp);
            unmapMmio(gDp.mdssHw);
            gDp.stage = -1;
            gDp.lastErr = -12;
            return;
        }
        gDp.mapped = true;
    }

    /* Tear down any previous active mainlink/stream cleanly before retraining */
    if (DpPhy::gPhy.linkClksOn || DpPhy::gPhy.pixelClkOn || gDp.scanoutActive || gDp.bistActive) {
        teardownDpLocked(false);
    }

    const bool reverse = (gDp.orientation == 1u);
    /* Pin assignment C(3)/E(5) or muxCtrl==2 = 4 lanes DP-only; D(4)/F(6) or muxCtrl==3 = 2 lanes USB3+DP */
    const bool dpOnly4Lane = (gDp.muxCtrl == 2u) || (gDp.pinAssignment == 3u) || (gDp.pinAssignment == 5u);

    /* If a full-featured Type-C direct monitor negotiated 4-lane DP-only while USB3 SuperSpeed
     * was tentatively started on Host entry, cleanly release USB3 back to UTMI so QMP Combo PHY
     * can enter 4-lane DP_ONLY (0x02) while keeping USB 2.0 Host & PD charging alive! */
    if (dpOnly4Lane && Usb3Phy::state.ready) {
        otgReleaseUsb3ForDp4Lane();
    } else if (!dpOnly4Lane) {
        /* On a USB3+DP Combo Dock, wait briefly for enterHostMode() to finish WCD9395 + repeater
         * + Usb3Phy::start + AppleUSBXHCI bring-up before initializing DP AUX on QMP Combo PHY! */
        IOLockUnlock(gDp.lock);
        otgWaitHostSettledForComboDp(true);
        IOLockLock(gDp.lock);
        if (gDp.svid != 0xff01u || gDp.muxCtrl == 0u) {
            teardownDpLocked(true);
            return;
        }
    }

    /* Record persistent session metadata (NEVER cleared on unplug!) */
    memset(&gDp.hist, 0, sizeof(gDp.hist));
    static uint32_t sDpSessionSeq = 0u;
    gDp.hist.seq = ++sDpSessionSeq;
    gDp.hist.altOrient = gDp.orientation;
    gDp.hist.altMux = gDp.muxCtrl;
    gDp.hist.altPin = gDp.pinAssignment;
    gDp.hist.altHpd = gDp.hpdState;
    gDp.hist.altCnt = gDp.altNotifyCount;
    strlcpy(gDp.hist.monitor, "none", sizeof(gDp.hist.monitor));

    /* Route SBU1/SBU2 through WCD9395 to SM8650 DP_AUXP/DP_AUXM (no-op if already set!) */
    (void)WcdUsbss::setDpAux(true, reverse);

    const bool wasAuxReady = DpPhy::gPhy.auxReady &&
                             (DpPhy::gPhy.reverse == reverse) &&
                             (DpPhy::gPhy.dpOnly4Lane == dpOnly4Lane);
    if (!DpPhy::initAux(reverse, dpOnly4Lane)) {
        gDp.stage = -2;
        gDp.lastErr = -19;
        gDp.hist.finalStage = -2;
        gDp.hist.lastNonZeroErr = -19;
        return;
    }

    /* Pulse DP_PHY_CTRL reset only on fresh AUX bringup (NEVER pulse REG_DP_SW_RESET without link clocks!) */
    if (!wasAuxReady) {
        wr(kAhb + kRegPhyCtrl, 0x05u); /* SW_RESET | SW_RESET_PLL */
        IODelay(1000);
        wr(kAhb + kRegPhyCtrl, 0x00u);
    }
    gDp.hwVersion = rd(kAhb + kRegHwVersion);
    gDp.hist.hwVer = gDp.hwVersion;
    gDp.hist.mdssGdsc = DpPhy::readMdssGdsc();
    dpEnableCtrlIrq(true);
    dpConfigHpd(true);
    auxResetAndEnable();
    gDp.stage = 1;
    gDp.hist.maxStage = 1;
    gDp.hist.finalStage = 1;

    /* Cycle DP_PHY_AUX_CFG1 calibration settings per msm_drm.ko dp_catalog_aux_update_cfg if initial read fails */
    static constexpr uint8_t kAuxCfg1Cal[4] = {0x13u, 0x23u, 0x1du, 0x20u};
    bool dpcdOk = false;
    for (unsigned c = 0; c < 4u; ++c) {
        if (c > 0u) {
            DpPhy::setAuxCfg1(kAuxCfg1Cal[c]);
            auxResetAndEnable();
        }
        if (auxDpcdRead(0x00000u, gDp.dpcd, 16u) >= 0) {
            dpcdOk = true;
            break;
        }
    }
    if (!dpcdOk && gDp.orientation > 1u) {
        /* Only probe opposite SBU polarity if PMIC GLINK did not report explicit CC1/CC2 orientation */
        DpPhy::setAuxCfg1(0x13u);
        (void)WcdUsbss::setDpAux(true, !reverse);
        auxResetAndEnable();
        if (auxDpcdRead(0x00000u, gDp.dpcd, 16u) >= 0) {
            dpcdOk = true;
        } else {
            (void)WcdUsbss::setDpAux(true, reverse);
            auxResetAndEnable();
        }
    }
    if (!dpcdOk) {
        DpPhy::setAuxCfg1(0x13u);
        auxResetAndEnable();
        gDp.stage = -3;
        gDp.lastErr = -60;
        gDp.hist.finalStage = -3;
        gDp.hist.lastNonZeroErr = -60;
        gDp.hist.mdssGdsc = DpPhy::readMdssGdsc();
        gDp.hist.hpdIntSt = rd(kAux + kRegHpdIntStatus);
        gDp.hist.intrSt = rd(kAhb + kRegIntrStatus);
        gDp.hist.auxPhyInt = DpPhy::readAuxPhyIntStatus();
        gDp.hist.dpPhySt = DpPhy::readDpPhyStatus();
        printf("TB710FU DP: AUX DPCD timeout mux=%u orient=%u pin=%u hpd=%u hw=%08x gdsc=%08x hpdSt=%08x intr=%08x auxInt=%02x phySt=%02x\n",
               gDp.muxCtrl, gDp.orientation, gDp.pinAssignment, gDp.hpdState,
               gDp.hwVersion, gDp.hist.mdssGdsc, gDp.hist.hpdIntSt,
               gDp.hist.intrSt, gDp.hist.auxPhyInt, gDp.hist.dpPhySt);
        return;
    }
    memcpy(gDp.hist.dpcd, gDp.dpcd, 16u);
    gDp.hist.hpdIntSt = rd(kAux + kRegHpdIntStatus);
    gDp.hist.mdssGdsc = DpPhy::readMdssGdsc();
    printf("TB710FU DP: AUX DPCD ok rev=%02x rate=%02x lanes=%02x down=%02x port=%02x hpd=%u hpdSt=%08x gdsc=%08x\n",
           gDp.dpcd[0], gDp.dpcd[1], gDp.dpcd[2], gDp.dpcd[3], gDp.dpcd[5],
           gDp.hpdState, gDp.hist.hpdIntSt, gDp.hist.mdssGdsc);

    /* Set sink power state D0 (DPCD 0x00600 = 0x01) */
    const uint8_t pwrD0 = 0x01u;
    (void)auxDpcdWrite(0x00600u, &pwrD0, 1u);
    IODelay(2000);

    /* Read DPCD 0x00200 SINK_COUNT for diagnostics and downstream HDMI hotplug check */
    uint8_t sinkCount = 0u;
    if (auxDpcdRead(0x00200u, &sinkCount, 1u) >= 0) {
        gDp.hist.sinkCount = static_cast<uint8_t>((sinkCount & 0x3fu) | ((sinkCount >> 1) & 0x40u));
    }
    if (gDp.hpdState == 0u && (gDp.dpcd[5] & 0x01u) != 0u && gDp.hist.sinkCount == 0u) {
        gDp.stage = 2;
        gDp.lastErr = -61; /* Dock DP bridge alive; waiting quietly for HDMI monitor hotplug */
        gDp.hist.maxStage = 2;
        gDp.hist.finalStage = 2;
        gDp.hist.lastNonZeroErr = -61;
        return;
    }
    gDp.stage = 2;
    gDp.hist.maxStage = 2;
    gDp.hist.finalStage = 2;

    uint32_t maxLanes = gDp.dpcd[2] & 0x1fu;
    const uint32_t physMaxLanes = dpOnly4Lane ? 4u : 2u;
    if (maxLanes > physMaxLanes) maxLanes = physMaxLanes;
    if (maxLanes != 4u && maxLanes != 2u && maxLanes != 1u) maxLanes = 2u;
    const bool enhanced = (gDp.dpcd[2] & 0x80u) != 0u;
    const bool tps3 = (gDp.dpcd[2] & 0x40u) != 0u;
    const bool tps4 = (gDp.dpcd[3] & 0x80u) != 0u;
    const bool downspread = (gDp.dpcd[3] & 0x01u) != 0u;

    uint32_t maxRate = static_cast<uint32_t>(gDp.dpcd[1]) * 270u;
    if (maxRate > 5400u) maxRate = 5400u; /* HBR2 5.4 Gbps max for rock-solid Type-C signal integrity */
    if (maxRate != 5400u && maxRate != 2700u && maxRate != 1620u) maxRate = 2700u;

    /* Read EDID (Block 0 + optional CEA Block 1) */
    gDp.edidValid = readEdidBlocks(gDp.edid, gDp.edidBytes);
    gDp.hist.edidOk = gDp.edidValid;
    gDp.hist.edidBytes = gDp.edidBytes;
    if (gDp.edidValid) {
        gDp.stage = 3;
        gDp.hist.maxStage = 3;
        gDp.hist.finalStage = 3;
    } else {
        strlcpy(gDp.monitorName, "Fallback1080p", sizeof(gDp.monitorName));
    }

    /* Try descending link rates: maxRate -> 2700 -> 1620 (with exact 4nm-v1.1 SSC, plus non-SSC fallback) */
    const uint32_t rates[3] = {maxRate, 2700u, 1620u};
    bool trained = false;
    for (int sscPass = 0; sscPass < (downspread ? 2 : 1) && !trained; ++sscPass) {
        const bool useSsc = (sscPass == 0) ? downspread : false;
        for (int r = 0; r < 3 && !trained; ++r) {
            if (rates[r] > maxRate) continue;
            if (r > 0 && rates[r] == rates[r - 1]) continue;
            trained = trainLink(rates[r], maxLanes, reverse, dpOnly4Lane, enhanced, tps3, tps4, useSsc);
        }
        if (!trained && maxLanes > 2u) {
            /* Fallback to 2 lanes if 4-lane cable/adapter has marginal SuperSpeed pairs */
            for (int r = 0; r < 3 && !trained; ++r) {
                if (rates[r] > maxRate) continue;
                if (r > 0 && rates[r] == rates[r - 1]) continue;
                trained = trainLink(rates[r], 2u, reverse, dpOnly4Lane, enhanced, tps3, tps4, useSsc);
            }
        }
    }
    if (!trained) {
        DpPhy::stopLinkAndStream();
        gDp.stage = -4;
        gDp.hist.finalStage = -4;
        printf("TB710FU DP: link training failed err=%d (dpcd=%02x.%02x.%02x.%02x linkSt=%02x.%02x.%02x)\n",
               gDp.lastErr, gDp.dpcd[0], gDp.dpcd[1], gDp.dpcd[2], gDp.dpcd[3],
               gDp.hist.linkStatus[0], gDp.hist.linkStatus[1], gDp.hist.linkStatus[2]);
        return;
    }

    /* Now pick the best mode guaranteed to fit within trainedLanes x trainedRateMbps @ 24bpp (95% BW cap) */
    const uint32_t maxPclkKhz = static_cast<uint32_t>(
        (static_cast<uint64_t>(gDp.trainedLanes) * static_cast<uint64_t>(gDp.trainedRateMbps) * 800ULL * 95ULL) /
        (24ULL * 100ULL));
    if (gDp.edidValid) {
        selectBestMode(gDp.edid, gDp.edidBytes, maxPclkKhz, gDp.mode, gDp.monitorName);
    } else {
        gDp.mode = (148500u <= maxPclkKhz) ? makeStandard1080p60() : makeStandard720p60();
    }

    gDp.stage = 4;
    gDp.lastErr = 0;
    gDp.hist.maxStage = 4;
    gDp.hist.finalStage = 4;
    strlcpy(gDp.hist.monitor, gDp.monitorName, sizeof(gDp.hist.monitor));
    gDp.hist.hAct = gDp.mode.hActive;
    gDp.hist.vAct = gDp.mode.vActive;
    gDp.hist.refresh = gDp.mode.refreshHz;
    gDp.hist.pclkKhz = gDp.mode.pclkKhz;
    gDp.hist.trainedLanes = gDp.trainedLanes;
    gDp.hist.trainedRateMbps = gDp.trainedRateMbps;
    gDp.hist.swing = gDp.swingLvl;
    gDp.hist.pre = gDp.preLvl;
    printf("TB710FU DP: trained %ux%uMbps '%s' %ux%u@%uHz pclk=%ukHz (edid=%uB)\n",
           gDp.trainedLanes, gDp.trainedRateMbps, gDp.monitorName,
           gDp.mode.hActive, gDp.mode.vActive, gDp.mode.refreshHz,
           gDp.mode.pclkKhz, gDp.edidBytes);

    if (gDp.bistWanted || gDp.scanoutWanted) {
        (void)configureVideoOutput(gDp.mode, gDp.bistWanted, gDp.scanoutWanted);
    } else {
        const uint8_t patOff = 0x00u;
        (void)auxDpcdWrite(0x00102u, &patOff, 1u);
        wr(kLink + kRegStateCtrl, 0x00u);
        wr(kLink + kRegStateCtrl, 0x100u); /* PUSH_IDLE */
    }
}

static void dpWorker(void *, wait_result_t) {
    uint32_t pollTicks = 0u;
    for (;;) {
        IOLockLock(gDp.lock);
        while (!gDp.workPending) {
            const bool dpAltActive = (gDp.svid == 0xff01u && gDp.muxCtrl != 0u);
            if (!dpAltActive && !gDp.scanoutActive) {
                IOLockSleep(gDp.lock, &gDp.workPending, THREAD_UNINT);
                pollTicks = 0u;
            } else {
                /* 16 ms frame sync when scanning out;
                 * 500 ms retry ONLY while stage==4 err==-121 waiting for GopDisplay boot settle;
                 * 2500 ms gentle non-destructive poll when dock has no HDMI monitor attached! */
                uint32_t waitMs = 2500u;
                if (gDp.scanoutActive) {
                    waitMs = 16u;
                } else if (gDp.stage == 4 && gDp.lastErr == -121 && gDp.scanoutWanted) {
                    waitMs = 500u;
                }
                uint64_t deadline = 0ULL;
                clock_interval_to_deadline(waitMs, kMillisecondScale, &deadline);
                IOLockSleepDeadline(gDp.lock, &gDp.workPending, deadline, THREAD_UNINT);
                break;
            }
        }
        const bool explicitWork = gDp.workPending;
        gDp.workPending = false;
        const bool retrain = gDp.retrainReq;
        gDp.retrainReq = false;
        const bool dpAltActive = (gDp.svid == 0xff01u && gDp.muxCtrl != 0u);

        if (!dpAltActive) {
            if (gDp.stage != 0 || DpPhy::gPhy.auxReady || DpPhy::gPhy.rail) {
                runBringupLocked();
            }
            pollTicks = 0u;
        } else if (retrain || explicitWork) {
            if (retrain || gDp.stage < 4) {
                runBringupLocked();
            } else if (gDp.bistWanted != gDp.bistActive ||
                       (!gDp.bistWanted && gDp.scanoutWanted != gDp.scanoutActive)) {
                (void)configureVideoOutput(gDp.mode, gDp.bistWanted, gDp.scanoutWanted);
            }
            pollTicks = 0u;
        } else if (gDp.stage == 2 && gDp.lastErr == -61) {
            /* Dock DP converter is awake on AUX with no HDMI monitor plugged in yet:
             * Read ONLY 1 byte at DPCD 0x00200 (SINK_COUNT) — zero PHY resets, zero WCD9395 touches! */
            uint8_t sinkCnt = 0u;
            if (auxDpcdRead(0x00200u, &sinkCnt, 1u) >= 0) {
                const uint8_t cnt = static_cast<uint8_t>((sinkCnt & 0x3fu) | ((sinkCnt >> 1) & 0x40u));
                if (cnt > 0u) {
                    printf("TB710FU DP: downstream HDMI sink detected (SINK_COUNT=%u)\n", cnt);
                    runBringupLocked();
                }
            }
        } else if (gDp.stage == -3) {
            /* Dock DP-to-HDMI bridge MCU may finish booting after Type-C AltMode entry (or wait for HDMI cable):
             * Probe 1 byte at DPCD 0x00000 gently every 2.5s without resetting QMP PHY or WCD9395. */
            uint8_t rev = 0u;
            if (DpPhy::gPhy.auxReady && DpPhy::gPhy.auxClkOn &&
                auxTransferOnce(true, true, 0x00000u, &rev, 1u, false, false) >= 0 && rev != 0u) {
                runBringupLocked();
            }
        } else if (gDp.stage >= 4) {
            if (gDp.scanoutActive) {
                DpScanout::syncLiveSurface();
                const uint32_t fc = DpScanout::frameCount();
                if (fc > gDp.hist.maxFrames) gDp.hist.maxFrames = fc;
            } else if (gDp.scanoutWanted && !gDp.bistWanted && gDp.lastErr == -121) {
                /* Retry attaching DpScanout once GopDisplay finishes probing VIG0..3 */
                (void)configureVideoOutput(gDp.mode, false, true);
            }
            /* Every ~2.5s (156 * 16ms), check if downstream HDMI cable was unplugged from a dock */
            if (gDp.scanoutActive && ++pollTicks >= 156u) {
                pollTicks = 0u;
                uint8_t sinkCnt = 0u;
                if (gDp.hpdState == 0u && (gDp.dpcd[5] & 0x01u) != 0u &&
                    auxDpcdRead(0x00200u, &sinkCnt, 1u) >= 0) {
                    const uint8_t cnt = static_cast<uint8_t>((sinkCnt & 0x3fu) | ((sinkCnt >> 1) & 0x40u));
                    if (cnt == 0u) {
                        printf("TB710FU DP: downstream HDMI sink unplugged from dock\n");
                        teardownDpLocked(false);
                    }
                }
            }
        }
        IOLockUnlock(gDp.lock);
    }
}

static void formatLastSessionLocked(char *buf, size_t cap) {
    const auto &h = gDp.hist;
    snprintf(buf, cap,
             "seq=%u stage=%d(max=%d) err=%d alt=(cnt=%u orient=%u mux=%u pin=%u hpd=%u) "
             "regs=(hw=%08x gdsc=%08x hpdSt=%08x intr=%08x auxInt=%02x phySt=%02x cRdy=%02x cmn=%02x mlRdy=%08x) "
             "dpcd=(%02x.%02x.%02x.%02x.%02x.%02x sink=%u) linkSt=(%02x.%02x.%02x.%02x.%02x.%02x) "
             "edid=(ok=%d %uB '%s' %ux%u@%u %ukHz) trained=(%ux%uMbps sw=%u pre=%u ssc=%u) frames=%u",
             h.seq, h.finalStage, h.maxStage, h.lastNonZeroErr,
             h.altCnt, h.altOrient, h.altMux, h.altPin, h.altHpd,
             h.hwVer, h.mdssGdsc, h.hpdIntSt, h.intrSt, h.auxPhyInt, h.dpPhySt, h.cReady, h.cmnSt, h.mainlinkReady,
             h.dpcd[0], h.dpcd[1], h.dpcd[2], h.dpcd[3], h.dpcd[4], h.dpcd[5], h.sinkCount,
             h.linkStatus[0], h.linkStatus[1], h.linkStatus[2], h.linkStatus[3], h.linkStatus[4], h.linkStatus[5],
             h.edidOk ? 1 : 0, h.edidBytes, h.monitor[0] ? h.monitor : "none",
             h.hAct, h.vAct, h.refresh, h.pclkKhz,
             h.trainedLanes, h.trainedRateMbps, h.swing, h.pre, h.ssc, h.maxFrames);
}

static void formatLastSession(char *buf, size_t cap) {
    if (!gDp.lock) {
        snprintf(buf, cap, "seq=0 uninitialized");
        return;
    }
    IOLockLock(gDp.lock);
    formatLastSessionLocked(buf, cap);
    IOLockUnlock(gDp.lock);
}

static int dpStatusSysctl(struct sysctl_oid *oid, void *, int, struct sysctl_req *req) {
    char buf[960];
    char histBuf[480];
    IOLockLock(gDp.lock);
    formatLastSessionLocked(histBuf, sizeof(histBuf));
    snprintf(buf, sizeof(buf),
             "stage=%d err=%d hw=0x%08x alt=(cnt=%u port=%u orient=%u mux=%u svid=0x%04x pin=%u hpd=%u irq=%u) "
             "phy=(aux=%d pll=%d linkClk=%d pixClk=%d dp4=%d) dpcd=(%02x,%02x,%02x,%02x) "
             "edid=(ok=%d bytes=%u name=%s mode=%ux%u@%u pclk=%ukHz) "
             "link=(%ux%uMbps sw=%u pre=%u) bist=%d scanout=(en=%d active=%d frames=%u fb=%ux%u) | hist=[%s]",
             gDp.stage, gDp.lastErr, gDp.hwVersion,
             gDp.altNotifyCount, gDp.port, gDp.orientation, gDp.muxCtrl, gDp.svid,
             gDp.pinAssignment, gDp.hpdState, gDp.hpdIrq,
             DpPhy::gPhy.auxReady ? 1 : 0, DpPhy::gPhy.pllReady ? 1 : 0,
             DpPhy::gPhy.linkClksOn ? 1 : 0, DpPhy::gPhy.pixelClkOn ? 1 : 0,
             DpPhy::gPhy.dpOnly4Lane ? 1 : 0,
             gDp.dpcd[0], gDp.dpcd[1], gDp.dpcd[2], gDp.dpcd[3],
             gDp.edidValid ? 1 : 0, gDp.edidBytes, gDp.monitorName[0] ? gDp.monitorName : "none",
             gDp.mode.hActive, gDp.mode.vActive, gDp.mode.refreshHz, gDp.mode.pclkKhz,
             gDp.trainedLanes, gDp.trainedRateMbps, gDp.swingLvl, gDp.preLvl,
             gDp.bistActive ? 1 : 0,
             gDp.scanoutWanted ? 1 : 0, gDp.scanoutActive ? 1 : 0,
             DpScanout::frameCount(), DpScanout::gScanout.fbW, DpScanout::gScanout.fbH,
             histBuf);
    IOLockUnlock(gDp.lock);
    return sysctl_handle_string(oid, buf, sizeof(buf), req);
}

static int dpScanoutSysctl(struct sysctl_oid *oid, void *, int, struct sysctl_req *req) {
    int val = gDp.scanoutWanted ? 1 : 0;
    const int err = sysctl_handle_int(oid, &val, 0, req);
    if (err || !req->newptr) return err;
    IOLockLock(gDp.lock);
    gDp.scanoutWanted = (val != 0);
    gDp.workPending = true;
    IOLockWakeup(gDp.lock, &gDp.workPending, false);
    IOLockUnlock(gDp.lock);
    return 0;
}

static int dpBistSysctl(struct sysctl_oid *oid, void *, int, struct sysctl_req *req) {
    int val = gDp.bistWanted ? 1 : 0;
    const int err = sysctl_handle_int(oid, &val, 0, req);
    if (err || !req->newptr) return err;
    IOLockLock(gDp.lock);
    gDp.bistWanted = (val != 0);
    gDp.workPending = true;
    IOLockWakeup(gDp.lock, &gDp.workPending, false);
    IOLockUnlock(gDp.lock);
    return 0;
}

static int dpRetrainSysctl(struct sysctl_oid *oid, void *, int, struct sysctl_req *req) {
    int val = 0;
    const int err = sysctl_handle_int(oid, &val, 0, req);
    if (err || !req->newptr) return err;
    if (val != 0) {
        IOLockLock(gDp.lock);
        gDp.retrainReq = true;
        gDp.workPending = true;
        IOLockWakeup(gDp.lock, &gDp.workPending, false);
        IOLockUnlock(gDp.lock);
    }
    return 0;
}

static void start() {
    if (gDp.started) return;
    gDp.lock = IOLockAlloc();
    if (!gDp.lock) return;
    strlcpy(gDp.monitorName, "none", sizeof(gDp.monitorName));
    gDp.scanoutWanted = true;
    gDp.started = true;

    gDpStatusOid.oid_parent = &sysctl__kern_children;
    gDpStatusOid.oid_number = OID_AUTO;
    gDpStatusOid.oid_kind = int(CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_KERN | CTLFLAG_LOCKED | CTLFLAG_OID2);
    gDpStatusOid.oid_name = "tb710fu_dp_status";
    gDpStatusOid.oid_handler = dpStatusSysctl;
    gDpStatusOid.oid_fmt = "A";
    gDpStatusOid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&gDpStatusOid);

    gDpBistOid.oid_parent = &sysctl__kern_children;
    gDpBistOid.oid_number = OID_AUTO;
    gDpBistOid.oid_kind = int(CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_KERN | CTLFLAG_LOCKED | CTLFLAG_OID2);
    gDpBistOid.oid_name = "tb710fu_dp_bist";
    gDpBistOid.oid_handler = dpBistSysctl;
    gDpBistOid.oid_fmt = "I";
    gDpBistOid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&gDpBistOid);

    gDpRetrainOid.oid_parent = &sysctl__kern_children;
    gDpRetrainOid.oid_number = OID_AUTO;
    gDpRetrainOid.oid_kind = int(CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_KERN | CTLFLAG_LOCKED | CTLFLAG_OID2);
    gDpRetrainOid.oid_name = "tb710fu_dp_retrain";
    gDpRetrainOid.oid_handler = dpRetrainSysctl;
    gDpRetrainOid.oid_fmt = "I";
    gDpRetrainOid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&gDpRetrainOid);

    gDpScanoutOid.oid_parent = &sysctl__kern_children;
    gDpScanoutOid.oid_number = OID_AUTO;
    gDpScanoutOid.oid_kind = int(CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_KERN | CTLFLAG_LOCKED | CTLFLAG_OID2);
    gDpScanoutOid.oid_name = "tb710fu_dp_scanout";
    gDpScanoutOid.oid_handler = dpScanoutSysctl;
    gDpScanoutOid.oid_fmt = "I";
    gDpScanoutOid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&gDpScanoutOid);

    thread_t th = nullptr;
    if (kernel_thread_start(dpWorker, nullptr, &th) == KERN_SUCCESS) {
        thread_deallocate(th);
    }
    printf("TB710FU DP: Alt-Mode controller ready (kern.tb710fu_dp_status)\n");
}

} // namespace DpCtrl

extern "C" void tb710fu_dp_report(void) {
    if (!DpCtrl::gDp.started || !DpCtrl::gDp.lock) {
        printf("TB710FU DP LIVE: uninitialized\n");
        return;
    }
    char histBuf[480];
    IOLockLock(DpCtrl::gDp.lock);
    DpCtrl::formatLastSessionLocked(histBuf, sizeof(histBuf));
    printf("TB710FU DP LIVE: stage=%d err=%d alt=(cnt=%u orient=%u mux=%u svid=0x%04x pin=%u hpd=%u) "
           "phy=(aux=%d pll=%d link=%d pix=%d dp4=%d) scanout=(active=%d frames=%u fb=%ux%u)\n",
           DpCtrl::gDp.stage, DpCtrl::gDp.lastErr,
           DpCtrl::gDp.altNotifyCount, DpCtrl::gDp.orientation, DpCtrl::gDp.muxCtrl,
           DpCtrl::gDp.svid, DpCtrl::gDp.pinAssignment, DpCtrl::gDp.hpdState,
           DpPhy::gPhy.auxReady ? 1 : 0, DpPhy::gPhy.pllReady ? 1 : 0,
           DpPhy::gPhy.linkClksOn ? 1 : 0, DpPhy::gPhy.pixelClkOn ? 1 : 0,
           DpPhy::gPhy.dpOnly4Lane ? 1 : 0,
           DpCtrl::gDp.scanoutActive ? 1 : 0, DpScanout::frameCount(),
           DpScanout::gScanout.fbW, DpScanout::gScanout.fbH);
    IOLockUnlock(DpCtrl::gDp.lock);
    printf("TB710FU DP HIST: %s\n", histBuf);
}
