/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * SM8650 QMP USB3/DP Combo PHY (0x088e8000) DisplayPort mode + DISP_CC (0x0af00000) DPTX0 clocks.
 * Register offsets, clock parenting/parking, and init tables match Linux v6.10:
 *   - drivers/phy/qualcomm/phy-qcom-qmp-combo.c (sm8650_usb3dpphy_cfg, qmp_combo_com_init, qmp_v6_dp_*)
 *   - drivers/clk/qcom/dispcc-sm8650.c (DISP_CC_MDSS_DPTX0_*)
 */
#pragma once

namespace DpPhy {

constexpr uint64_t kQmpBase = 0x088e8000ULL;
constexpr uint32_t kQmpBytes = 0x3000u;
constexpr uint64_t kGccUsb = 0x00139000ULL;
constexpr uint64_t kGccPhy = 0x00150000ULL;
constexpr uint64_t kDispCcBase = 0x0af00000ULL;
constexpr uint32_t kDispCcBytes = 0xa000u;

/* qmp_combo_offsets_v3 */
constexpr uint32_t kOffCom = 0x0000u;
constexpr uint32_t kOffSerdes = 0x2000u;
constexpr uint32_t kOffTxa = 0x2200u;
constexpr uint32_t kOffTxb = 0x2600u;
constexpr uint32_t kOffDpPhy = 0x2a00u;

/* DP COM registers (relative to kOffCom) */
constexpr uint32_t kComPhyModeCtrl = 0x00u;
constexpr uint32_t kComSwReset = 0x04u;
constexpr uint32_t kComPowerDownCtrl = 0x08u;
constexpr uint32_t kComSwiCtrl = 0x0cu;
constexpr uint32_t kComTypecCtrl = 0x10u;
constexpr uint32_t kComResetOvrdCtrl = 0x1cu;

/* DP PHY registers (relative to kOffDpPhy) */
constexpr uint32_t kPhyCfg = 0x010u;
constexpr uint32_t kPhyCfg1 = 0x014u;
constexpr uint32_t kPhyPdCtl = 0x018u;
constexpr uint32_t kPhyMode = 0x01cu;
constexpr uint32_t kPhyAuxCfg0 = 0x020u;
constexpr uint32_t kPhyAuxCfg1 = 0x024u;
constexpr uint32_t kPhyAuxCfg2 = 0x028u;
constexpr uint32_t kPhyAuxCfg3 = 0x02cu;
constexpr uint32_t kPhyAuxCfg4 = 0x030u;
constexpr uint32_t kPhyAuxCfg5 = 0x034u;
constexpr uint32_t kPhyAuxCfg6 = 0x038u;
constexpr uint32_t kPhyAuxCfg7 = 0x03cu;
constexpr uint32_t kPhyAuxCfg8 = 0x040u;
constexpr uint32_t kPhyAuxCfg9 = 0x044u;
constexpr uint32_t kPhyAuxIntMask = 0x054u;
constexpr uint32_t kPhyAuxIntClear = 0x058u;
constexpr uint32_t kPhyVcoDiv = 0x070u;
constexpr uint32_t kPhyTx0Tx1LaneCtl = 0x078u;
constexpr uint32_t kPhyTx2Tx3LaneCtl = 0x09cu;
constexpr uint32_t kPhySpare0 = 0x0c8u;
constexpr uint32_t kPhyAuxIntStatus = 0x0e0u;
constexpr uint32_t kPhyStatus = 0x0e4u;

/* DP_PHY_PD_CTL (dp_phy + 0x18) bits per Qualcomm QMP DP PHY v6 & msm_drm.ko (4nm-v1.1):
 *   0x01 = DP_PWRDN, 0x02 = PSR_PWRDN (1=enter PSR power-save, 0=active mainlink/PLL!),
 *   0x04 = AUX_PWRDN, 0x08 = LANE_0_1_PWRDN, 0x10 = LANE_2_3_PWRDN,
 *   0x20 = PLL_PWRDN, 0x40 = DP_CLAMP_EN.
 *   - dp_catalog_aux_setup_v420 writes 0x67 for AUX bring-up.
 *   - dp_config_vco_rate_4nm clears PSR_PWRDN (0x02) when enabling PLL + TX lanes:
 *     0x7d (4 lanes), 0x6d (2 lanes reverse/CC2), 0x75 (2 lanes normal/CC1). */
constexpr uint32_t kPdCtlAuxBase   = 0x67u;
constexpr uint32_t kPdCtlPllBase   = 0x65u;
constexpr uint32_t kPdCtlLane01    = 0x08u;
constexpr uint32_t kPdCtlLane23    = 0x10u;

/* QSERDES V6 COM (relative to kOffSerdes) */
constexpr uint32_t kComBiasEnClkbuf = 0xdcu;
constexpr uint32_t kComResetsmCntrl = 0x118u;
constexpr uint32_t kComCmnStatus = 0x1d0u;
constexpr uint32_t kComCReadyStatus = 0x1f8u;

/* QSERDES V6 TX (relative to kOffTxa / kOffTxb) */
constexpr uint32_t kTxEmpPost1Lvl = 0x0cu;
constexpr uint32_t kTxDrvLvl = 0x14u;
constexpr uint32_t kTxTransceiverBiasEn = 0x54u;
constexpr uint32_t kTxHighzDrvrEn = 0x58u;
constexpr uint32_t kTxPolInv = 0x5cu;

/* DISP_CC DPTX0 registers (relative to kDispCcBase; Note 0x8188 LINK_DIV is read-only!) */
constexpr uint32_t kDispCcAhbCbcr = 0x80a4u;
constexpr uint32_t kDispCcDptx0LinkCbcr = 0x8040u;
constexpr uint32_t kDispCcDptx0UsbRouterLinkIntfCbcr = 0x8044u;
constexpr uint32_t kDispCcDptx0LinkIntfCbcr = 0x8048u;
constexpr uint32_t kDispCcDptx0Pixel0Cbcr = 0x8050u;
constexpr uint32_t kDispCcDptx0AuxCbcr = 0x8058u;
constexpr uint32_t kDispCcDptx0LinkCmdRcgr = 0x8170u;
constexpr uint32_t kDispCcDptx0LinkCfgRcgr = 0x8174u;
constexpr uint32_t kDispCcDptx0Pixel0CmdRcgr = 0x818cu;
constexpr uint32_t kDispCcDptx0Pixel0CfgRcgr = 0x8190u;
constexpr uint32_t kDispCcDptx0Pixel0M = 0x8194u;
constexpr uint32_t kDispCcDptx0Pixel0N = 0x8198u;
constexpr uint32_t kDispCcDptx0Pixel0D = 0x819cu;
constexpr uint32_t kDispCcDptx0AuxCmdRcgr = 0x81bcu;
constexpr uint32_t kDispCcDptx0AuxCfgRcgr = 0x81c0u;
constexpr uint32_t kDispCcMdssGdsc = 0x9000u;

struct RegVal {
    uint16_t off;
    uint8_t val;
};

static constexpr RegVal kSerdesCommon[] = {
    {0x17c, 0x15}, {0x110, 0x3b}, {0x0e4, 0x02}, {0x0e0, 0x0c},
    {0x0e8, 0x06}, {0x164, 0x30}, {0x0f4, 0x0f}, {0x078, 0x36},
    {0x074, 0x16}, {0x070, 0x06}, {0x090, 0x00}, {0x174, 0x12},
    {0x0a0, 0x3f}, {0x0a4, 0x00}, {0x140, 0x00}, {0x0bc, 0x0a},
    {0x07c, 0x14}, {0x13c, 0x00}, {0x0dc, 0x1f}, {0x170, 0x0f},
};

static constexpr RegVal kSerdesRbr[] = {
    {0x03c, 0x05}, {0x088, 0x34}, {0x094, 0xc0}, {0x098, 0x0b},
    {0x080, 0x37}, {0x084, 0x04}, {0x120, 0x04}, {0x058, 0x71}, {0x05c, 0x0c},
};

static constexpr RegVal kSerdesHbr[] = {
    {0x03c, 0x03}, {0x088, 0x34}, {0x094, 0xc0}, {0x098, 0x0b},
    {0x080, 0x07}, {0x084, 0x07}, {0x120, 0x08}, {0x058, 0x71}, {0x05c, 0x0c},
};

static constexpr RegVal kSerdesHbr2[] = {
    {0x03c, 0x01}, {0x088, 0x46}, {0x094, 0x00}, {0x098, 0x05},
    {0x080, 0x0f}, {0x084, 0x0e}, {0x120, 0x08}, {0x058, 0x97}, {0x05c, 0x10},
};

static constexpr RegVal kSerdesHbr3[] = {
    {0x03c, 0x00}, {0x088, 0x34}, {0x094, 0xc0}, {0x098, 0x0b},
    {0x080, 0x17}, {0x084, 0x15}, {0x120, 0x08}, {0x058, 0x71}, {0x05c, 0x0c},
};

static constexpr RegVal kTxCommon[] = {
    {0x0c8, 0x40}, {0x020, 0x30}, {0x02c, 0x3b}, {0x008, 0x0f},
    {0x01c, 0x03}, {0x0c0, 0x0f}, {0x060, 0x00}, {0x0c4, 0x00},
    {0x03c, 0x0c}, {0x040, 0x0c}, {0x024, 0x04},
};

static constexpr uint8_t kSwingRbrHbr[4][4] = {
    {0x27, 0x2f, 0x36, 0x3f},
    {0x31, 0x3e, 0x3f, 0xff},
    {0x36, 0x3f, 0xff, 0xff},
    {0x3f, 0xff, 0xff, 0xff},
};

static constexpr uint8_t kPreRbrHbr[4][4] = {
    {0x20, 0x2d, 0x34, 0x3a},
    {0x20, 0x2e, 0x35, 0xff},
    {0x20, 0x2e, 0xff, 0xff},
    {0x22, 0xff, 0xff, 0xff},
};

static constexpr uint8_t kSwingHbr23[4][4] = {
    {0x22, 0x32, 0x36, 0x3a},
    {0x29, 0x39, 0x3f, 0xff},
    {0x30, 0x3f, 0xff, 0xff},
    {0x3f, 0xff, 0xff, 0xff},
};

static constexpr uint8_t kPreHbr23[4][4] = {
    {0x20, 0x2c, 0x35, 0x3b},
    {0x22, 0x2e, 0x36, 0xff},
    {0x22, 0x31, 0xff, 0xff},
    {0x24, 0xff, 0xff, 0xff},
};

struct State {
    MmioRegion qmp, gccUsb, gccPhy, dispCc;
    bool mapped;
    bool rail;
    bool refClk;
    bool auxReady;
    bool pllReady;
    bool auxClkOn;
    bool linkClksOn;
    bool pixelClkOn;
    bool reverse;
    bool dpOnly4Lane;
    uint32_t linkRateMbps;
    uint32_t lanes;
    uint32_t pixelM;
    uint32_t pixelN;
    uint32_t lastCReady;
    uint32_t lastCmnStatus;
    uint32_t lastPhyStatus;
};

static State gPhy = {};

static inline uint32_t rd(const MmioRegion &r, uint32_t off) {
    return r.va[off / 4u];
}

static inline void wr(const MmioRegion &r, uint32_t off, uint32_t v) {
    r.va[off / 4u] = v;
    barrier();
}

static inline void rmw(const MmioRegion &r, uint32_t off, uint32_t mask, uint32_t val) {
    wr(r, off, (rd(r, off) & ~mask) | (val & mask));
}

static inline void writeTbl(const MmioRegion &r, uint32_t base, const RegVal *tbl, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        wr(r, base + tbl[i].off, tbl[i].val);
    }
}

