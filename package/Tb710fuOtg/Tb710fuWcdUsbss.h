/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * TB710FU (SM8650Q-AB) WCD9395 Type-C USB2 D+/D- & DisplayPort AUX SBU1/SBU2 matrix switch driver.
 *
 * Hardware provenance (sm8650.dtsi + sm8650-lenovo-tb710fu.dts + factory wcd_usbss_i2c.ko):
 *   - Bus: qupv3_id_0 / i2c3 (0x00a8c000, SE3), GPIO44 SDA (0x0f12c000) / GPIO45 SCL (0x0f12d000).
 *   - Slave: wcd939x_i2c@e (7-bit I2C address 0x0e, paged via register 0x00 = reg >> 8).
 *   - Supply: pm_humu_l15 1.8V (enabled at boot by CdcBoardPower.h).
 *   - Because QUP1 SE I2C engines on TB710FU have GENI_IF_DISABLE=0x1, transactions use
 *     open-drain TLMM GPIO bit-bang I2C (~100 kHz) and restore the original TLMM pin configs.
 */
#pragma once

namespace WcdUsbss {

constexpr uint64_t kTlmmGpio44Base = 0x0f12c000ULL; /* 0x0000 = GPIO44 SDA, 0x1000 = GPIO45 SCL */
constexpr uint32_t kTlmmSpanBytes  = 0x2000u;
constexpr uint8_t  kI2cAddr7       = 0x0eu;

/* TLMM open-drain constants (SM8650: +0x0 CFG, +0x4 IN_OUT) */
constexpr uint32_t kTlmmOeBit         = (1u << 9);
constexpr uint32_t kTlmmPullUp        = 3u;
constexpr uint32_t kTlmmOpenDrainHigh = kTlmmPullUp; /* func=0, OE=0, internal pull-up */
constexpr uint32_t kTlmmDriveLow      = kTlmmOeBit;  /* func=0, OE=1, drive 0 */

/* WCD939x USBSS paged registers (page = reg >> 8 written to reg 0x00) */
constexpr uint16_t kRegPmpEn         = 0x001u;
constexpr uint16_t kRegPmpOut1       = 0x002u;
constexpr uint16_t kRegRcoMisc1      = 0x01eu;
constexpr uint16_t kRegRcoMisc2      = 0x01fu;
constexpr uint16_t kRegDpDnMisc1     = 0x020u;
constexpr uint16_t kRegDpDnMisc2     = 0x021u;
constexpr uint16_t kRegDpEn          = 0x022u;
constexpr uint16_t kRegMg1En         = 0x024u;
constexpr uint16_t kRegMg1Bias       = 0x025u;
constexpr uint16_t kRegMg1Misc       = 0x027u;
constexpr uint16_t kRegMg2En         = 0x028u;
constexpr uint16_t kRegMg2Bias       = 0x029u;
constexpr uint16_t kRegMg2Misc       = 0x02bu;
constexpr uint16_t kRegPmpMisc1      = 0x02cu;
constexpr uint16_t kRegAudLeftSwSlow = 0x03du;
constexpr uint16_t kRegAudRightSwSlow= 0x043u;
constexpr uint16_t kRegSwBiasCtl     = 0x063u;
constexpr uint16_t kRegDispAuxpThr   = 0x080u;
constexpr uint16_t kRegDispAuxpCtl   = 0x081u;
constexpr uint16_t kRegDispAuxmThr   = 0x082u;
constexpr uint16_t kRegCpldoCtl2     = 0x0a1u;

constexpr uint16_t kRegSwSettingsEn  = 0x403u;
constexpr uint16_t kRegSwSelect0     = 0x404u;
constexpr uint16_t kRegSwSelect1     = 0x405u;
constexpr uint16_t kRegSwStatus1     = 0x407u;
constexpr uint16_t kRegFuncEnable    = 0x413u;
constexpr uint16_t kRegEqualizer1    = 0x415u;
constexpr uint16_t kRegUsbSsCntl     = 0x419u;
constexpr uint16_t kRegSwEnableCtrl  = 0x433u;
constexpr uint16_t kRegRevId         = 0x439u;

struct State {
    IOLock *lock;
    bool inited;
    bool probed;
    bool present;
    bool commonReady;
    bool usbHostActive;
    bool dpAuxActive;
    bool dpAuxReverse;
    uint8_t curPage;
    bool pageValid;
};

static State gWcd = {};

struct GpioSession {
    MmioRegion pins;
    uint32_t savedCfg[2];
    uint32_t savedOut[2];
    bool active;
};

static inline uint32_t pinRd(const GpioSession &s, uint32_t off) {
    return s.pins.va[off / 4u];
}

static inline void pinWr(const GpioSession &s, uint32_t off, uint32_t val) {
    s.pins.va[off / 4u] = val;
    barrier();
}

static inline void sdaLow(const GpioSession &s) {
    pinWr(s, 0x0004u, 0u);
    pinWr(s, 0x0000u, kTlmmDriveLow);
}

static inline void sdaHigh(const GpioSession &s) {
    pinWr(s, 0x0000u, kTlmmOpenDrainHigh);
}

static inline bool sdaIn(const GpioSession &s) {
    return (pinRd(s, 0x0004u) & 1u) != 0u;
}

static inline void sclLow(const GpioSession &s) {
    pinWr(s, 0x1004u, 0u);
    pinWr(s, 0x1000u, kTlmmDriveLow);
}

static inline bool sclHigh(const GpioSession &s) {
    pinWr(s, 0x1000u, kTlmmOpenDrainHigh);
    for (unsigned i = 0; i < 200u; ++i) {
        if ((pinRd(s, 0x1004u) & 1u) != 0u) return true;
        IODelay(1);
    }
    return false;
}

static bool openSession(GpioSession &s) {
    memset(&s, 0, sizeof(s));
    if (!mapMmio(s.pins, kTlmmGpio44Base, kTlmmSpanBytes)) return false;
    s.savedCfg[0] = pinRd(s, 0x0000u);
    s.savedOut[0] = pinRd(s, 0x0004u);
    s.savedCfg[1] = pinRd(s, 0x1000u);
    s.savedOut[1] = pinRd(s, 0x1004u);
    if (s.savedCfg[0] == UINT32_MAX || s.savedCfg[1] == UINT32_MAX) {
        unmapMmio(s.pins);
        return false;
    }
    s.active = true;
    sdaHigh(s);
    (void)sclHigh(s);
    IODelay(5);
    for (unsigned i = 0; i < 9u && !sdaIn(s); ++i) {
        sclLow(s);
        IODelay(5);
        (void)sclHigh(s);
        IODelay(5);
    }
    return true;
}

static void closeSession(GpioSession &s) {
    if (!s.active) return;
    sdaHigh(s);
    (void)sclHigh(s);
    IODelay(5);
    pinWr(s, 0x0004u, s.savedOut[0] & 2u);
    pinWr(s, 0x1004u, s.savedOut[1] & 2u);
    pinWr(s, 0x0000u, s.savedCfg[0]);
    pinWr(s, 0x1000u, s.savedCfg[1]);
    s.active = false;
    unmapMmio(s.pins);
}

static bool i2cStart(const GpioSession &s) {
    sdaHigh(s);
    if (!sclHigh(s)) return false;
    IODelay(5);
    sdaLow(s);
    IODelay(5);
    sclLow(s);
    IODelay(5);
    return true;
}

static void i2cStop(const GpioSession &s) {
    sdaLow(s);
    IODelay(5);
    (void)sclHigh(s);
    IODelay(5);
    sdaHigh(s);
    IODelay(5);
}

static bool i2cWriteByte(const GpioSession &s, uint8_t byte) {
    for (unsigned bit = 0; bit < 8u; ++bit) {
        if (byte & (0x80u >> bit)) sdaHigh(s);
        else sdaLow(s);
        IODelay(5);
        if (!sclHigh(s)) return false;
        IODelay(5);
        sclLow(s);
        IODelay(2);
    }
    sdaHigh(s);
    IODelay(5);
    if (!sclHigh(s)) return false;
    IODelay(3);
    const bool ack = !sdaIn(s);
    IODelay(2);
    sclLow(s);
    IODelay(5);
    return ack;
}

static bool i2cReadByte(const GpioSession &s, uint8_t &out, bool sendAck) {
    uint8_t val = 0u;
    sdaHigh(s);
    for (unsigned bit = 0; bit < 8u; ++bit) {
        IODelay(5);
        if (!sclHigh(s)) return false;
        IODelay(3);
        val = static_cast<uint8_t>((static_cast<uint32_t>(val) << 1u) | (sdaIn(s) ? 1u : 0u));
        IODelay(2);
        sclLow(s);
        IODelay(2);
    }
    if (sendAck) sdaLow(s);
    else sdaHigh(s);
    IODelay(5);
    if (!sclHigh(s)) return false;
    IODelay(5);
    sclLow(s);
    sdaHigh(s);
    IODelay(5);
    out = val;
    return true;
}

static bool rawWrite(const GpioSession &s, uint8_t reg8, uint8_t val) {
    for (unsigned tries = 0; tries < 2u; ++tries) {
        if (i2cStart(s) &&
            i2cWriteByte(s, static_cast<uint8_t>(kI2cAddr7 << 1)) &&
            i2cWriteByte(s, reg8) &&
            i2cWriteByte(s, val)) {
            i2cStop(s);
            return true;
        }
        i2cStop(s);
        IODelay(10);
    }
    return false;
}

static bool rawRead(const GpioSession &s, uint8_t reg8, uint8_t &out) {
    for (unsigned tries = 0; tries < 2u; ++tries) {
        if (i2cStart(s) &&
            i2cWriteByte(s, static_cast<uint8_t>(kI2cAddr7 << 1)) &&
            i2cWriteByte(s, reg8) &&
            i2cStart(s) &&
            i2cWriteByte(s, static_cast<uint8_t>((kI2cAddr7 << 1) | 1u)) &&
            i2cReadByte(s, out, false)) {
            i2cStop(s);
            return true;
        }
        i2cStop(s);
        IODelay(10);
    }
    return false;
}

static bool selectPage(const GpioSession &s, uint8_t page) {
    if (gWcd.pageValid && gWcd.curPage == page) return true;
    if (!rawWrite(s, 0x00u, page)) {
        gWcd.pageValid = false;
        return false;
    }
    gWcd.curPage = page;
    gWcd.pageValid = true;
    return true;
}

static bool readReg(const GpioSession &s, uint16_t reg, uint8_t &out) {
    if (!selectPage(s, static_cast<uint8_t>(reg >> 8))) return false;
    return rawRead(s, static_cast<uint8_t>(reg & 0xffu), out);
}

static bool writeReg(const GpioSession &s, uint16_t reg, uint8_t val) {
    if (!selectPage(s, static_cast<uint8_t>(reg >> 8))) return false;
    return rawWrite(s, static_cast<uint8_t>(reg & 0xffu), val);
}

static bool updateBits(const GpioSession &s, uint16_t reg, uint8_t mask, uint8_t val) {
    uint8_t cur = 0u;
    if (!readReg(s, reg, cur)) return false;
    const uint8_t next = static_cast<uint8_t>((cur & ~mask) | (val & mask));
    if (next == cur) return true;
    return writeReg(s, reg, next);
}

static void ensureInit() {
    if (!gWcd.inited) {
        gWcd.lock = IOLockAlloc();
        gWcd.inited = (gWcd.lock != nullptr);
    }
}

/* Matches Lenovo factory wcd_usbss_pd_pu_enable + wcd_usbss_standby_control_locked(0)
 * + wcd_usbss_update_reg_init common power-up sequence.
 * Once awake in USB_SS_MODE_USB (0x419[4:0] == 0x05), skip re-writing charge pump / LDO / bias
 * registers so concurrent live USB 2.0 D+/D- traffic behind a dock hub is never glitched. */
static bool ensureCommonLocked(const GpioSession &s) {
    gWcd.pageValid = false;
    uint8_t cntl = 0u;
    if (!readReg(s, kRegUsbSsCntl, cntl)) {
        if (!gWcd.probed) {
            gWcd.probed = true;
            gWcd.present = false;
            printf("TB710FU WCD9395: not responding on GPIO44/45 addr=0x0e\n");
        }
        return false;
    }
    if (gWcd.commonReady && (cntl & 0x17u) == 0x05u) {
        return true;
    }

    /* Chip cold boot or unexpected standby reset: invalidate cached switch states */
    gWcd.commonReady = false;
    gWcd.usbHostActive = false;
    gWcd.dpAuxActive = false;

    uint8_t swEn = 0u, swSel = 0u;
    (void)readReg(s, kRegSwSettingsEn, swEn);
    (void)readReg(s, kRegSwSelect0, swSel);
    if (!gWcd.probed) {
        gWcd.probed = true;
        gWcd.present = true;
        printf("TB710FU WCD9395: probed addr=0x0e cntl=0x%02x en=0x%02x sel0=0x%02x\n",
               cntl, swEn, swSel);
    }

    /* wcd_usbss_probe + wcd_usbss_switch_update_defaults (essential on cold UEFI->macOS boot!) */
    (void)updateBits(s, kRegSwBiasCtl,   0x77u, 0x77u);
    (void)updateBits(s, kRegRcoMisc1,    0x0eu, 0x08u);
    (void)updateBits(s, kRegDpDnMisc2,   0x0eu, 0x08u);
    (void)updateBits(s, kRegDispAuxpCtl, 0x07u, 0x01u);
    (void)updateBits(s, kRegDispAuxpThr, 0xe0u, 0xe0u);
    (void)updateBits(s, kRegDispAuxmThr, 0xe0u, 0xe0u);
    (void)updateBits(s, kRegMg1En,       0x0cu, 0x0cu);
    (void)updateBits(s, kRegMg2En,       0x0cu, 0x0cu);
    uint8_t revId = 0u;
    if (readReg(s, kRegRevId, revId) && revId == 0x01u) {
        (void)updateBits(s, kRegMg1En,   0x02u, 0x00u);
        (void)updateBits(s, kRegMg2En,   0x02u, 0x00u);
        (void)updateBits(s, kRegPmpOut1, 0x40u, 0x00u);
    }

    /* wcd_usbss_pd_pu_enable + master switch matrix enable (0x433) */
    (void)updateBits(s, kRegPmpOut1,     0x20u, 0x00u);
    (void)updateBits(s, kRegPmpMisc1,    0x20u, 0x00u);
    (void)updateBits(s, kRegRcoMisc2,    0x01u, 0x01u);
    (void)updateBits(s, kRegDpEn,        0x01u, 0x01u);
    (void)updateBits(s, kRegMg1Bias,     0x09u, 0x09u);
    (void)updateBits(s, kRegMg2Bias,     0x09u, 0x09u);
    (void)updateBits(s, kRegSwEnableCtrl,0x01u, 0x01u);
    (void)writeReg(s, kRegPmpEn,          0x00u);
    (void)writeReg(s, kRegAudRightSwSlow, 0x00u);
    (void)writeReg(s, kRegAudLeftSwSlow,  0x00u);
    (void)updateBits(s, kRegSwSettingsEn, 0x87u, 0x80u);

    /* Exit standby if STANDBY_STATE (bit 4) was asserted, and select USB_SS_MODE_USB (5) */
    if ((cntl & 0x10u) != 0u) {
        (void)updateBits(s, kRegUsbSsCntl, 0x10u, 0x00u);
        IOSleep(10);
    }
    (void)updateBits(s, kRegUsbSsCntl, 0x17u, 0x05u);

    /* wcd_usbss_update_reg_init: manual switch source + 2x dynamic boost + CPLDO, EQ1 bit 7 = 0 */
    (void)updateBits(s, kRegFuncEnable, 0x03u, 0x01u);
    (void)updateBits(s, kRegDpDnMisc1,  0x09u, 0x09u);
    (void)updateBits(s, kRegMg1Misc,    0x24u, 0x24u);
    (void)updateBits(s, kRegMg2Misc,    0x24u, 0x24u);
    (void)updateBits(s, kRegCpldoCtl2,  0xffu, 0xffu);
    (void)updateBits(s, kRegEqualizer1, 0x80u, 0x00u);
    gWcd.commonReady = true;
    return true;
}

/* Enable USB 2.0 D+/D- matrix switches (DPR->DP, DNL->DN) + High-Speed Equalizer (0x415 bit 7),
 * preserving any concurrently active DisplayPort AUX SBU1/SBU2 bits (0x403[6:5], 0x404[7:6]). */
static bool setUsbHost(bool enable) {
    ensureInit();
    if (!gWcd.lock) return false;
    IOLockLock(gWcd.lock);
    if (gWcd.commonReady && gWcd.usbHostActive == enable) {
        IOLockUnlock(gWcd.lock);
        return true;
    }
    GpioSession s = {};
    bool ok = false;
    if (openSession(s) && ensureCommonLocked(s)) {
        if (enable) {
            (void)updateBits(s, kRegSwSelect1, 0x01u, 0x00u);
            /* Preserve DP_AUX bits [7:6], clear audio [1:0], route DNL->DN (1<<4) | DPR->DP (1<<2) = 0x14 */
            (void)updateBits(s, kRegSwSelect0, 0x3fu, 0x14u);
            /* Enable DNL (0x10) | DPR (0x08), clear audio [2:0], preserve DEVICE_ENABLE [7] & DP_AUX [6:5];
             * enable WCD9395 480 Mbps High-Speed Equalizer (0x415 bit 7 = 0x80) in Host mode matching
             * factory dwc3_otg_start_host -> wcd_usbss_dpdm_switch_update(true, true) in wcd_usbss_i2c.ko! */
            ok = updateBits(s, kRegSwSettingsEn, 0x1fu, 0x18u) &&
                 updateBits(s, kRegEqualizer1, 0x80u, 0x80u);
        } else {
            /* Keep DPR/DNL closed for peripheral CDC mode (matching factory standby_enable=0 behavior) */
            ok = updateBits(s, kRegSwSettingsEn, 0x18u, 0x18u) &&
                 updateBits(s, kRegEqualizer1, 0x80u, 0x00u);
        }
        if (ok) {
            gWcd.usbHostActive = enable;
        }
        uint8_t enRb = 0u, selRb = 0u, eqRb = 0u;
        (void)readReg(s, kRegSwSettingsEn, enRb);
        (void)readReg(s, kRegSwSelect0, selRb);
        (void)readReg(s, kRegEqualizer1, eqRb);
        printf("TB710FU WCD9395: USB host=%u ok=%u en=0x%02x sel0=0x%02x eq=0x%02x\n",
               enable ? 1u : 0u, ok ? 1u : 0u, enRb, selRb, eqRb);
    }
    closeSession(s);
    IOLockUnlock(gWcd.lock);
    return ok;
}

/* Enable or disable DisplayPort AUX SBU1/SBU2 switches (MG1/MG2) while preserving USB D+/D-.
 * reverse == false (CC1 normal): 0x404[7:6] = 0x40 (AUXP->MG1, AUXM->MG2)
 * reverse == true  (CC2 flip):   0x404[7:6] = 0x80 (AUXP->MG2, AUXM->MG1) */
static bool setDpAux(bool enable, bool reverse) {
    ensureInit();
    if (!gWcd.lock) return false;
    IOLockLock(gWcd.lock);
    if (gWcd.commonReady && gWcd.dpAuxActive == enable && (!enable || gWcd.dpAuxReverse == reverse)) {
        IOLockUnlock(gWcd.lock);
        return true;
    }
    GpioSession s = {};
    bool ok = false;
    if (openSession(s) && ensureCommonLocked(s)) {
        if (enable) {
            (void)updateBits(s, kRegDispAuxpCtl, 0x07u, 0x01u);
            (void)updateBits(s, kRegDispAuxpThr, 0xe0u, 0xe0u);
            (void)updateBits(s, kRegDispAuxmThr, 0xe0u, 0xe0u);
            /* Break-before-make ONLY on DP AUX bits [6:5], matching wcd_usbss_display_port_switch_update */
            (void)updateBits(s, kRegSwSettingsEn, 0x60u, 0x00u);
            (void)updateBits(s, kRegSwSelect0, 0xc0u, reverse ? 0x80u : 0x40u);
            ok = updateBits(s, kRegSwSettingsEn, 0x60u, 0x60u);
            IODelay(50);
            if (ok) {
                gWcd.dpAuxActive = true;
                gWcd.dpAuxReverse = reverse;
            }
            uint8_t st = 0u, enRb = 0u, selRb = 0u;
            (void)readReg(s, kRegSwStatus1, st);
            (void)readReg(s, kRegSwSettingsEn, enRb);
            (void)readReg(s, kRegSwSelect0, selRb);
            printf("TB710FU WCD9395: DP AUX on rev=%u en=0x%02x sel0=0x%02x mg_status=0x%02x\n",
                   reverse ? 1u : 0u, enRb, selRb, static_cast<uint8_t>(st & 0xccu));
        } else {
            (void)updateBits(s, kRegSwSelect0, 0xc0u, 0x00u);
            ok = updateBits(s, kRegSwSettingsEn, 0x60u, 0x00u);
            if (ok) {
                gWcd.dpAuxActive = false;
                gWcd.dpAuxReverse = false;
            }
            printf("TB710FU WCD9395: DP AUX off ok=%u\n", ok ? 1u : 0u);
        }
    }
    closeSession(s);
    IOLockUnlock(gWcd.lock);
    return ok;
}

} // namespace WcdUsbss
