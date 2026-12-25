/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * TB710FU (SM8650) DPU 10.0 INTF_0 -> mdss_dp0 mirror scanout pipeline.
 *
 * Uses strictly non-overlapping DPU 10.0 blocks verified against dpu_10_0_sm8650.h,
 * dpu_hw_ctl.c, dpu_hw_intf.c, dpu_hw_sspp.c, and live GopDisplay probe logs:
 *   Internal 3200x2000 dual-DSI panel:
 *     CTL_0 (0x15000), SSPP_VIG0..3 (0x4000..0xa000), LM_0..3 (0x44000..0x47000),
 *     PINGPONG_0..3 (0x69000..0x6c000), MERGE_3D_0..1 (0x4e000..0x4f000),
 *     DSC_0..3 (0x80000..0x81000), INTF_1/2 (0x35000/0x36000).
 *   External DisplayPort (mdss_dp0):
 *     CTL_4 (0x19000), SSPP_DMA2 (0x28000), LM_4 (0x48000),
 *     PINGPONG_4 (0x6d000, INTF_MUX = 4), MERGE_3D_2 (0x50000, disabled),
 *     INTF_0 (0x34000).
 */
#pragma once

#include <kern/clock.h>
#include <pexpert/pexpert.h>

namespace DpScanout {

constexpr uint64_t kDpuBase  = 0x0ae01000ULL;
constexpr uint32_t kDpuBytes = 0x8f000u;

/* Non-overlapping SM8650 DPU 10.0 block offsets (from dpu_10_0_sm8650.h) */
constexpr uint32_t kSsppVig0  = 0x04000u;
constexpr uint32_t kSsppDma0  = 0x24000u;
constexpr uint32_t kSsppDma2  = 0x28000u;
constexpr uint32_t kCtl0      = 0x15000u;
constexpr uint32_t kCtl4      = 0x19000u;
constexpr uint32_t kIntf0     = 0x34000u;
constexpr uint32_t kLm0       = 0x44000u;
constexpr uint32_t kLm4       = 0x48000u;
constexpr uint32_t kMerge3d2  = 0x50000u;

/* SSPP registers (dpu_hw_sspp.c) */
constexpr uint32_t kSsppSrcSize      = 0x000u;
constexpr uint32_t kSsppSrcXy        = 0x008u;
constexpr uint32_t kSsppOutSize      = 0x00cu;
constexpr uint32_t kSsppOutXy        = 0x010u;
constexpr uint32_t kSsppSrc0Addr     = 0x014u;
constexpr uint32_t kSsppSrcYstride0  = 0x024u;
constexpr uint32_t kSsppSrcFormat    = 0x030u;
constexpr uint32_t kSsppUnpackPat    = 0x034u;
constexpr uint32_t kSsppSrcOpMode    = 0x038u;
constexpr uint32_t kSsppUbwcStatic   = 0x044u;
constexpr uint32_t kSsppFetchConfig  = 0x048u;
constexpr uint32_t kSsppDangerLut    = 0x060u;
constexpr uint32_t kSsppSafeLut      = 0x064u;
constexpr uint32_t kSsppQosCtrl      = 0x06cu;
constexpr uint32_t kSsppCreqLut0     = 0x074u;
constexpr uint32_t kSsppCreqLut1     = 0x078u;
constexpr uint32_t kSsppPeC0Lr       = 0x100u;
constexpr uint32_t kSsppPeC0Tb       = 0x104u;
constexpr uint32_t kSsppPeC0ReqPx    = 0x108u;
constexpr uint32_t kSsppPeC1C2Lr     = 0x110u;
constexpr uint32_t kSsppPeC1C2Tb     = 0x114u;
constexpr uint32_t kSsppPeC1C2ReqPx  = 0x118u;
constexpr uint32_t kSsppPeC3Lr       = 0x120u;
constexpr uint32_t kSsppPeC3Tb       = 0x124u;
constexpr uint32_t kSsppPeC3ReqPx    = 0x128u;
constexpr uint32_t kSsppTrafficShape = 0x130u;
constexpr uint32_t kSsppCdpCntl      = 0x134u;
constexpr uint32_t kSsppUbwcErrSt    = 0x138u;
constexpr uint32_t kSsppMultirectOp  = 0x170u;

/* Layer Mixer registers (LM_4) */
constexpr uint32_t kLmOpMode         = 0x000u;
constexpr uint32_t kLmOutSize        = 0x004u;
constexpr uint32_t kLmBorderColor0   = 0x008u;
constexpr uint32_t kLmBorderColor1   = 0x010u;
constexpr uint32_t kLmBlend0Op       = 0x020u;
constexpr uint32_t kLmBlend0ConstAlp = 0x024u;

/* CTL_4 registers (dpu_hw_ctl.c DPU 10.0 ACTIVE_CFG layout: LM_4 index = 4) */
constexpr uint32_t kCtlLayerLm4      = 0x010u; /* CTL_LAYER(LM_4) = 4 * 4 */
constexpr uint32_t kCtlTop           = 0x014u; /* CTL_TOP = 0x014 (group id 0xf << 28) */
constexpr uint32_t kCtlFlush         = 0x018u; /* CTL_FLUSH */
constexpr uint32_t kCtlStart         = 0x01cu; /* CTL_START */
constexpr uint32_t kCtlSwReset       = 0x030u; /* CTL_SW_RESET */
constexpr uint32_t kCtlLayerExtLm4   = 0x050u; /* CTL_LAYER_EXT(LM_4)  = 0x40 + 4*4 */
constexpr uint32_t kCtlLayerExt2Lm4  = 0x080u; /* CTL_LAYER_EXT2(LM_4) = 0x70 + 4*4 (DMA2 stage) */
constexpr uint32_t kCtlLayerExt3Lm4  = 0x0b0u; /* CTL_LAYER_EXT3(LM_4) = 0xa0 + 4*4 */
constexpr uint32_t kCtlLayerExt4Lm4  = 0x0c8u; /* CTL_LAYER_EXT4(LM_4) = 0xb8 + 4*4 */
constexpr uint32_t kCtlMerge3dActive = 0x0e4u;
constexpr uint32_t kCtlDscActive     = 0x0e8u;
constexpr uint32_t kCtlIntfActive    = 0x0f4u;
constexpr uint32_t kCtlFetchPipeAct  = 0x0fcu; /* CTL_FETCH_PIPE_ACTIVE = 0x0fc (DMA2 = bit 2) */
constexpr uint32_t kCtlMerge3dFlush  = 0x100u;
constexpr uint32_t kCtlDscFlush      = 0x104u;
constexpr uint32_t kCtlIntfFlush     = 0x110u;
constexpr uint32_t kCtlPeriphFlush   = 0x128u;
constexpr uint32_t kCtlIntfMaster    = 0x134u;

/* CTL_4 flush mask bits (dpu_hw_ctl.c): DMA2=BIT(24), LM_4=BIT(10), CTL=BIT(17), PERIPH=BIT(30), INTF=BIT(31) */
constexpr uint32_t kFlushDma2        = (1u << 24);
constexpr uint32_t kFlushLm4         = (1u << 10);
constexpr uint32_t kFlushCtl         = (1u << 17);
constexpr uint32_t kFlushPeriph      = (1u << 30);
constexpr uint32_t kFlushIntf        = (1u << 31);
constexpr uint32_t kFlushAllDp       = kFlushDma2 | kFlushLm4 | kFlushCtl | kFlushPeriph | kFlushIntf;

/* INTF_0 registers (dpu_hw_intf.c DPU 10.0) */
constexpr uint32_t kIntfTimingEn     = 0x000u;
constexpr uint32_t kIntfConfig       = 0x004u;
constexpr uint32_t kIntfHsyncCtl     = 0x008u;
constexpr uint32_t kIntfVsyncPerF0   = 0x00cu;
constexpr uint32_t kIntfVsyncPerF1   = 0x010u;
constexpr uint32_t kIntfVsyncPwF0    = 0x014u;
constexpr uint32_t kIntfVsyncPwF1    = 0x018u;
constexpr uint32_t kIntfDispVStartF0 = 0x01cu;
constexpr uint32_t kIntfDispVStartF1 = 0x020u;
constexpr uint32_t kIntfDispVEndF0   = 0x024u;
constexpr uint32_t kIntfDispVEndF1   = 0x028u;
constexpr uint32_t kIntfActVStartF0  = 0x02cu;
constexpr uint32_t kIntfActVStartF1  = 0x030u;
constexpr uint32_t kIntfActVEndF0    = 0x034u;
constexpr uint32_t kIntfActVEndF1    = 0x038u;
constexpr uint32_t kIntfDispHctl     = 0x03cu;
constexpr uint32_t kIntfActHctl      = 0x040u;
constexpr uint32_t kIntfBorderColor  = 0x044u;
constexpr uint32_t kIntfUnderflowClr = 0x048u;
constexpr uint32_t kIntfHsyncSkew    = 0x04cu;
constexpr uint32_t kIntfPolarityCtl  = 0x050u;
constexpr uint32_t kIntfProgFetchSt  = 0x058u;
constexpr uint32_t kIntfConfig2      = 0x060u;
constexpr uint32_t kIntfDispDataHctl = 0x064u;
constexpr uint32_t kIntfActDataHctl  = 0x068u;
constexpr uint32_t kIntfPanelFormat  = 0x090u;
constexpr uint32_t kIntfFrameLineEn  = 0x0a8u;
constexpr uint32_t kIntfFrameCount   = 0x0acu;
constexpr uint32_t kIntfMux          = 0x25cu; /* INTF_MUX = 0x25C (4 = PINGPONG_4) */

struct State {
    MmioRegion dpu;
    bool mapped;
    bool active;
    uint32_t fbW;
    uint32_t fbH;
    uint32_t fbStride;
    uint64_t fbPhys;
    uint32_t liveIova;
    uint32_t outW;
    uint32_t outH;
    uint32_t srcFmt;
    uint32_t unpackPat;
};

static State gScanout = {};

static inline uint32_t rd(uint32_t off) { return gScanout.dpu.va[off / 4u]; }
static inline void wr(uint32_t off, uint32_t v) { gScanout.dpu.va[off / 4u] = v; barrier(); }

/* Validated against Tb710fuDpuTables.inc: mdss_mdp SMMU maps compositor slots
 * [0x10000000, 0x18000000) and splash reservation [0xd5100000, 0xd7c00000). */
static inline bool validCompositorIova(uint32_t iova) {
    return (iova >= 0x10000000u && iova < 0x18000000u);
}

static inline bool validMdpIova(uint32_t iova) {
    return validCompositorIova(iova) ||
           (iova >= 0xd5100000u && iova < 0xd7c00000u);
}

static inline bool gopProbeSettled() {
    clock_sec_t sec = 0;
    clock_usec_t usec = 0;
    clock_get_system_microtime(&sec, &usec);
    return sec >= 20u;
}

static uint32_t currentInternalSurface(uint32_t *outStride, uint32_t *outFmt, uint32_t *outUnpack) {
    uint32_t addr = rd(kSsppVig0 + kSsppSrc0Addr);
    uint32_t pipe = kSsppVig0;
    if (!validMdpIova(addr)) {
        addr = rd(kSsppDma0 + kSsppSrc0Addr);
        pipe = kSsppDma0;
    }
    if (!validMdpIova(addr)) return 0u;
    /* Do not program splash IOVA into DMA2 during early boot before GopDisplay finishes probing SSPPs */
    if (!validCompositorIova(addr) && !gopProbeSettled()) return 0u;
    /* Only mirror linear scanout pipes on DMA2 (OP_MODE bit 0 = BWC_DEC_EN must be 0) */
    if ((rd(pipe + kSsppSrcOpMode) & 1u) != 0u) return 0u;
    if (outStride) *outStride = rd(pipe + kSsppSrcYstride0) & 0xffffu;
    if (outFmt) *outFmt = rd(pipe + kSsppSrcFormat);
    if (outUnpack) *outUnpack = rd(pipe + kSsppUnpackPat);
    return addr;
}

static void syncLiveSurface() {
    if (!gScanout.mapped || !gScanout.active) return;
    uint32_t stride = 0u, fmt = 0u, unpack = 0u;
    const uint32_t iova = currentInternalSurface(&stride, &fmt, &unpack);
    if (!validMdpIova(iova) || iova == gScanout.liveIova) return;
    if (stride >= gScanout.fbW * 4u && stride != gScanout.fbStride) {
        wr(kSsppDma2 + kSsppSrcYstride0, stride & 0xffffu);
        gScanout.fbStride = stride;
    }
    if (fmt != 0u && fmt != gScanout.srcFmt) {
        wr(kSsppDma2 + kSsppSrcFormat, fmt);
        gScanout.srcFmt = fmt;
    }
    if (unpack != 0u && unpack != gScanout.unpackPat) {
        wr(kSsppDma2 + kSsppUnpackPat, unpack);
        gScanout.unpackPat = unpack;
    }
    wr(kSsppDma2 + kSsppSrc0Addr, iova);
    wr(kCtl4 + kCtlFlush, kFlushDma2); /* Flush SSPP_DMA2 on next INTF_0 VSYNC */
    gScanout.liveIova = iova;
}

static bool ensureMapped() {
    if (gScanout.mapped) return true;
    if (!mapMmio(gScanout.dpu, kDpuBase, kDpuBytes)) return false;
    gScanout.mapped = true;
    return true;
}

static uint32_t frameCount() {
    if (!gScanout.mapped || !gScanout.active) return 0u;
    return rd(kIntf0 + kIntfFrameCount);
}

static void stop() {
    if (!gScanout.mapped || !gScanout.active) return;

    /* Disable INTF_0 timing engine first so DP0 stops receiving active pixels */
    wr(kIntf0 + kIntfTimingEn, 0u);
    /* Detach DMA2 from LM_4 and clear CTL_4 active masks */
    wr(kCtl4 + kCtlLayerLm4, 0u);
    wr(kCtl4 + kCtlLayerExtLm4, 0u);
    wr(kCtl4 + kCtlLayerExt2Lm4, 0u);
    wr(kCtl4 + kCtlLayerExt3Lm4, 0u);
    wr(kCtl4 + kCtlLayerExt4Lm4, 0u);
    wr(kCtl4 + kCtlFetchPipeAct, 0u);
    wr(kCtl4 + kCtlIntfActive, 0u);
    wr(kCtl4 + kCtlIntfMaster, 0u);
    wr(kCtl4 + kCtlIntfFlush, 1u << 0);
    wr(kCtl4 + kCtlPeriphFlush, 1u << 0);
    wr(kCtl4 + kCtlFlush, kFlushAllDp);
    wr(kSsppDma2 + kSsppSrc0Addr, 0u);
    IODelay(2000);
    gScanout.active = false;
    gScanout.liveIova = 0u;
}

static bool start(uint32_t hActive, uint32_t hBlank, uint32_t hFront, uint32_t hSync,
                  uint32_t vActive, uint32_t vBlank, uint32_t vFront, uint32_t vSync,
                  bool hSyncNeg, bool vSyncNeg) {
    /* SM8650 single Layer Mixer LM_4 max_mixer_width = 2560 */
    if (hActive < 640u || hActive > 2560u || vActive < 480u) return false;
    if (!ensureMapped()) return false;

    PE_Video video = {};
    if (PE_current_console(&video) != 0 || !video.v_baseAddr || !video.v_rowBytes ||
        !video.v_width || !video.v_height) {
        return false;
    }

    const uint32_t fbW = (uint32_t)video.v_width;
    const uint32_t fbH = (uint32_t)video.v_height;
    uint32_t fbStride = (uint32_t)video.v_rowBytes;
    const uint64_t fbPhys = (uint64_t)video.v_baseAddr;

    /* Inherit live compositor IOVA, stride, pixel format & unpack pattern */
    uint32_t liveStride = 0u, srcFmt = 0u, unpackPat = 0u;
    uint32_t startIova = currentInternalSurface(&liveStride, &srcFmt, &unpackPat);
    if (!validMdpIova(startIova)) {
        if (!gopProbeSettled()) {
            /* Wait until GopDisplay has probed internal VIG0..3 pipes */
            return false;
        }
        startIova = (uint32_t)(fbPhys & 0xffffffffULL);
        if (!validMdpIova(startIova)) return false;
        srcFmt = rd(kSsppVig0 + kSsppSrcFormat);
        unpackPat = rd(kSsppVig0 + kSsppUnpackPat);
    } else if (liveStride >= fbW * 4u) {
        fbStride = liveStride;
    }
    if (srcFmt == 0u) {
        srcFmt = 0x000237ffu;   /* BGRA8888 linear */
        unpackPat = 0x03020100u;
    }
    /* Clear ROT90 / UBWC frame format bits if any; DMA2 scans linear BGRA8888 */
    srcFmt &= ~((3u << 30) | (1u << 11));

    /* Stop any previous INTF_0 timing before reprogramming */
    wr(kIntf0 + kIntfTimingEn, 0u);
    IODelay(1000);

    /* Center-crop or center-letterbox on 1:1 square pixels (even-aligned) */
    const uint32_t copyW = ((fbW < hActive) ? fbW : hActive) & ~1u;
    const uint32_t copyH = ((fbH < vActive) ? fbH : vActive) & ~1u;
    const uint32_t srcX = ((fbW > copyW) ? ((fbW - copyW) / 2u) : 0u) & ~1u;
    const uint32_t srcY = ((fbH > copyH) ? ((fbH - copyH) / 2u) : 0u) & ~1u;
    const uint32_t outX = ((hActive > copyW) ? ((hActive - copyW) / 2u) : 0u) & ~1u;
    const uint32_t outY = ((vActive > copyH) ? ((vActive - copyH) / 2u) : 0u) & ~1u;
    const uint32_t rectSize = (copyH << 16) | copyW;

    /* 1. Program SSPP_DMA2 (dpu_hw_sspp.c: linear SOLO rect + PE_OVERRIDE + VIG0 QoS/CDP) */
    uint32_t fetchCfg = rd(kSsppVig0 + kSsppFetchConfig);
    if (fetchCfg == 0u || fetchCfg == UINT32_MAX) fetchCfg = 0x00000087u;
    wr(kSsppDma2 + kSsppMultirectOp, 0u);
    wr(kSsppDma2 + kSsppFetchConfig, fetchCfg);
    wr(kSsppDma2 + kSsppUbwcStatic, 0u);
    wr(kSsppDma2 + kSsppDangerLut, rd(kSsppVig0 + kSsppDangerLut));
    wr(kSsppDma2 + kSsppSafeLut, rd(kSsppVig0 + kSsppSafeLut));
    wr(kSsppDma2 + kSsppCreqLut0, rd(kSsppVig0 + kSsppCreqLut0));
    wr(kSsppDma2 + kSsppCreqLut1, rd(kSsppVig0 + kSsppCreqLut1));
    wr(kSsppDma2 + kSsppQosCtrl, rd(kSsppVig0 + kSsppQosCtrl));
    wr(kSsppDma2 + kSsppCdpCntl, rd(kSsppVig0 + kSsppCdpCntl));
    wr(kSsppDma2 + kSsppTrafficShape, 0u);

    wr(kSsppDma2 + kSsppSrcSize, rectSize);
    wr(kSsppDma2 + kSsppSrcXy, (srcY << 16) | srcX);
    wr(kSsppDma2 + kSsppOutSize, rectSize);
    wr(kSsppDma2 + kSsppOutXy, (outY << 16) | outX);
    wr(kSsppDma2 + kSsppSrc0Addr, startIova);
    wr(kSsppDma2 + kSsppSrcYstride0, fbStride & 0xffffu);
    wr(kSsppDma2 + kSsppPeC0Lr, 0u);
    wr(kSsppDma2 + kSsppPeC0Tb, 0u);
    wr(kSsppDma2 + kSsppPeC0ReqPx, rectSize);
    wr(kSsppDma2 + kSsppPeC1C2Lr, 0u);
    wr(kSsppDma2 + kSsppPeC1C2Tb, 0u);
    wr(kSsppDma2 + kSsppPeC1C2ReqPx, rectSize);
    wr(kSsppDma2 + kSsppPeC3Lr, 0u);
    wr(kSsppDma2 + kSsppPeC3Tb, 0u);
    wr(kSsppDma2 + kSsppPeC3ReqPx, rectSize);
    wr(kSsppDma2 + kSsppSrcFormat, srcFmt);
    wr(kSsppDma2 + kSsppUnpackPat, unpackPat);
    wr(kSsppDma2 + kSsppSrcOpMode, 1u << 31); /* MDSS_MDP_OP_PE_OVERRIDE, BWC_EN = 0 */
    wr(kSsppDma2 + kSsppUbwcErrSt, 1u << 31);

    /* 2. Program LM_4 (0x48000) & ensure MERGE_3D_2 (0x50000) is disabled */
    wr(kMerge3d2 + 0x000u, 0u);
    wr(kMerge3d2 + 0x004u, 0u);

    uint32_t blendOp = rd(kLm0 + kLmBlend0Op);
    uint32_t blendAlp = rd(kLm0 + kLmBlend0ConstAlp);
    if (blendOp == 0u || blendOp == UINT32_MAX) {
        blendOp = 0x00000100u; /* opaque FG const alpha */
        blendAlp = 0x00ff00ffu;
    }
    wr(kLm4 + kLmOpMode, 0u);
    wr(kLm4 + kLmOutSize, (vActive << 16) | hActive);
    wr(kLm4 + kLmBorderColor0, 0u);
    wr(kLm4 + kLmBorderColor1, 0u);
    wr(kLm4 + kLmBlend0Op, blendOp);
    wr(kLm4 + kLmBlend0ConstAlp, blendAlp);

    /* 3. Program INTF_0 (0x34000) DP timing engine (dpu_hw_intf.c dp_intf=true formulas) */
    const uint32_t hTotal = hActive + hBlank;
    const uint32_t vTotal = vActive + vBlank;
    const uint32_t hBack = (hBlank > hFront + hSync) ? (hBlank - hFront - hSync) : 16u;
    const uint32_t vBack = (vBlank > vFront + vSync) ? (vBlank - vFront - vSync) : 4u;

    const uint32_t dispVStart = ((vSync + vBack) * hTotal) + hSync + hBack;
    const uint32_t dispVEnd = ((vTotal - vFront) * hTotal) - hFront - 1u;
    const uint32_t actHStart = hSync + hBack;
    const uint32_t actHEnd = actHStart + hActive - 1u;
    const uint32_t actVStart = dispVStart;
    const uint32_t actVEnd = actVStart + (vActive * hTotal) - 1u;
    const uint32_t activeHctl = (actHEnd << 16) | actHStart;
    const uint32_t displayHctl = activeHctl;

    /* Connect PINGPONG_4 (4) -> INTF_0 at exact DPU 10.0 offset 0x25C */
    wr(kIntf0 + kIntfMux, 4u);
    wr(kIntf0 + kIntfHsyncCtl, (hTotal << 16) | hSync);
    wr(kIntf0 + kIntfVsyncPerF0, vTotal * hTotal);
    wr(kIntf0 + kIntfVsyncPwF0, vSync * hTotal);
    wr(kIntf0 + kIntfVsyncPerF1, 0u);
    wr(kIntf0 + kIntfVsyncPwF1, 0u);
    wr(kIntf0 + kIntfDispVStartF0, dispVStart);
    wr(kIntf0 + kIntfDispVEndF0, dispVEnd);
    wr(kIntf0 + kIntfDispVStartF1, 0u);
    wr(kIntf0 + kIntfDispVEndF1, 0u);
    wr(kIntf0 + kIntfActVStartF0, actVStart);
    wr(kIntf0 + kIntfActVEndF0, actVEnd);
    wr(kIntf0 + kIntfActVStartF1, 0u);
    wr(kIntf0 + kIntfActVEndF1, 0u);
    wr(kIntf0 + kIntfDispHctl, displayHctl);
    wr(kIntf0 + kIntfActHctl, activeHctl);
    wr(kIntf0 + kIntfBorderColor, 0u);
    wr(kIntf0 + kIntfUnderflowClr, 0xffu);
    wr(kIntf0 + kIntfHsyncSkew, 0u);
    /* For INTF_DP in dpu_hw_intf.c, timing polarity goes to DP MSA; INTF_POLARITY_CTL = 0 */
    (void)hSyncNeg;
    (void)vSyncNeg;
    wr(kIntf0 + kIntfPolarityCtl, 0u);
    wr(kIntf0 + kIntfProgFetchSt, 0u);
    wr(kIntf0 + kIntfPanelFormat, 0x213fu); /* RGB888 8bpc */
    wr(kIntf0 + kIntfFrameLineEn, 0x03u);
    /* INTF_CONFIG2: DATA_HCTL_EN (BIT(4)), wide_bus_en = 0 (1 pixel/clk matching MMSS_DP_INTF_CONFIG=0) */
    wr(kIntf0 + kIntfConfig2, 1u << 4);
    wr(kIntf0 + kIntfDispDataHctl, displayHctl);
    wr(kIntf0 + kIntfActDataHctl, 0u);
    /* INTF_CONFIG: ACTIVE_H_EN (BIT(29)) | ACTIVE_V_EN (BIT(30)) */
    wr(kIntf0 + kIntfConfig, (1u << 29) | (1u << 30));

    /* 4. Bind SSPP_DMA2 -> LM_4 (CTL_LAYER_EXT2 = 1) + INTF_0 on CTL_4 (0x19000), flush & start */
    wr(kCtl4 + kCtlTop, 0xf0000000u);        /* CTL_DEFAULT_GROUP_ID << 28 */
    wr(kCtl4 + kCtlLayerLm4, 1u << 24);      /* CTL_MIXER_BORDER_OUT */
    wr(kCtl4 + kCtlLayerExtLm4, 0u);
    wr(kCtl4 + kCtlLayerExt2Lm4, 1u << 0);   /* SSPP_DMA2 at blend stage 0 (mix_ext = 1) */
    wr(kCtl4 + kCtlLayerExt3Lm4, 0u);
    wr(kCtl4 + kCtlLayerExt4Lm4, 0u);
    wr(kCtl4 + kCtlMerge3dActive, 0u);
    wr(kCtl4 + kCtlDscActive, 0u);
    wr(kCtl4 + kCtlIntfActive, 1u << 0);     /* INTF_0 */
    wr(kCtl4 + kCtlIntfMaster, 1u << 0);     /* INTF_0 master */
    wr(kCtl4 + kCtlFetchPipeAct, 1u << 2);   /* fetch_tbl[SSPP_DMA2] = 2 */
    wr(kCtl4 + kCtlMerge3dFlush, 0u);
    wr(kCtl4 + kCtlDscFlush, 0u);
    wr(kCtl4 + kCtlIntfFlush, 1u << 0);
    wr(kCtl4 + kCtlPeriphFlush, 1u << 0);
    wr(kCtl4 + kCtlFlush, kFlushAllDp);
    wr(kCtl4 + kCtlStart, 1u);

    /* 5. Enable INTF_0 timing engine */
    wr(kIntf0 + kIntfTimingEn, 1u);
    wr(kCtl4 + kCtlIntfFlush, 1u << 0);
    wr(kCtl4 + kCtlFlush, kFlushAllDp);
    wr(kCtl4 + kCtlStart, 1u);

    gScanout.active = true;
    gScanout.fbW = fbW;
    gScanout.fbH = fbH;
    gScanout.fbStride = fbStride;
    gScanout.fbPhys = fbPhys;
    gScanout.liveIova = startIova;
    gScanout.outW = hActive;
    gScanout.outH = vActive;
    gScanout.srcFmt = srcFmt;
    gScanout.unpackPat = unpackPat;

    printf("TB710FU DP Scanout: CTL_4/LM_4/PP_4/INTF_0 active %ux%u <- fb %ux%u (iova=0x%08x stride=%u fmt=0x%08x)\n",
           hActive, vActive, fbW, fbH, startIova, fbStride, srcFmt);
    return true;
}

} // namespace DpScanout