static bool pollMask(const MmioRegion &r, uint32_t off, uint32_t mask, uint32_t exp,
                     unsigned tries, unsigned delayUs) {
    for (unsigned i = 0; i < tries; ++i) {
        const uint32_t v = rd(r, off);
        if (v == UINT32_MAX) return false;
        if ((v & mask) == exp) return true;
        IODelay(delayUs);
    }
    return false;
}

static bool enableCbcr(const MmioRegion &r, uint32_t off) {
    const uint32_t v = rd(r, off);
    if ((v & 1u) != 0u && (v & (1u << 31)) == 0u) return true;
    wr(r, off, v | 1u);
    return pollMask(r, off, 1u << 31, 0u, 250, 10);
}

static void disableCbcr(const MmioRegion &r, uint32_t off) {
    const uint32_t v = rd(r, off);
    if ((v & 1u) == 0u) return;
    wr(r, off, v & ~1u);
    (void)pollMask(r, off, 1u << 31, 1u << 31, 250, 10);
}

static bool updateRcgr(const MmioRegion &r, uint32_t cmdOff, uint32_t cfgOff, uint32_t cfgVal) {
    wr(r, cfgOff, cfgVal);
    wr(r, cmdOff, rd(r, cmdOff) | 1u);
    return pollMask(r, cmdOff, 1u, 0u, 250, 10);
}

static bool ensureMappedLocked() {
    if (gPhy.mapped) return true;
    if (!mapMmio(gPhy.qmp, kQmpBase, kQmpBytes) ||
        !mapMmio(gPhy.gccUsb, kGccUsb, 0x1000u) ||
        !mapMmio(gPhy.gccPhy, kGccPhy, 0x1000u) ||
        !mapMmio(gPhy.dispCc, kDispCcBase, kDispCcBytes)) {
        unmapMmio(gPhy.qmp);
        unmapMmio(gPhy.gccUsb);
        unmapMmio(gPhy.gccPhy);
        unmapMmio(gPhy.dispCc);
        return false;
    }
    gPhy.mapped = true;
    return true;
}

/* Matches dp_catalog_aux_clear_hw_int_v420 on QMP DP PHY v6 (dp_phy + 0xe0 / dp_phy + 0x58) */
static void clearAuxHwIrq() {
    if (!gPhy.mapped || !gPhy.auxClkOn) return;
    (void)rd(gPhy.qmp, kOffDpPhy + kPhyAuxIntStatus);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxIntClear, 0x1fu);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxIntClear, 0x9fu);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxIntClear, 0x00u);
}

/* Park DISP_CC PIXEL0 RCG back onto BI_TCXO (src_sel=0, mode=0, hid_div=1) while DP PLL is still alive */
static void stopPixelClockLocked() {
    if (!gPhy.mapped) return;
    if (gPhy.pixelClkOn || (rd(gPhy.dispCc, kDispCcDptx0Pixel0Cbcr) & 1u) != 0u) {
        disableCbcr(gPhy.dispCc, kDispCcDptx0Pixel0Cbcr);
        if (gPhy.pllReady) {
            (void)updateRcgr(gPhy.dispCc, kDispCcDptx0Pixel0CmdRcgr, kDispCcDptx0Pixel0CfgRcgr, 0x00000001u);
        }
        wr(gPhy.dispCc, kDispCcDptx0Pixel0M, 0u);
        wr(gPhy.dispCc, kDispCcDptx0Pixel0N, 0u);
        wr(gPhy.dispCc, kDispCcDptx0Pixel0D, 0u);
    }
    gPhy.pixelClkOn = false;
}

/* Park DISP_CC LINK RCG back onto BI_TCXO (src_sel=0, hid_div=1) while DP PLL is still alive */
static void stopLinkClocksLocked() {
    if (!gPhy.mapped) return;
    stopPixelClockLocked();
    if (gPhy.linkClksOn ||
        (rd(gPhy.dispCc, kDispCcDptx0LinkCbcr) & 1u) != 0u ||
        (rd(gPhy.dispCc, kDispCcDptx0LinkIntfCbcr) & 1u) != 0u) {
        disableCbcr(gPhy.dispCc, kDispCcDptx0LinkIntfCbcr);
        disableCbcr(gPhy.dispCc, kDispCcDptx0UsbRouterLinkIntfCbcr);
        disableCbcr(gPhy.dispCc, kDispCcDptx0LinkCbcr);
        if (gPhy.pllReady) {
            (void)updateRcgr(gPhy.dispCc, kDispCcDptx0LinkCmdRcgr, kDispCcDptx0LinkCfgRcgr, 0x00000001u);
        }
    }
    gPhy.linkClksOn = false;
}

static void stopLinkAndStream() {
    ensureComboPhyLock();
    if (gComboPhyLock) IOLockLock(gComboPhyLock);
    stopLinkClocksLocked();
    if (gPhy.mapped && gPhy.auxReady) {
        /* Keep AUX + PLL bias un-clamped (0x67), power down TX lanes & PLL lock state */
        wr(gPhy.qmp, kOffDpPhy + kPhyPdCtl, kPdCtlAuxBase);
    }
    gPhy.pllReady = false;
    gPhy.linkRateMbps = 0u;
    gPhy.lanes = 0u;
    if (gComboPhyLock) IOLockUnlock(gComboPhyLock);
}

static bool initAuxLocked(bool reverse, bool dpOnly4Lane) {
    if (!ensureMappedLocked()) return false;
    if (!gPhy.rail) {
        if (!comboSupplyRetainLocked(2u)) {
            printf("TB710FU DP: USB3/DP PHY supply (ldog3 912mV) enable failed\n");
            return false;
        }
        gPhy.rail = true;
    }
    if (!gPhy.refClk) {
        if (!comboRefClkRetainLocked(2u)) {
            printf("TB710FU DP: TCSR USB3/DP PHY refclk (0x01ff1108) enable failed\n");
            return false;
        }
        gPhy.refClk = true;
    }

    /* Ensure DISP_CC MDSS_GDSC (0x0af09000) is powered on (dp_config_vco_rate_4nm checks bit 31 PWR_ON) */
    const uint32_t mdssGdsc = rd(gPhy.dispCc, kDispCcMdssGdsc);
    if ((mdssGdsc & 1u) != 0u || (mdssGdsc & (1u << 31)) == 0u) {
        wr(gPhy.dispCc, kDispCcMdssGdsc, mdssGdsc & ~1u);
        (void)pollMask(gPhy.dispCc, kDispCcMdssGdsc, 1u << 31, 1u << 31, 200, 10);
    }

    /* Power on USB3_PHY_GDSC and enable GCC PHY AUX/COM_AUX clocks */
    const uint32_t gdsc = rd(gPhy.gccPhy, 0x18u);
    wr(gPhy.gccPhy, 0x18u, (gdsc & ~1u) | (1u << 11));
    if (!pollMask(gPhy.gccPhy, 0x1cu, 1u << 16, 1u << 16, 200, 50)) {
        printf("TB710FU DP: USB3_PHY_GDSC power-on timeout\n");
    }

    /* Ensure GCC AUX source = BI_TCXO (cfg=1) if not yet configured, then enable AUX + COM_AUX */
    if (((rd(gPhy.gccUsb, 0x60u) | rd(gPhy.gccUsb, 0x64u)) & 1u) == 0u) {
        rmw(gPhy.gccUsb, 0x74u, 0x71fu, 1u);
        rmw(gPhy.gccUsb, 0x70u, 1u, 1u);
        (void)pollMask(gPhy.gccUsb, 0x70u, 1u, 0u, 100, 10);
    }
    (void)enableCbcr(gPhy.gccUsb, 0x60u);
    (void)enableCbcr(gPhy.gccUsb, 0x64u);
    /* Enable GCC_USB3_PRIM_PHY_PIPE_CLK (core_usb_pipe_clk in dtb_3.dtb qcom,dp_display@ae154000) */
    wr(gPhy.gccUsb, 0x68u, rd(gPhy.gccUsb, 0x68u) | 1u);

    /* Enable DISP_CC AHB + DPTX0 AUX clock (parent 0 = BI_TCXO 19.2 MHz) first */
    (void)enableCbcr(gPhy.dispCc, kDispCcAhbCbcr);
    (void)updateRcgr(gPhy.dispCc, kDispCcDptx0AuxCmdRcgr, kDispCcDptx0AuxCfgRcgr, 0x00000001u);
    gPhy.auxClkOn = enableCbcr(gPhy.dispCc, kDispCcDptx0AuxCbcr);

    /* If AUX is already initialized with the exact same orientation and lane mode, skip COM re-init */
    if (gPhy.auxReady && gPhy.reverse == reverse && gPhy.dpOnly4Lane == dpOnly4Lane) {
        return true;
    }

    /* If link clocks were running from a previous configuration, park them before touching COM */
    stopLinkClocksLocked();
    gPhy.pllReady = false;

    /* Deassert GCC PHY & COM resets only when USB3 PCS is not actively running */
    if (!Usb3Phy::state.ready) {
        wr(gPhy.gccPhy, 0x00u, 1u);
        wr(gPhy.gccPhy, 0x08u, 1u);
        IODelay(20);
        wr(gPhy.gccPhy, 0x08u, 0u);
        wr(gPhy.gccPhy, 0x00u, 0u);
        IODelay(20);
    }

    /* Matches Linux qmp_combo_com_init() in drivers/phy/qualcomm/phy-qcom-qmp-combo.c */
    if (!Usb3Phy::state.ready) {
        rmw(gPhy.qmp, kOffCom + kComPowerDownCtrl, 0x01u, 0x01u);
        rmw(gPhy.qmp, kOffCom + kComResetOvrdCtrl, 0x0fu, 0x0fu);
        wr(gPhy.qmp, kOffCom + kComTypecCtrl, 0x02u | (reverse ? 0x01u : 0x00u));
        wr(gPhy.qmp, kOffCom + kComPhyModeCtrl, dpOnly4Lane ? 0x02u : 0x03u);
        rmw(gPhy.qmp, kOffCom + kComResetOvrdCtrl, dpOnly4Lane ? 0x03u : 0x0fu, 0x00u);
        rmw(gPhy.qmp, kOffCom + kComSwiCtrl, 0x03u, 0x00u);
        rmw(gPhy.qmp, kOffCom + kComSwReset, 0x01u, 0x00u);
    } else {
        /* USB3 is already running on this combo dock: enable DP alongside USB3 without resetting USB3! */
        rmw(gPhy.qmp, kOffCom + kComPowerDownCtrl, 0x01u, 0x01u);
        wr(gPhy.qmp, kOffCom + kComTypecCtrl, 0x02u | (reverse ? 0x01u : 0x00u));
        wr(gPhy.qmp, kOffCom + kComPhyModeCtrl, 0x03u);
        rmw(gPhy.qmp, kOffCom + kComResetOvrdCtrl, 0x0fu, 0x00u);
        rmw(gPhy.qmp, kOffCom + kComSwiCtrl, 0x03u, 0x00u);
        rmw(gPhy.qmp, kOffCom + kComSwReset, 0x01u, 0x00u);
    }

    /* dp_catalog_aux_setup_v420 + qmp_v4_dp_aux_init (0x67 enables DP_CLAMP_EN + AUX_PWRDN + PSR_PWRDN + PLL_PWRDN!) */
    wr(gPhy.qmp, kOffDpPhy + kPhyPdCtl, 0x00u);
    IODelay(20);
    wr(gPhy.qmp, kOffDpPhy + kPhyPdCtl, kPdCtlAuxBase);
    wr(gPhy.qmp, kOffSerdes + kComBiasEnClkbuf, 0x1fu);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg0, 0x00u);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg1, 0x13u);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg2, 0xa4u);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg3, 0x00u);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg4, 0x0au);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg5, 0x26u);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg6, 0x0au);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg7, 0x03u);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg8, 0xb7u);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg9, 0x03u);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxIntMask, 0x1fu);

    gPhy.reverse = reverse;
    gPhy.dpOnly4Lane = dpOnly4Lane;
    gPhy.auxReady = true;
    __atomic_store_n(&gDpAuxActive, 1u, __ATOMIC_RELEASE);
    return true;
}

static bool initAux(bool reverse, bool dpOnly4Lane) {
    ensureComboPhyLock();
    if (gComboPhyLock) IOLockLock(gComboPhyLock);
    const bool ok = initAuxLocked(reverse, dpOnly4Lane);
    if (gComboPhyLock) IOLockUnlock(gComboPhyLock);
    return ok;
}

static void setAuxCfg1(uint8_t val) {
    ensureComboPhyLock();
    if (gComboPhyLock) IOLockLock(gComboPhyLock);
    if (gPhy.mapped && gPhy.auxReady) {
        wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg1, val);
    }
    if (gComboPhyLock) IOLockUnlock(gComboPhyLock);
}

static uint32_t readMdssGdsc() {
    return gPhy.mapped ? rd(gPhy.dispCc, kDispCcMdssGdsc) : 0u;
}

static uint32_t readAuxPhyIntStatus() {
    return gPhy.mapped ? rd(gPhy.qmp, kOffDpPhy + kPhyAuxIntStatus) : 0u;
}

static uint32_t readDpPhyStatus() {
    return gPhy.mapped ? rd(gPhy.qmp, kOffDpPhy + kPhyStatus) : 0u;
}

static void setSwingPreLocked(uint32_t linkRateMbps, uint32_t vLevel, uint32_t pLevel) {
    if (!gPhy.mapped) return;
    if (vLevel > 3u) vLevel = 3u;
    if (pLevel > 3u) pLevel = 3u;
    if (vLevel + pLevel > 3u) pLevel = 3u - vLevel;
    const uint8_t rawSwing = (linkRateMbps <= 2700u) ? kSwingRbrHbr[vLevel][pLevel] : kSwingHbr23[vLevel][pLevel];
    const uint8_t rawPre = (linkRateMbps <= 2700u) ? kPreRbrHbr[vLevel][pLevel] : kPreHbr23[vLevel][pLevel];
    if (rawSwing == 0xffu || rawPre == 0xffu) return;
    const uint8_t sVal = static_cast<uint8_t>(rawSwing | 0x20u);
    const uint8_t pVal = static_cast<uint8_t>(rawPre | 0x20u);
    wr(gPhy.qmp, kOffTxa + kTxDrvLvl, sVal);
    wr(gPhy.qmp, kOffTxa + kTxEmpPost1Lvl, pVal);
    wr(gPhy.qmp, kOffTxb + kTxDrvLvl, sVal);
    wr(gPhy.qmp, kOffTxb + kTxEmpPost1Lvl, pVal);
}

static void setSwingPre(uint32_t linkRateMbps, uint32_t vLevel, uint32_t pLevel) {
    ensureComboPhyLock();
    if (gComboPhyLock) IOLockLock(gComboPhyLock);
    setSwingPreLocked(linkRateMbps, vLevel, pLevel);
    if (gComboPhyLock) IOLockUnlock(gComboPhyLock);
}

static bool configureLinkLocked(uint32_t linkRateMbps, uint32_t lanes, bool reverse,
                                bool dpOnly4Lane, bool downspread) {
    if (!gPhy.auxReady && !initAuxLocked(reverse, dpOnly4Lane)) return false;

    /* Park DISP_CC link & pixel RCGs on BI_TCXO before changing QMP DP SERDES PLL frequency! */
    stopLinkClocksLocked();
    gPhy.pllReady = false;

    const RegVal *rateTbl = nullptr;
    size_t rateLen = 0;
    uint32_t vcoDiv = 1u;
    uint8_t sscStep1 = 0x92u, sscStep2 = 0x01u;
    switch (linkRateMbps) {
    case 1620u: rateTbl = kSerdesRbr; rateLen = sizeof(kSerdesRbr) / sizeof(kSerdesRbr[0]); vcoDiv = 1u; break;
    case 2700u: rateTbl = kSerdesHbr; rateLen = sizeof(kSerdesHbr) / sizeof(kSerdesHbr[0]); vcoDiv = 1u; break;
    case 5400u:
        rateTbl = kSerdesHbr2;
        rateLen = sizeof(kSerdesHbr2) / sizeof(kSerdesHbr2[0]);
        vcoDiv = 2u;
        sscStep1 = 0x18u;
        sscStep2 = 0x02u;
        break;
    case 8100u: rateTbl = kSerdesHbr3; rateLen = sizeof(kSerdesHbr3) / sizeof(kSerdesHbr3[0]); vcoDiv = 0u; break;
    default: return false;
    }

    /* Reset DP PHY PLL power state while keeping AUX un-clamped (0x67) */
    wr(gPhy.qmp, kOffDpPhy + kPhyPdCtl, kPdCtlAuxBase);
    IODelay(100);

    writeTbl(gPhy.qmp, kOffSerdes, kSerdesCommon, sizeof(kSerdesCommon) / sizeof(kSerdesCommon[0]));
    writeTbl(gPhy.qmp, kOffSerdes, rateTbl, rateLen);
    /* Exact 4nm-v1.1 SSC registers from msm_drm.ko (.rodata+0x484c / dp_config_vco_rate_4nm @ 0x4df9c) */
    if (downspread) {
        wr(gPhy.qmp, kOffSerdes + 0x0c0u, 0x01u);     /* QSERDES_COM_SSC_EN_CENTER */
        wr(gPhy.qmp, kOffSerdes + 0x0c4u, 0x00u);     /* QSERDES_COM_SSC_ADJ_PER1 */
        wr(gPhy.qmp, kOffSerdes + 0x0ccu, 0x6bu);     /* QSERDES_COM_SSC_PER1 */
        wr(gPhy.qmp, kOffSerdes + 0x0d0u, 0x02u);     /* QSERDES_COM_SSC_PER2 */
        wr(gPhy.qmp, kOffSerdes + 0x060u, sscStep1);  /* QSERDES_COM_SSC_STEP_SIZE1_MODE0 */
        wr(gPhy.qmp, kOffSerdes + 0x064u, sscStep2);  /* QSERDES_COM_SSC_STEP_SIZE2_MODE0 */
    } else {
        wr(gPhy.qmp, kOffSerdes + 0x0c0u, 0x00u);
        wr(gPhy.qmp, kOffSerdes + 0x0c4u, 0x00u);
        wr(gPhy.qmp, kOffSerdes + 0x0ccu, 0x00u);
        wr(gPhy.qmp, kOffSerdes + 0x0d0u, 0x00u);
        wr(gPhy.qmp, kOffSerdes + 0x060u, 0x00u);
        wr(gPhy.qmp, kOffSerdes + 0x064u, 0x00u);
    }
    writeTbl(gPhy.qmp, kOffTxa, kTxCommon, sizeof(kTxCommon) / sizeof(kTxCommon[0]));
    writeTbl(gPhy.qmp, kOffTxb, kTxCommon, sizeof(kTxCommon) / sizeof(kTxCommon[0]));

    setSwingPreLocked(linkRateMbps, 0u, 0u);

    /* dp_config_vco_rate_4nm (4nm-v1.1): clear bit 1 (PSR_PWRDN): 0x7d (4L), 0x6d (2L rev), 0x75 (2L norm) */
    wr(gPhy.qmp, kOffDpPhy + kPhyCfg1, 0x0fu);
    uint32_t pdCtl = kPdCtlPllBase; /* 0x65: DP_PWRDN | AUX_PWRDN | PLL_PWRDN | DP_CLAMP_EN (PSR_PWRDN=0!) */
    if (lanes == 4u || reverse) pdCtl |= kPdCtlLane01;  /* 0x08: LANE_0_1_PWRDN */
    if (lanes == 4u || !reverse) pdCtl |= kPdCtlLane23; /* 0x10: LANE_2_3_PWRDN */
    wr(gPhy.qmp, kOffDpPhy + kPhyPdCtl, pdCtl);
    wr(gPhy.qmp, kOffDpPhy + kPhySpare0, (reverse ? 0x20u : 0x10u) | (lanes & 0x0fu));
    /* On 4-lane DP-only mode (sm8650), qmp_combo_configure_dp_mode writes 0x4c if reverse else 0x5c */
    wr(gPhy.qmp, kOffDpPhy + kPhyMode, reverse ? 0x4cu : 0x5cu);

    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg1, 0x13u);
    wr(gPhy.qmp, kOffDpPhy + kPhyAuxCfg2, 0xa4u);
    wr(gPhy.qmp, kOffDpPhy + kPhyTx0Tx1LaneCtl, 0x05u);
    wr(gPhy.qmp, kOffDpPhy + kPhyTx2Tx3LaneCtl, 0x05u);
    wr(gPhy.qmp, kOffDpPhy + kPhyVcoDiv, vcoDiv);

    wr(gPhy.qmp, kOffDpPhy + kPhyCfg, 0x01u);
    wr(gPhy.qmp, kOffDpPhy + kPhyCfg, 0x05u);
    wr(gPhy.qmp, kOffDpPhy + kPhyCfg, 0x01u);
    wr(gPhy.qmp, kOffDpPhy + kPhyCfg, 0x09u);
    wr(gPhy.qmp, kOffSerdes + kComResetsmCntrl, 0x20u);

    if (!pollMask(gPhy.qmp, kOffSerdes + kComCReadyStatus, 0x01u, 0x01u, 50, 500) ||
        !pollMask(gPhy.qmp, kOffSerdes + kComCmnStatus, 0x03u, 0x03u, 50, 500)) {
        gPhy.lastCReady = rd(gPhy.qmp, kOffSerdes + kComCReadyStatus);
        gPhy.lastCmnStatus = rd(gPhy.qmp, kOffSerdes + kComCmnStatus);
        gPhy.lastPhyStatus = rd(gPhy.qmp, kOffDpPhy + kPhyStatus);
        printf("TB710FU DP: PHY PLL lock timeout (c_ready=%02x cmn=%02x)\n",
               gPhy.lastCReady, gPhy.lastCmnStatus);
        return false;
    }
    gPhy.lastCReady = rd(gPhy.qmp, kOffSerdes + kComCReadyStatus);
    gPhy.lastCmnStatus = rd(gPhy.qmp, kOffSerdes + kComCmnStatus);

    wr(gPhy.qmp, kOffDpPhy + kPhyCfg, 0x19u);
    if (!pollMask(gPhy.qmp, kOffDpPhy + kPhyStatus, 0x03u, 0x03u, 50, 500)) {
        gPhy.lastPhyStatus = rd(gPhy.qmp, kOffDpPhy + kPhyStatus);
        printf("TB710FU DP: PHY_STATUS ready timeout (status=%02x)\n", gPhy.lastPhyStatus);
        return false;
    }
    gPhy.lastPhyStatus = rd(gPhy.qmp, kOffDpPhy + kPhyStatus);
    gPhy.pllReady = true;

    /* Enable DISP_CC DPTX0 link clocks (parent 1 = DP0_PHY_PLL_LINK_CLK, hid_div = 1).
     * Do NOT overwrite 0x8188 (DISP_CC_MDSS_DPTX0_LINK_DIV_CLK_SRC is read-only in dispcc-sm8650.c)! */
    if (!updateRcgr(gPhy.dispCc, kDispCcDptx0LinkCmdRcgr, kDispCcDptx0LinkCfgRcgr, (1u << 8) | 1u)) {
        printf("TB710FU DP: LINK_CMD_RCGR update timeout\n");
        return false;
    }
    const bool okLink = enableCbcr(gPhy.dispCc, kDispCcDptx0LinkCbcr);
    const bool okIntf = enableCbcr(gPhy.dispCc, kDispCcDptx0LinkIntfCbcr);
    (void)enableCbcr(gPhy.dispCc, kDispCcDptx0UsbRouterLinkIntfCbcr);
    if (!okLink || !okIntf) {
        printf("TB710FU DP: LINK CBCR enable failed (link=%d intf=%d)\n", okLink ? 1 : 0, okIntf ? 1 : 0);
        stopLinkClocksLocked();
        return false;
    }
    gPhy.linkClksOn = true;

    /* Lane bias & driver enable after link clock is running (qmp_v4_configure_dp_phy) */
    uint32_t bias0, bias1, drvr0, drvr1;
    if (lanes == 1u) {
        bias0 = reverse ? 0x3eu : 0x15u;
        bias1 = reverse ? 0x15u : 0x3eu;
        drvr0 = reverse ? 0x13u : 0x10u;
        drvr1 = reverse ? 0x10u : 0x13u;
    } else if (lanes == 2u) {
        bias0 = reverse ? 0x3fu : 0x15u;
        bias1 = reverse ? 0x15u : 0x3fu;
        drvr0 = 0x10u;
        drvr1 = 0x10u;
    } else {
        bias0 = 0x3fu;
        bias1 = 0x3fu;
        drvr0 = 0x10u;
        drvr1 = 0x10u;
    }
    wr(gPhy.qmp, kOffTxa + kTxHighzDrvrEn, drvr0);
    wr(gPhy.qmp, kOffTxa + kTxTransceiverBiasEn, bias0);
    wr(gPhy.qmp, kOffTxb + kTxHighzDrvrEn, drvr1);
    wr(gPhy.qmp, kOffTxb + kTxTransceiverBiasEn, bias1);

    wr(gPhy.qmp, kOffDpPhy + kPhyCfg, 0x18u);
    IODelay(2000);
    wr(gPhy.qmp, kOffDpPhy + kPhyCfg, 0x19u);
    if (!pollMask(gPhy.qmp, kOffDpPhy + kPhyStatus, 0x02u, 0x02u, 50, 500)) {
        gPhy.lastPhyStatus = rd(gPhy.qmp, kOffDpPhy + kPhyStatus);
        printf("TB710FU DP: PHY_STATUS post-lane timeout (status=%02x)\n", gPhy.lastPhyStatus);
        stopLinkClocksLocked();
        gPhy.pllReady = false;
        return false;
    }
    gPhy.lastPhyStatus = rd(gPhy.qmp, kOffDpPhy + kPhyStatus);

    wr(gPhy.qmp, kOffTxa + kTxPolInv, 0x0au);
    wr(gPhy.qmp, kOffTxb + kTxPolInv, 0x0au);
    setSwingPreLocked(linkRateMbps, 0u, 0u);

    gPhy.linkRateMbps = linkRateMbps;
    gPhy.lanes = lanes;
    return true;
}

static bool configureLink(uint32_t linkRateMbps, uint32_t lanes, bool reverse,
                          bool dpOnly4Lane, bool downspread = false) {
    ensureComboPhyLock();
    if (gComboPhyLock) IOLockLock(gComboPhyLock);
    const bool ok = configureLinkLocked(linkRateMbps, lanes, reverse, dpOnly4Lane, downspread);
    if (gComboPhyLock) IOLockUnlock(gComboPhyLock);
    return ok;
}

/* Best rational approximation (continued fractions, matching Linux lib/math/rational.c)
 * so DISP_CC_MDSS_DPTX0_PIXEL0 M/N/D and DP MSA MVID/NVID match dp_catalog_ctrl_config_msa 1:1. */
static void bestRational16(uint32_t givenNum, uint32_t givenDen,
                           uint32_t maxNum, uint32_t maxDen,
                           uint32_t &bestNum, uint32_t &bestDen) {
    uint64_t n0 = 0, d0 = 1, n1 = 1, d1 = 0;
    uint64_t n = givenNum, d = givenDen;
    while (d != 0) {
        const uint64_t t = n / d;
        if ((n1 * t + n0 > maxNum) || (d1 * t + d0 > maxDen)) {
            uint64_t bestT = (maxDen - d0) / (d1 ? d1 : 1);
            if (n1 != 0) {
                const uint64_t tNum = (maxNum - n0) / n1;
                if (tNum < bestT) bestT = tNum;
            }
            n1 = n0 + bestT * n1;
            d1 = d0 + bestT * d1;
            break;
        }
        const uint64_t nextN = n0 + t * n1;
        const uint64_t nextD = d0 + t * d1;
        n0 = n1; d0 = d1;
        n1 = nextN; d1 = nextD;
        const uint64_t rem = n % d;
        n = d;
        d = rem;
    }
    bestNum = (n1 > 0) ? static_cast<uint32_t>(n1) : 1u;
    bestDen = (d1 > bestNum) ? static_cast<uint32_t>(d1) : (bestNum + 1u);
}

static bool configurePixelClock(uint32_t pixelKhz, uint32_t linkRateMbps) {
    ensureComboPhyLock();
    if (gComboPhyLock) IOLockLock(gComboPhyLock);
    if (!gPhy.mapped || !gPhy.pllReady || !gPhy.linkClksOn || !pixelKhz) {
        if (gComboPhyLock) IOLockUnlock(gComboPhyLock);
        return false;
    }

    stopPixelClockLocked();

    /* VCO_DIV output frequency in kHz:
     * RBR 1620 -> /2 = 810000 kHz, HBR 2700 -> /2 = 1350000 kHz,
     * HBR2 5400 -> /4 = 1350000 kHz, HBR3 8100 -> /6 = 1350000 kHz */
    const uint32_t parentKhz = (linkRateMbps == 1620u) ? 810000u : 1350000u;
    uint32_t m = 1u, n = 2u;
    /* Keep n <= 32767 (15-bit safe range for 16-bit two's-complement MND counter) */
    bestRational16(pixelKhz, parentKhz, 32767u, 32767u, m, n);
    if (m == 0u) m = 1u;
    if (n <= m) n = m + 1u;

    const uint32_t pixelM = m & 0xffffu;
    const uint32_t pixelN = (~(n - m)) & 0xffffu;
    const uint32_t pixelD = (~n) & 0xffffu;

    wr(gPhy.dispCc, kDispCcDptx0Pixel0M, pixelM);
    wr(gPhy.dispCc, kDispCcDptx0Pixel0N, pixelN);
    wr(gPhy.dispCc, kDispCcDptx0Pixel0D, pixelD);
    /* src_sel = 2 (DP0_PHY_PLL_VCO_DIV_CLK, bits 10:8), mode = 2 (dual-edge MND, bits 13:12), hid_div = 1 (div-1) */
    const uint32_t cfg = (2u << 12) | (2u << 8) | 1u;
    const bool okRcg = updateRcgr(gPhy.dispCc, kDispCcDptx0Pixel0CmdRcgr, kDispCcDptx0Pixel0CfgRcgr, cfg);
    const bool okCbcr = okRcg && enableCbcr(gPhy.dispCc, kDispCcDptx0Pixel0Cbcr);
    if (okCbcr) {
        gPhy.pixelClkOn = true;
        gPhy.pixelM = pixelM;
        gPhy.pixelN = pixelN;
    }
    if (gComboPhyLock) IOLockUnlock(gComboPhyLock);
    return okCbcr;
}

static void powerOff() {
    ensureComboPhyLock();
    if (gComboPhyLock) IOLockLock(gComboPhyLock);

    __atomic_store_n(&gDpAuxActive, 0u, __ATOMIC_RELEASE);
    if (gPhy.mapped) {
        /* 1. Park pixel & link RCGs back onto BI_TCXO BEFORE powering off QMP DP PLL! */
        stopLinkClocksLocked();
        if (gPhy.auxClkOn) {
            disableCbcr(gPhy.dispCc, kDispCcDptx0AuxCbcr);
            gPhy.auxClkOn = false;
        }
        /* 2. Now it is 100% safe to power down QMP DP PHY & PLL */
        wr(gPhy.qmp, kOffDpPhy + kPhyPdCtl, 0x00u);
    }
    if (gPhy.refClk) {
        comboRefClkReleaseLocked(2u);
        gPhy.refClk = false;
    }
    if (gPhy.rail) {
        comboSupplyReleaseLocked(2u);
        gPhy.rail = false;
    }
    gPhy.pllReady = false;
    gPhy.auxReady = false;
    gPhy.dpOnly4Lane = false;
    gPhy.linkRateMbps = 0u;
    gPhy.lanes = 0u;
    gPhy.pixelM = 0u;
    gPhy.pixelN = 0u;

    if (gComboPhyLock) IOLockUnlock(gComboPhyLock);
}

} // namespace DpPhy
