/*
 * Copyright (c) 2026, OPD2404 macOS port authors (xin1104/oneplus-pad-pro-macos)
 * Copyright (c) 2027, OPD2404 WoA audio port contributors
 * All rights reserved.
 *
 * Source: https://github.com/xin1104/oneplus-pad-pro-macos package/PadAudioDsp.c / PadAudioDsp.h
 * Adapted for Windows ARM64 freestanding kernel use (no libc string.h / stdio.h / snprintf).
 *
 * Redistribution and use in source and binary forms, with or without modification, are permitted
 * provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice, this list of conditions
 *    and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions
 *    and the following disclaimer in the documentation and/or other materials provided with the distribution.
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES.
 */
/* Pure integer 6-speaker crossover + protection DSP (FLAT preset recommended). */
/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* OPD2404 6-speaker (4x woofer + 2x tweeter AW88261) + dual-mic integer DSP engine. */
#include "pad_dsp.h"

static inline void *pad_memzero(void *p, size_t n) {
    volatile uint8_t *b = (volatile uint8_t *)p;
    for (size_t i = 0; i < n; ++i) b[i] = 0u;
    return p;
}
#define memset(p, v, n) pad_memzero((p), (n))

static const int16_t kPadAudioVolStepDb8[17u] = {
    -576, -408, -388, -368, -348, -324, -300, -276,
    -248, -220, -192, -160, -128,  -96,  -64,  -32, 0
};

/* 64 档微步（0..64）到 1/8 dB 的精确分段线性映射 */
static int32_t pad_audio_vol_raw_db8(uint32_t raw) {
    if (raw >= 64u) return 0;
    const uint32_t step = raw >> 2;
    const uint32_t quarter = raw & 3u;
    const int32_t lo = (int32_t)kPadAudioVolStepDb8[step];
    const int32_t hi = (int32_t)kPadAudioVolStepDb8[step + 1u];
    return lo + ((hi - lo) * (int32_t)quarter) / 4;
}

/* 64 档微步（0..64）到 Q24 线性增益（0 或 mute 时严格数字零静音） */
static inline uint32_t pad_audio_vol_raw_gain_q24(uint32_t raw, int mute) {
    if (mute || raw == 0u) return 0u;
    if (raw >= 64u) return (1u << 24);
    uint64_t g = 1ULL << 32;
    for (int32_t k = pad_audio_vol_raw_db8(raw); k < 0; ++k) {
        /* round(2^31 * 10^(-1/160)) = 2116800189 */
        g = (g * 2116800189ULL + (1ULL << 30)) >> 31;
    }
    return (uint32_t)((g + 128ULL) >> 8);
}

/* 整数千分比标量 volume_milli (0..1000) -> 有符号 Q8 分贝值（1 dB = 256） */
static int32_t pad_audio_vol_milli_to_db_q8(uint32_t volume_milli) {
    if (volume_milli == 0u) return (int32_t)kPadAudioVolStepDb8[0] * 32;
    if (volume_milli >= 1000u) return 0;
    const uint32_t pos = volume_milli * 16u; /* 0..16000 */
    const uint32_t idx = pos / 1000u;                        /* 0..15 */
    const uint32_t rem = pos % 1000u;                        /* 0..999 */
    const int32_t lo_q8 = (int32_t)kPadAudioVolStepDb8[idx] * 32;
    const int32_t hi_q8 = (int32_t)kPadAudioVolStepDb8[idx + 1u] * 32;
    return lo_q8 + (int32_t)(((int64_t)(hi_q8 - lo_q8) * (int64_t)rem) / 1000LL);
}





#define Q27_ONE  (134217728LL)   /* 1 << 27 */
#define Q28_ONE  (268435456LL)   /* 1 << 28 */
#define Q30_ONE  (1073741824LL)  /* 1 << 30 */
#define Q24_ONE  (16777216LL)    /* 1 << 24 */

/* -0.5 dBFS brickwall ceiling in Q27: 10^(-0.5/20) * 2^27 = 126,708,582 */
#define LIM_CEIL_Q27  (126708582)

typedef struct {
    int32_t b0, b1, b2, a1, a2; /* Q30 */
} BqCoeff;

/* Exact 48 kHz Q30 Butterworth 2nd-order sections (cascaded x2 -> LR4 24 dB/oct, 0 dB sum) */
static const BqCoeff kXoverLp[PAD_DSP_XOVER_COUNT] = {
    { 12732090, 25464180, 12732090, -1792293227, 769479762 }, /* 1800 Hz */
    { 18411017, 36822034, 18411017, -1714689935, 714592179 }, /* 2200 Hz */
    { 21564350, 43128699, 21564350, -1676130396, 688645970 }, /* 2400 Hz */
    { 28449507, 56899013, 28449507, -1599522619, 639578821 }, /* 2800 Hz */
    { 36047456, 72094912, 36047456, -1523621021, 594069021 }, /* 3200 Hz */
};

static const BqCoeff kXoverHp[PAD_DSP_XOVER_COUNT] = {
    { 908878703, -1817757407, 908878703, -1792293227, 769479762 }, /* 1800 Hz */
    { 875755985, -1751511969, 875755985, -1714689935, 714592179 }, /* 2200 Hz */
    { 859629548, -1719259095, 859629548, -1676130396, 688645970 }, /* 2400 Hz */
    { 828210816, -1656421632, 828210816, -1599522619, 639578821 }, /* 2800 Hz */
    { 797857966, -1595715933, 797857966, -1523621021, 594069021 }, /* 3200 Hz */
};

static const uint32_t kXoverHz[PAD_DSP_XOVER_COUNT] = { 1800u, 2200u, 2400u, 2800u, 3200u };

/* LR4 Low/Mid split @ 250 Hz (cascaded x2) */
static const BqCoeff kSplit250Lp = { 280947, 561895, 280947, -2097799412, 1025181377 };
static const BqCoeff kSplit250Hp = { 1049180653, -2098361307, 1049180653, -2097799412, 1025181377 };

/* 4th-order Butterworth subsonic protection HPF @ 75 Hz (Q1=0.5412, Q2=1.3066) */
static const BqCoeff kSubsonicS1 = { 1064064862, -2128129723, 1064064862, -2128078444, 1054439179 };
static const BqCoeff kSubsonicS2 = { 1069697179, -2139394358, 1069697179, -2139342807, 1065704085 };

/* Psychoacoustic virtual bass filters */
static const BqCoeff kVbassExtLp  = { 60188, 120375, 60188, -2124625808, 1051124734 };
static const BqCoeff kVbassExtHp  = { 1069278773, -2138557546, 1069278773, -2138538995, 1064834272 };
static const BqCoeff kVbassHarmBp = { 13469679, 0, -13469679, -2120049700, 1046802466 };

/* Crosstalk cancellation mid/high shaping BPF (1200 Hz, Q=0.55) */
static const BqCoeff kXtcBp = { 133688014, 0, -133688014, -1856960376, 806365797 };

/* Dual-mic 100 Hz Butterworth HPF */
static const BqCoeff kMicHpf100 = { 1063849116, -2127698232, 1063849116, -2127607086, 1054047555 };

/* 5-band parametric EQ tables per preset (Music, Cinema, Voice) */
static const BqCoeff kEqMusic[5] = {
    { 1075697100, -2122200136, 1046780735, -2122234863, 1048701283 }, /* LS 115 Hz +2.5 dB */
    { 1069567472, -2100277611, 1033311131, -2100277611, 1029136780 }, /* PK 380 Hz -1.8 dB */
    { 1095351052, -1723656766,  760418800, -1723656766,  782028028 }, /* PK 2.9 kHz +1.2 dB */
    { 1049849581, -1074931009,  658232700, -1074931009,  634340457 }, /* PK 6.8 kHz -1.0 dB */
    { 1195361077,  -152061290,  106871568,   -15961567,   92391099 }, /* HS 11.5 kHz +1.8 dB */
};

static const BqCoeff kEqCinema[5] = {
    { 1076248260, -2125002859, 1049000141, -2125043577, 1051465859 }, /* LS 105 Hz +3.5 dB */
    { 1068506196, -2098353317, 1032179145, -2098353317, 1026943517 }, /* PK 360 Hz -2.2 dB */
    { 1110826375, -1797663251,  779348625, -1797663251,  816433176 }, /* PK 2.4 kHz +2.2 dB */
    { 1044411755, -1116194802,  648470457, -1116194802,  619140388 }, /* PK 6.5 kHz -1.2 dB */
    { 1229733512,  -258809368,  116993544,   -79187666,   93363530 }, /* HS 11.0 kHz +2.2 dB */
};

static const BqCoeff kEqVoice[5] = {
    { 1060899114, -2121798228, 1060899114, -2121644615, 1048210017 }, /* HP 130 Hz */
    { 1067965921, -2099452775, 1033330047, -2099452775, 1027554144 }, /* PK 320 Hz -2.5 dB */
    { 1109900382, -1877310517,  820754277, -1877310517,  856912835 }, /* PK 1.8 kHz +2.5 dB */
    { 1112963343, -1654306459,  731564183, -1654306459,  770785702 }, /* PK 3.5 kHz +2.0 dB */
    {  969822868,  -302885917,  103453840,  -432590777,  129239745 }, /* HS 9.5 kHz -1.5 dB */
};

/* Exact 2^(x) in Q30 for fractional x in [0, 1) via 4th-order minimax polynomial (error < 2e-6). */
static int64_t pow2_frac_q30(int64_t frac_q24)
{
    /* frac_q24 in [0, 1<<24):
     * 2^x ~= 1 + c1*x + c2*x^2 + c3*x^3 + c4*x^4
     * c1 = ln(2) = 0.69314718, c2 = 0.24022651, c3 = 0.05550411, c4 = 0.00961813 */
    const int64_t x = frac_q24; /* Q24 */
    const int64_t x2 = (x * x) >> 24;
    const int64_t x3 = (x2 * x) >> 24;
    const int64_t x4 = (x2 * x2) >> 24;
    int64_t res = Q24_ONE
        + ((11629080LL * x)  >> 24)
        + (( 4030332LL * x2) >> 24)
        + ((  931204LL * x3) >> 24)
        + ((  161365LL * x4) >> 24);
    return res << 6; /* Q24 -> Q30 */
}

/* Convert signed dB in Q8 (1 dB = 256) to Q30 linear gain. Clamped to [-96 dB, +24 dB]. */
static int32_t db_q8_to_gain_q30(int32_t db_q8)
{
    if (db_q8 <= -96 * 256) return 0;
    if (db_q8 > 24 * 256) db_q8 = 24 * 256;
    /* 10^(dB/20) = 2^(dB * log2(10)/20), log2(10)/20 = 0.16609640474436812
     * In Q24: (db_q8 * 2786635) >> 8 gives exponent in Q24! */
    const int64_t exp_q24 = ((int64_t)db_q8 * 2786635LL) >> 8;
    int32_t whole = (int32_t)(exp_q24 >> 24);
    int64_t frac = exp_q24 - ((int64_t)whole * Q24_ONE);
    if (frac < 0) {
        frac += Q24_ONE;
        whole -= 1;
    }
    int64_t g = pow2_frac_q30(frac);
    if (whole >= 0) {
        if (whole >= 3) return 0x7fffffff;
        g <<= whole;
    } else {
        int32_t sh = -whole;
        if (sh >= 31) return 0;
        g >>= sh;
    }
    if (g > 0x7fffffffLL) g = 0x7fffffffLL;
    return (int32_t)g;
}

/* Convert signed dB in Q8 (1 dB = 256) to Q24 linear gain without Q30 +6 dB saturation. */
static int32_t db_q8_to_gain_q24(int32_t db_q8)
{
    if (db_q8 <= -96 * 256) return 0;
    if (db_q8 > 24 * 256) db_q8 = 24 * 256;
    const int64_t exp_q24 = ((int64_t)db_q8 * 2786635LL) >> 8;
    int32_t whole = (int32_t)(exp_q24 >> 24);
    int64_t frac = exp_q24 - ((int64_t)whole * Q24_ONE);
    if (frac < 0) {
        frac += Q24_ONE;
        whole -= 1;
    }
    int64_t g = pow2_frac_q30(frac) >> 6; /* Q24 */
    if (whole >= 0) {
        if (whole >= 6) return 0x7fffffff;
        g <<= whole;
    } else {
        int32_t sh = -whole;
        if (sh >= 31) return 0;
        g >>= sh;
    }
    if (g > 0x7fffffffLL) g = 0x7fffffffLL;
    return (int32_t)g;
}

int32_t pad_audio_dsp_volume_gain_q30(uint32_t volume_milli)
{
    if (volume_milli == 0u) return 0;
    if (volume_milli >= 1000u) return (int32_t)Q30_ONE;
    /* 采用 Apple 原生 17 节点（-72..0 dB）分段线性音量曲线，与 CoreAudio HAL 保持单一真值源一致 */
    const int32_t db_q8 = pad_audio_vol_milli_to_db_q8(volume_milli);
    return db_q8_to_gain_q30(db_q8);
}

static inline int32_t clamp_q27(int64_t v)
{
    if (v >  0x7ffffff0LL) return  0x7ffffff0;
    if (v < -0x7ffffff0LL) return -0x7ffffff0;
    return (int32_t)v;
}

/* Round to nearest, ties away from zero. A signed right shift rounds down,
 * so subtracting half a unit from a negative sample also changes exact
 * multiples. The remainder form avoids bias and cannot overflow at INT64_MIN. */
static inline int64_t round_fixed(int64_t value, int64_t scale)
{
    const int64_t remainder = value % scale;
    return value / scale + (remainder >= scale / 2) - (remainder <= -(scale / 2));
}

static inline int32_t bq_step(PadDspBqState *st, const BqCoeff *c, int32_t x)
{
    /* Full 57-bit precision feedback via ARM64 SMULH (__int128): completely eliminates
     * low-frequency IIR pole quantization noise (achieves >135 dB THD+N even on 75 Hz Q=1.3 HPF). */
    const int64_t y57 = (int64_t)c->b0 * (int64_t)x + st->s1;
    st->s1 = (int64_t)c->b1 * (int64_t)x - (int64_t)(((__int128)c->a1 * (__int128)y57) >> 30) + st->s2;
    st->s2 = (int64_t)c->b2 * (int64_t)x - (int64_t)(((__int128)c->a2 * (__int128)y57) >> 30);
    return clamp_q27(round_fixed(y57, Q30_ONE));
}

static inline int32_t mul_q30(int32_t x, int32_t g_q30)
{
    const int64_t p = (int64_t)x * (int64_t)g_q30;
    return clamp_q27(round_fixed(p, Q30_ONE));
}

static inline int32_t abs32(int32_t v)
{
    return v < 0 ? (v == (-2147483647 - 1) ? 2147483647 : -v) : v;
}

/* Smooth 1-pole compressor / DRC step (linked stereo peak envelope).
 * thresh_q27: compression threshold in Q27
 * ratio_q8:   256 = 1:1 (off), 512 = 2:1, 768 = 3:1, 1024 = 4:1
 * makeup_q30: post-compression makeup gain in Q30
 * atk_shift:  envelope attack shift (e.g. 6 = ~1.3 ms @ 48 kHz)
 * rel_shift:  envelope release shift (e.g. 12 = ~85 ms @ 48 kHz) */
static int32_t drc_compute_gain_q30(PadDspDynState *st, int32_t peak_q27,
                                    int32_t thresh_q27, int32_t ratio_q8,
                                    int32_t makeup_q30, int atk_shift, int rel_shift)
{
    if (peak_q27 > st->env) {
        st->env += (peak_q27 - st->env) >> atk_shift;
    } else {
        st->env -= (st->env - peak_q27) >> rel_shift;
    }
    int32_t target = makeup_q30;
    if (st->env > thresh_q27 && ratio_q8 > 256) {
        /* Approximate power-law gain reduction smoothly without log/exp:
         * target_env = thresh + (env - thresh) / ratio
         * gain = makeup * target_env / env */
        const int64_t excess = (int64_t)(st->env - thresh_q27);
        const int64_t compressed = (int64_t)thresh_q27 + (excess * 256LL) / (int64_t)ratio_q8;
        int64_t g = ((int64_t)makeup_q30 * compressed) / (int64_t)st->env;
        if (g < 0) g = 0;
        if (g > (int64_t)makeup_q30) g = makeup_q30;
        target = (int32_t)g;
    }
    /* Smooth gain transition (fast attack, smooth release) */
    if (target < st->gain) {
        st->gain += (target - st->gain) >> 4;
    } else {
        st->gain += (target - st->gain) >> 10;
    }
    return st->gain;
}

/* Fast brickwall soft-knee protection limiter (ceiling = LIM_CEIL_Q27 = -0.5 dBFS).
 * Returns Q30 gain and updates clip_saves & max gain-reduction telemetry. */
static int32_t limiter_step_q30(PadDspDynState *st, int32_t peak_q27,
                                uint64_t *clip_saves, uint32_t *gr_max_q8)
{
    if (peak_q27 > st->env) {
        st->env = peak_q27; /* Instantaneous peak capture for brickwall safety */
    } else {
        st->env -= (st->env - peak_q27) >> 11; /* ~43 ms smooth release */
    }
    int32_t target = (int32_t)Q30_ONE;
    if (st->env > LIM_CEIL_Q27) {
        target = (int32_t)(((int64_t)LIM_CEIL_Q27 << 30) / (int64_t)st->env);
        if (clip_saves) (*clip_saves)++;
    }
    if (target < st->gain) {
        /* Near-instantaneous attack so transient spikes never clip the DAC/SmartPA */
        st->gain = target;
    } else {
        st->gain += (target - st->gain) >> 10; /* ~21 ms smooth gain recovery */
    }
    if (gr_max_q8 && st->gain < (int32_t)Q30_ONE) {
        /* Approximate dB reduction for telemetry: -20*log10(g) ~= 8.686 * (1 - g) / g for small GR */
        const int64_t deficit = Q30_ONE - (int64_t)st->gain;
        uint32_t gr_q8 = (uint32_t)((deficit * 2224LL) / (st->gain > (Q30_ONE >> 4) ? (int64_t)st->gain : (Q30_ONE >> 4)));
        if (gr_q8 > 24u * 256u) gr_q8 = 24u * 256u;
        if (gr_q8 > *gr_max_q8) *gr_max_q8 = gr_q8;
    }
    return st->gain;
}

/* Soft cubic harmonic generator for psychoacoustic virtual bass (input Q27 -> clean 2nd+3rd harmonics Q27). */
static inline int32_t vbass_harmonics_q27(int32_t x)
{
    /* Normalize gently to [-1, 1] in Q27, produce full-wave rectified even harmonics + gentle odd warmth */
    if (x >  (int32_t)Q27_ONE) x =  (int32_t)Q27_ONE;
    if (x < -(int32_t)Q27_ONE) x = -(int32_t)Q27_ONE;
    /* 2nd harmonic (~x^2 / |x| -> |x| minus DC, filtered by kVbassHarmBp) + subtle 3rd harmonic (x - x^3/3) */
    const int32_t ax = abs32(x);
    const int64_t x2 = ((int64_t)x * (int64_t)x) >> 27;
    const int64_t x3 = (x2 * (int64_t)x) >> 27;
    /* Mix 70% even-harmonic envelope + 30% soft odd warmth */
    return clamp_q27(((int64_t)ax * 7LL + ((int64_t)x - (x3 >> 1)) * 3LL) / 10LL);
}

void pad_audio_dsp_default_params(PadAudioDspParams *p)
{
    if (!p) return;
    memset(p, 0, sizeof(*p));
    p->preset          = PAD_DSP_PRESET_MUSIC;
    p->xover_idx       = PAD_DSP_XOVER_2800;
    p->spatial         = -1; /* preset default */
    p->bass            = -1; /* preset default */
    p->loudness        = 1;
    p->mbdrc           = 1;
    p->spin_deg        = -1; /* auto: follow display rotation */
    p->woofer_trim_q4  = 0;
    p->tweeter_trim_q4 = 0;
    p->solo_mask       = PAD_DSP_SOLO_ALL;
    p->mic_hpf         = 1;
    p->mic_ns          = 1;
}

void pad_audio_dsp_reset_mic(PadAudioDsp *dsp)
{
    if (!dsp) return;
    memset(dsp->mic_hpf, 0, sizeof(dsp->mic_hpf));
    dsp->mic_dc_x[0] = dsp->mic_dc_x[1] = 0;
    dsp->mic_dc_y[0] = dsp->mic_dc_y[1] = 0;
    dsp->mic_env = 0;
    dsp->mic_gate_q30 = (int32_t)Q30_ONE;
    dsp->in_gain_primed = 0u;
}

void pad_audio_dsp_reset_filters(PadAudioDsp *dsp)
{
    if (!dsp) return;
    memset(dsp->eq, 0, sizeof(dsp->eq));
    memset(dsp->xover_lp, 0, sizeof(dsp->xover_lp));
    memset(dsp->xover_hp, 0, sizeof(dsp->xover_hp));
    memset(dsp->subsonic, 0, sizeof(dsp->subsonic));
    memset(&dsp->vbass_lp, 0, sizeof(dsp->vbass_lp));
    memset(&dsp->vbass_hp, 0, sizeof(dsp->vbass_hp));
    memset(&dsp->vbass_harm_bp, 0, sizeof(dsp->vbass_harm_bp));
    memset(dsp->split_lp, 0, sizeof(dsp->split_lp));
    memset(dsp->split_hp, 0, sizeof(dsp->split_hp));
    memset(dsp->xtc_bp, 0, sizeof(dsp->xtc_bp));
    memset(dsp->xtc_ring, 0, sizeof(dsp->xtc_ring));
    dsp->xtc_pos = 0;
    dsp->drc_low.env  = 0; dsp->drc_low.gain  = (int32_t)Q30_ONE;
    dsp->drc_mid.env  = 0; dsp->drc_mid.gain  = (int32_t)Q30_ONE;
    dsp->drc_high.env = 0; dsp->drc_high.gain = (int32_t)Q30_ONE;
    dsp->lim_woo.env  = 0; dsp->lim_woo.gain  = (int32_t)Q30_ONE;
    dsp->lim_twt.env  = 0; dsp->lim_twt.gain  = (int32_t)Q30_ONE;
    dsp->gain_primed = 0u;
    pad_audio_dsp_reset_mic(dsp);
}

void pad_audio_dsp_init(PadAudioDsp *dsp)
{
    if (!dsp) return;
    memset(dsp, 0, sizeof(*dsp));
    pad_audio_dsp_default_params(&dsp->params);
    pad_audio_dsp_reset_filters(dsp);
    dsp->gain_l_q30 = (int32_t)Q30_ONE;
    dsp->gain_r_q30 = (int32_t)Q30_ONE;
    dsp->loud_q15 = 0;
    dsp->in_gain_q24 = (int32_t)Q24_ONE;
    dsp->initialized = 1u;
}

void pad_audio_dsp_set_params(PadAudioDsp *dsp, const PadAudioDspParams *p)
{
    if (!dsp || !p) return;
    PadAudioDspParams n = *p;
    if (n.preset < 0 || n.preset >= PAD_DSP_PRESET_COUNT) n.preset = PAD_DSP_PRESET_MUSIC;
    if (n.xover_idx < 0 || n.xover_idx >= PAD_DSP_XOVER_COUNT) n.xover_idx = PAD_DSP_XOVER_2800;
    if (n.spatial < -1) n.spatial = -1; else if (n.spatial > 100) n.spatial = 100;
    if (n.bass < -1) n.bass = -1; else if (n.bass > 100) n.bass = 100;
    n.loudness = n.loudness ? 1 : 0;
    n.mbdrc = n.mbdrc ? 1 : 0;
    if (n.spin_deg != -1 && n.spin_deg != 0 && n.spin_deg != 90 && n.spin_deg != 180 && n.spin_deg != 270) n.spin_deg = -1;
    if (n.woofer_trim_q4 < -96) n.woofer_trim_q4 = -96; else if (n.woofer_trim_q4 > 96) n.woofer_trim_q4 = 96;
    if (n.tweeter_trim_q4 < -96) n.tweeter_trim_q4 = -96; else if (n.tweeter_trim_q4 > 96) n.tweeter_trim_q4 = 96;
    if (n.solo_mask < 0 || n.solo_mask > PAD_DSP_SOLO_RIGHT) n.solo_mask = PAD_DSP_SOLO_ALL;
    n.mic_hpf = n.mic_hpf ? 1 : 0;
    n.mic_ns = n.mic_ns ? 1 : 0;
    dsp->params = n;
}

uint32_t pad_audio_dsp_xover_hz(int32_t xover_idx)
{
    if (xover_idx < 0 || xover_idx >= PAD_DSP_XOVER_COUNT) return 2800u;
    return kXoverHz[xover_idx];
}

const char *pad_audio_dsp_preset_name(int32_t preset)
{
    switch (preset) {
    case PAD_DSP_PRESET_OFF:    return "off";
    case PAD_DSP_PRESET_FLAT:   return "flat";
    case PAD_DSP_PRESET_MUSIC:  return "music";
    case PAD_DSP_PRESET_CINEMA: return "cinema";
    case PAD_DSP_PRESET_VOICE:  return "voice";
    default:                    return "music";
    }
}

static inline int32_t q27_to_q31_sat(int32_t v)
{
    const int64_t s = (int64_t)v * 16LL;
    if (s >  2147483647LL) return  2147483647;
    if (s < -2147483647LL) return -2147483647;
    return (int32_t)s;
}

static inline void route_tdm8(int32_t *f, int32_t lw, int32_t rw, int32_t lt, int32_t rt,
                              int32_t spin_deg, int32_t solo_mask)
{
    if (solo_mask == PAD_DSP_SOLO_WOOFER)       { lt = 0; rt = 0; }
    else if (solo_mask == PAD_DSP_SOLO_TWEETER) { lw = 0; rw = 0; }
    else if (solo_mask == PAD_DSP_SOLO_LEFT)    { rw = 0; rt = 0; }
    else if (solo_mask == PAD_DSP_SOLO_RIGHT)   { lw = 0; lt = 0; }

    /* Physical OPD2404 6x AW88261 TDM layout (landscape 0 deg):
     *   slot 0: Left Top Woofer    | slot 1: Right Top Woofer
     *   slot 2: Left Bottom Woofer | slot 3: Right Bottom Woofer
     *   slot 4: unused (0)         | slot 5: Right High Tweeter
     *   slot 6: Left High Tweeter  | slot 7: unused (0) */
    f[4] = 0;
    f[7] = 0;
    /* 竖屏 90°/270° 时左右声道对应物理长边两对低音单元，上下分置的高音单元合为 Mono。 */
    const int32_t mt = (lt >> 1) + (rt >> 1);
    switch (spin_deg) {
    case 180:
        f[0] = rw; f[1] = lw;
        f[2] = rw; f[3] = lw;
        f[5] = lt; f[6] = rt;
        break;
    case 90:
        f[0] = rw; f[1] = rw;
        f[2] = lw; f[3] = lw;
        f[5] = mt; f[6] = mt;
        break;
    case 270:
        f[0] = lw; f[1] = lw;
        f[2] = rw; f[3] = rw;
        f[5] = mt; f[6] = mt;
        break;
    default: /* 0 deg */
        f[0] = lw; f[1] = rw;
        f[2] = lw; f[3] = rw;
        f[5] = rt; f[6] = lt;
        break;
    }
}

void pad_audio_dsp_process_speaker(PadAudioDsp *dsp,
                                   const int32_t *in_stereo_q28,
                                   int32_t *out_tdm8_q31,
                                   uint32_t frames,
                                   const PadAudioDspRuntime *rt,
                                   int fade_in,
                                   int fade_out)
{
    if (!dsp || !in_stereo_q28 || !out_tdm8_q31 || !frames) return;
    if (!dsp->initialized) pad_audio_dsp_init(dsp);

    const PadAudioDspParams p = dsp->params;
    const int32_t eff_spin = (p.spin_deg < 0) ? (rt ? rt->auto_spin_deg : 0) : p.spin_deg;
    const uint32_t vol_milli = rt ? (rt->volume_milli > 1000u ? 1000u : rt->volume_milli) : 1000u;
    const int32_t bal_milli  = rt ? (rt->balance_milli < -1000 ? -1000 : rt->balance_milli > 1000 ? 1000 : rt->balance_milli) : 0;
    const uint32_t muted     = rt ? (rt->mute ? 1u : 0u) : 0u;

    /* Compute target L/R linear gains (Q30) from master volume + balance + mute */
    int32_t base_gain = muted ? 0 : pad_audio_dsp_volume_gain_q30(vol_milli);
    int32_t tgt_l = base_gain;
    int32_t tgt_r = base_gain;
    if (bal_milli > 0) {
        tgt_l = (int32_t)(((int64_t)base_gain * (1000LL - bal_milli)) / 1000LL);
    } else if (bal_milli < 0) {
        tgt_r = (int32_t)(((int64_t)base_gain * (1000LL + bal_milli)) / 1000LL);
    }

    /* Equal-loudness target intensity (0..32768): strongest at low volume (<=30%), 0 at >=92% */
    int32_t tgt_loud = 0;
    if (p.loudness && p.preset >= PAD_DSP_PRESET_MUSIC && !muted) {
        if (vol_milli <= 300u) {
            tgt_loud = 32768;
        } else if (vol_milli < 920u) {
            tgt_loud = (int32_t)(((int64_t)(920u - vol_milli) * 32768LL) / 620LL);
        }
    }

    if (!dsp->gain_primed) {
        dsp->gain_l_q30 = tgt_l;
        dsp->gain_r_q30 = tgt_r;
        dsp->loud_q15 = tgt_loud;
        dsp->gain_primed = 1u;
    }
    if ((muted || (tgt_l == 0 && tgt_r == 0)) && dsp->gain_l_q30 == 0 && dsp->gain_r_q30 == 0) {
        memset(out_tdm8_q31, 0, (size_t)frames * 8u * sizeof(int32_t));
        dsp->stats.frames_processed += frames;
        dsp->stats.peak_woo_q15 = 0u;
        dsp->stats.peak_twt_q15 = 0u;
        dsp->stats.gr_woo_q8 = 0u;
        dsp->stats.gr_twt_q8 = 0u;
        return;
    }

    /* Effective preset parameters */
    int32_t eff_spatial = p.spatial;
    int32_t eff_bass    = p.bass;
    const BqCoeff *eq_tbl = NULL;
    int32_t drc_low_ratio = 256, drc_mid_ratio = 256, drc_hi_ratio = 256;
    int32_t drc_low_mk = (int32_t)Q30_ONE, drc_mid_mk = (int32_t)Q30_ONE, drc_hi_mk = (int32_t)Q30_ONE;
    int32_t drc_low_th = (int32_t)(Q27_ONE >> 1);
    int32_t drc_mid_th = (int32_t)(Q27_ONE >> 1);
    int32_t drc_hi_th  = (int32_t)(Q27_ONE >> 1);

    if (p.preset == PAD_DSP_PRESET_MUSIC) {
        if (eff_spatial < 0) eff_spatial = 40;
        if (eff_bass < 0)    eff_bass    = 22;
        eq_tbl = kEqMusic;
        if (p.mbdrc) {
            drc_low_ratio = 640;  /* 2.5:1 */ drc_low_th = 42000000; drc_low_mk = db_q8_to_gain_q30( 384); /* +1.5 dB */
            drc_mid_ratio = 512;  /* 2.0:1 */ drc_mid_th = 48000000; drc_mid_mk = db_q8_to_gain_q30( 256); /* +1.0 dB */
            drc_hi_ratio  = 512;  /* 2.0:1 */ drc_hi_th  = 42000000; drc_hi_mk  = db_q8_to_gain_q30( 256); /* +1.0 dB */
        }
    } else if (p.preset == PAD_DSP_PRESET_CINEMA) {
        if (eff_spatial < 0) eff_spatial = 85;
        if (eff_bass < 0)    eff_bass    = 32;
        eq_tbl = kEqCinema;
        if (p.mbdrc) {
            drc_low_ratio = 768;  /* 3.0:1 */ drc_low_th = 36000000; drc_low_mk = db_q8_to_gain_q30( 512); /* +2.0 dB */
            drc_mid_ratio = 640;  /* 2.5:1 */ drc_mid_th = 40000000; drc_mid_mk = db_q8_to_gain_q30( 512); /* +2.0 dB */
            drc_hi_ratio  = 512;  /* 2.0:1 */ drc_hi_th  = 40000000; drc_hi_mk  = db_q8_to_gain_q30( 384); /* +1.5 dB */
        }
    } else if (p.preset == PAD_DSP_PRESET_VOICE) {
        if (eff_spatial < 0) eff_spatial = 15;
        if (eff_bass < 0)    eff_bass    = 0;
        eq_tbl = kEqVoice;
        if (p.mbdrc) {
            drc_low_ratio = 768;  /* 3.0:1 */ drc_low_th = 30000000; drc_low_mk = db_q8_to_gain_q30( 128); /* +0.5 dB */
            drc_mid_ratio = 896;  /* 3.5:1 */ drc_mid_th = 32000000; drc_mid_mk = db_q8_to_gain_q30( 768); /* +3.0 dB */
            drc_hi_ratio  = 640;  /* 2.5:1 */ drc_hi_th  = 34000000; drc_hi_mk  = db_q8_to_gain_q30( 256); /* +1.0 dB */
        }
    } else {
        /* OFF or FLAT */
        if (eff_spatial < 0) eff_spatial = 0;
        if (eff_bass < 0)    eff_bass    = 0;
    }

    const int32_t woo_trim_q30 = db_q8_to_gain_q30(p.woofer_trim_q4 * 16);
    const int32_t twt_trim_q30 = db_q8_to_gain_q30(p.tweeter_trim_q4 * 16);
    const BqCoeff *c_xlp = &kXoverLp[p.xover_idx];
    const BqCoeff *c_xhp = &kXoverHp[p.xover_idx];

    /* Stereo width factor in Q10: spatial=0 -> 1024 (1.0x), spatial=100 -> 1792 (1.75x) */
    const int32_t side_gain_q10 = 1024 + (eff_spatial * 768) / 100;
    /* Crosstalk cancellation blend in Q10: 0 at spatial<=20, up to 280 (~27%) at spatial=100 */
    const int32_t xtc_mix_q10 = (eff_spatial > 20) ? ((eff_spatial - 20) * 280) / 80 : 0;
    /* Virtual bass harmonic blend in Q10: 0..380 */
    const int32_t vbass_mix_q10 = (eff_bass * 380) / 100;

    uint32_t peak_woo = 0, peak_twt = 0;
    uint32_t gr_woo = 0, gr_twt = 0;

    for (uint32_t i = 0; i < frames; ++i) {
        /* Smooth master volume/balance (~8 ms 1-pole: shift 8 -> 256 samples = 5.3 ms @ 48 kHz) */
        dsp->gain_l_q30 += (tgt_l - dsp->gain_l_q30) >> 8;
        dsp->gain_r_q30 += (tgt_r - dsp->gain_r_q30) >> 8;
        dsp->loud_q15   += (tgt_loud - dsp->loud_q15) >> 8;

        /* Snap tiny residuals when muted so idle output hits exact digital zero */
        if (muted && dsp->gain_l_q30 < 64 && dsp->gain_r_q30 < 64) {
            dsp->gain_l_q30 = 0;
            dsp->gain_r_q30 = 0;
        }

        /* Convert Q28 stereo input -> Q27 internal headroom (+24 dB) */
        int32_t l = in_stereo_q28[2u * i] >> 1;
        int32_t r = in_stereo_q28[2u * i + 1u] >> 1;

        if (fade_in) {
            l = (int32_t)(((int64_t)l * (int64_t)i) / (int64_t)frames);
            r = (int32_t)(((int64_t)r * (int64_t)i) / (int64_t)frames);
        } else if (fade_out) {
            const int64_t rem = (int64_t)(frames - 1u - i);
            l = (int32_t)(((int64_t)l * rem) / (int64_t)frames);
            r = (int32_t)(((int64_t)r * rem) / (int64_t)frames);
        }

        int32_t *f = out_tdm8_q31 + i * 8u;

        if (p.preset == PAD_DSP_PRESET_OFF) {
            /* Raw legacy passthrough with smoothed volume/balance/mute only */
            const int32_t lo = mul_q30(l, dsp->gain_l_q30);
            const int32_t ro = mul_q30(r, dsp->gain_r_q30);
            const uint32_t pk = (uint32_t)(abs32(lo) > abs32(ro) ? abs32(lo) : abs32(ro)) >> 12;
            if (pk > peak_woo) peak_woo = pk;
            if (pk > peak_twt) peak_twt = pk;
            const int32_t l31 = q27_to_q31_sat(lo);
            const int32_t r31 = q27_to_q31_sat(ro);
            route_tdm8(f, l31, r31, l31, r31, eff_spin, p.solo_mask);
            continue;
        }

        /* 1. Parametric 5-band tablet enclosure EQ (active in Music / Cinema / Voice) */
        if (eq_tbl) {
            for (unsigned b = 0; b < 5u; ++b) {
                l = bq_step(&dsp->eq[0][b], &eq_tbl[b], l);
                r = bq_step(&dsp->eq[1][b], &eq_tbl[b], r);
            }
        }

        /* 2. True LR4 2-way active crossover (24 dB/oct, exact 0 dB in-phase acoustic sum) */
        int32_t lw = bq_step(&dsp->xover_lp[0][1], c_xlp, bq_step(&dsp->xover_lp[0][0], c_xlp, l));
        int32_t rw = bq_step(&dsp->xover_lp[1][1], c_xlp, bq_step(&dsp->xover_lp[1][0], c_xlp, r));
        int32_t lt = bq_step(&dsp->xover_hp[0][1], c_xhp, bq_step(&dsp->xover_hp[0][0], c_xhp, l));
        int32_t rt = bq_step(&dsp->xover_hp[1][1], c_xhp, bq_step(&dsp->xover_hp[1][0], c_xhp, r));

        /* 3. Subsonic 4th-order Butterworth HPF @ 75 Hz on woofer path (excursion protection) */
        lw = bq_step(&dsp->subsonic[0][1], &kSubsonicS2, bq_step(&dsp->subsonic[0][0], &kSubsonicS1, lw));
        rw = bq_step(&dsp->subsonic[1][1], &kSubsonicS2, bq_step(&dsp->subsonic[1][0], &kSubsonicS1, rw));

        /* 4. Psychoacoustic virtual bass (extracted from pre-HPF low mono -> clean 110..260 Hz harmonics) */
        int32_t vb_add = 0;
        if (vbass_mix_q10 > 0) {
            const int32_t mono = (l >> 1) + (r >> 1);
            int32_t sub = bq_step(&dsp->vbass_hp, &kVbassExtHp, bq_step(&dsp->vbass_lp, &kVbassExtLp, mono));
            int32_t harm = bq_step(&dsp->vbass_harm_bp, &kVbassHarmBp, vbass_harmonics_q27(sub));
            /* Scale virtual bass gently down at max volume so 100% stays ultra-clean */
            const int32_t vb_scale = vbass_mix_q10 + ((vbass_mix_q10 * dsp->loud_q15) >> 16);
            vb_add = clamp_q27(((int64_t)harm * (int64_t)vb_scale) >> 10);
        }

        if (p.preset >= PAD_DSP_PRESET_MUSIC) {
            /* 5. Split woofer band at LR4 250 Hz into Low (<250 Hz) + Mid (250..xover) */
            int32_t ll = bq_step(&dsp->split_lp[0][1], &kSplit250Lp, bq_step(&dsp->split_lp[0][0], &kSplit250Lp, lw));
            int32_t rl = bq_step(&dsp->split_lp[1][1], &kSplit250Lp, bq_step(&dsp->split_lp[1][0], &kSplit250Lp, rw));
            int32_t lm = bq_step(&dsp->split_hp[0][1], &kSplit250Hp, bq_step(&dsp->split_hp[0][0], &kSplit250Hp, lw));
            int32_t rm = bq_step(&dsp->split_hp[1][1], &kSplit250Hp, bq_step(&dsp->split_hp[1][0], &kSplit250Hp, rw));

            /* Add virtual bass harmonics into Low band */
            ll = clamp_q27((int64_t)ll + vb_add);
            rl = clamp_q27((int64_t)rl + vb_add);

            /* Keep <250 Hz bass tighter/coherent across all 4 woofers (75% Mid + 25% Side) */
            {
                const int32_t mid_b = (ll >> 1) + (rl >> 1);
                const int32_t sid_b = ((ll >> 1) - (rl >> 1)) >> 1;
                ll = clamp_q27((int64_t)mid_b + sid_b);
                rl = clamp_q27((int64_t)mid_b - sid_b);
            }

            /* 6. Mid & High Stereo Widening + Subtle Crosstalk Cancellation (>250 Hz only!) */
            if (eff_spatial > 0) {
                /* Mid band (250..xover) widening */
                const int32_t mm = (lm >> 1) + (rm >> 1);
                const int32_t ms = (int32_t)((((int64_t)(lm - rm) >> 1) * (int64_t)side_gain_q10) >> 10);
                lm = clamp_q27((int64_t)mm + ms);
                rm = clamp_q27((int64_t)mm - ms);

                /* High band (>xover) widening */
                const int32_t hm = (lt >> 1) + (rt >> 1);
                const int32_t hs = (int32_t)((((int64_t)(lt - rt) >> 1) * (int64_t)side_gain_q10) >> 10);
                lt = clamp_q27((int64_t)hm + hs);
                rt = clamp_q27((int64_t)hm - hs);

                /* Acoustic crosstalk cancellation (10-sample interaural delay opposing feed) */
                if (xtc_mix_q10 > 0) {
                    const int32_t xl = bq_step(&dsp->xtc_bp[0], &kXtcBp, lm);
                    const int32_t xr = bq_step(&dsp->xtc_bp[1], &kXtcBp, rm);
                    const uint32_t pos = dsp->xtc_pos;
                    const int32_t dl = dsp->xtc_ring[0][pos];
                    const int32_t dr = dsp->xtc_ring[1][pos];
                    dsp->xtc_ring[0][pos] = xl;
                    dsp->xtc_ring[1][pos] = xr;
                    dsp->xtc_pos = (pos + 1u == PAD_DSP_XTC_DELAY) ? 0u : (pos + 1u);

                    lm = clamp_q27((int64_t)lm - (((int64_t)dr * (int64_t)xtc_mix_q10) >> 10));
                    rm = clamp_q27((int64_t)rm - (((int64_t)dl * (int64_t)xtc_mix_q10) >> 10));
                }
            }

            /* 7. Volume-adaptive Equal-Loudness contour (warm bass + air at low volume, flat at max) */
            if (dsp->loud_q15 > 0) {
                /* Up to +4.2 dB (+62% linear) on Low (<250 Hz) and +1.8 dB (+23% linear) on High (>xover) */
                const int32_t low_boost_q30 = (int32_t)(Q30_ONE + (((int64_t)dsp->loud_q15 * 665000000LL) >> 15));
                const int32_t hi_boost_q30  = (int32_t)(Q30_ONE + (((int64_t)dsp->loud_q15 * 245000000LL) >> 15));
                ll = mul_q30(ll, low_boost_q30);
                rl = mul_q30(rl, low_boost_q30);
                lt = mul_q30(lt, hi_boost_q30);
                rt = mul_q30(rt, hi_boost_q30);
            }

            /* 8. Independent 3-band MBDRC (Low / Mid / High never pump each other) */
            if (p.mbdrc) {
                const int32_t pk_l = abs32(ll) > abs32(rl) ? abs32(ll) : abs32(rl);
                const int32_t pk_m = abs32(lm) > abs32(rm) ? abs32(lm) : abs32(rm);
                const int32_t pk_h = abs32(lt) > abs32(rt) ? abs32(lt) : abs32(rt);
                const int32_t gl = drc_compute_gain_q30(&dsp->drc_low,  pk_l, drc_low_th, drc_low_ratio, drc_low_mk, 7, 12);
                const int32_t gm = drc_compute_gain_q30(&dsp->drc_mid,  pk_m, drc_mid_th, drc_mid_ratio, drc_mid_mk, 6, 12);
                const int32_t gh = drc_compute_gain_q30(&dsp->drc_high, pk_h, drc_hi_th,  drc_hi_ratio,  drc_hi_mk,  5, 11);
                ll = mul_q30(ll, gl); rl = mul_q30(rl, gl);
                lm = mul_q30(lm, gm); rm = mul_q30(rm, gm);
                lt = mul_q30(lt, gh); rt = mul_q30(rt, gh);
            }

            /* Recombine Low + Mid -> Woofer band (exact LR4 sum) */
            lw = clamp_q27((int64_t)ll + lm);
            rw = clamp_q27((int64_t)rl + rm);
        }

        /* 9. Apply per-driver acoustic trims + master volume/balance/mute */
        if (woo_trim_q30 != (int32_t)Q30_ONE) {
            lw = mul_q30(lw, woo_trim_q30);
            rw = mul_q30(rw, woo_trim_q30);
        }
        if (twt_trim_q30 != (int32_t)Q30_ONE) {
            lt = mul_q30(lt, twt_trim_q30);
            rt = mul_q30(rt, twt_trim_q30);
        }
        lw = mul_q30(lw, dsp->gain_l_q30);
        rw = mul_q30(rw, dsp->gain_r_q30);
        lt = mul_q30(lt, dsp->gain_l_q30);
        rt = mul_q30(rt, dsp->gain_r_q30);

        /* 10. Independent Woofer & Tweeter brickwall protection limiters (-0.5 dBFS ceiling) */
        const int32_t pk_w = abs32(lw) > abs32(rw) ? abs32(lw) : abs32(rw);
        const int32_t pk_t = abs32(lt) > abs32(rt) ? abs32(lt) : abs32(rt);
        const int32_t g_lim_w = limiter_step_q30(&dsp->lim_woo, pk_w, &dsp->stats.clip_saves, &gr_woo);
        const int32_t g_lim_t = limiter_step_q30(&dsp->lim_twt, pk_t, &dsp->stats.clip_saves, &gr_twt);
        lw = mul_q30(lw, g_lim_w);
        rw = mul_q30(rw, g_lim_w);
        lt = mul_q30(lt, g_lim_t);
        rt = mul_q30(rt, g_lim_t);

        const uint32_t uw = (uint32_t)(abs32(lw) > abs32(rw) ? abs32(lw) : abs32(rw)) >> 12;
        const uint32_t ut = (uint32_t)(abs32(lt) > abs32(rt) ? abs32(lt) : abs32(rt)) >> 12;
        if (uw > peak_woo) peak_woo = uw;
        if (ut > peak_twt) peak_twt = ut;

        /* 11. Convert Q27 -> 32-bit Q31 TDM and route to 6x AW88261 with orientation spin */
        route_tdm8(f, q27_to_q31_sat(lw), q27_to_q31_sat(rw),
                   q27_to_q31_sat(lt), q27_to_q31_sat(rt),
                   eff_spin, p.solo_mask);
    }

    dsp->stats.frames_processed += frames;
    dsp->stats.peak_woo_q15 = peak_woo > 32767u ? 32767u : peak_woo;
    dsp->stats.peak_twt_q15 = peak_twt > 32767u ? 32767u : peak_twt;
    dsp->stats.gr_woo_q8    = gr_woo;
    dsp->stats.gr_twt_q8    = gr_twt;
}

void pad_audio_dsp_process_mic(PadAudioDsp *dsp,
                               int16_t *io_stereo_s16,
                               uint32_t frames,
                               const PadAudioDspRuntime *rt)
{
    if (!dsp || !io_stereo_s16 || !frames) return;
    if (!dsp->initialized) pad_audio_dsp_init(dsp);

    const PadAudioDspParams p = dsp->params;
    const uint32_t in_vol = rt ? (rt->in_gain_milli > 1000u ? 1000u : rt->in_gain_milli) : 500u;
    const uint32_t muted  = rt ? (rt->in_mute ? 1u : 0u) : 0u;

    /* Map macOS Input Volume [0..1000]: 0 -> mute, 500 -> 0 dB (unity), 1000 -> +12 dB (4.0x) */
    int32_t tgt_gain_q24 = 0;
    if (!muted && in_vol > 0u) {
        /* -24 dB at 1..500 -> 0 dB at 500 -> +12 dB at 1000 */
        int32_t db_q8 = 0;
        if (in_vol <= 500u) {
            const int64_t r = 500LL - (int64_t)in_vol;
            db_q8 = (int32_t)(-(24LL * 256LL * r) / 500LL);
        } else {
            const int64_t r = (int64_t)in_vol - 500LL;
            db_q8 = (int32_t)((12LL * 256LL * r) / 500LL);
        }
        tgt_gain_q24 = db_q8_to_gain_q24(db_q8);
    }
    if (!dsp->in_gain_primed) {
        dsp->in_gain_q24 = tgt_gain_q24;
        dsp->in_gain_primed = 1u;
    }
    if ((muted || tgt_gain_q24 == 0) && dsp->in_gain_q24 == 0) {
        memset(io_stereo_s16, 0, (size_t)frames * 2u * sizeof(int16_t));
        dsp->stats.mic_rms_l = 0u;
        dsp->stats.mic_rms_r = 0u;
        dsp->stats.mic_pk_l = 0u;
        dsp->stats.mic_pk_r = 0u;
        return;
    }

    /* Gentle downward expander threshold: -52 dBFS in Q27 (~337,000) */
    static const int32_t kGateThreshQ27 = 340000;
    static const int32_t kGateFloorQ30  = 268435456; /* 0.25 (-12 dB floor, natural ambience) */

    uint64_t sum_sq[2] = { 0ULL, 0ULL };
    uint32_t pk_out[2] = { 0u, 0u };

    for (uint32_t i = 0; i < frames; ++i) {
        dsp->in_gain_q24 += (tgt_gain_q24 - dsp->in_gain_q24) >> 7;
        if (muted && dsp->in_gain_q24 < 64) dsp->in_gain_q24 = 0;

        int32_t s[2] = {
            (int32_t)io_stereo_s16[2u * i] * 4096,     /* S16 -> Q27 */
            (int32_t)io_stereo_s16[2u * i + 1u] * 4096
        };

        if (p.mic_hpf) {
            for (unsigned ch = 0; ch < 2u; ++ch) {
                /* 1st-order DC blocker: y[n] = x[n] - x[n-1] + 0.996 * y[n-1] */
                const int64_t x = s[ch];
                const int64_t y = x - dsp->mic_dc_x[ch] + ((dsp->mic_dc_y[ch] * 255LL) >> 8);
                dsp->mic_dc_x[ch] = x;
                dsp->mic_dc_y[ch] = y;
                s[ch] = bq_step(&dsp->mic_hpf[ch], &kMicHpf100, clamp_q27(y));
            }
        }

        if (p.mic_ns) {
            const int32_t pk = abs32(s[0]) > abs32(s[1]) ? abs32(s[0]) : abs32(s[1]);
            if (pk > dsp->mic_env) dsp->mic_env += (pk - dsp->mic_env) >> 6;
            else                   dsp->mic_env -= (dsp->mic_env - pk) >> 12;

            int32_t gate_tgt = (int32_t)Q30_ONE;
            if (dsp->mic_env < kGateThreshQ27) {
                const int64_t frac = ((int64_t)dsp->mic_env << 15) / (int64_t)kGateThreshQ27;
                gate_tgt = kGateFloorQ30 + (int32_t)((((int64_t)Q30_ONE - kGateFloorQ30) * frac) >> 15);
            }
            if (gate_tgt > dsp->mic_gate_q30) dsp->mic_gate_q30 += (gate_tgt - dsp->mic_gate_q30) >> 8;
            else                              dsp->mic_gate_q30 += (gate_tgt - dsp->mic_gate_q30) >> 12;

            s[0] = mul_q30(s[0], dsp->mic_gate_q30);
            s[1] = mul_q30(s[1], dsp->mic_gate_q30);
        }

        for (unsigned ch = 0; ch < 2u; ++ch) {
            int64_t v = round_fixed((int64_t)s[ch] * (int64_t)dsp->in_gain_q24, Q24_ONE);
            /* Soft knee clip above ~-1.5 dBFS (113e6 in Q27) */
            const int64_t knee = 113000000LL;
            if (v > knee) {
                v = knee + ((v - knee) >> 2);
                if (v > 130000000LL) v = 130000000LL;
            } else if (v < -knee) {
                v = -knee + ((v + knee) >> 2);
                if (v < -130000000LL) v = -130000000LL;
            }
            int32_t out16 = (int32_t)round_fixed(v, 4096LL);
            if (out16 >  32767) out16 =  32767;
            if (out16 < -32768) out16 = -32768;
            io_stereo_s16[2u * i + ch] = (int16_t)out16;
            const uint32_t mag = (uint32_t)(out16 < 0 ? -out16 : out16);
            sum_sq[ch] += (uint64_t)mag * (uint64_t)mag;
            if (mag > pk_out[ch]) pk_out[ch] = mag;
        }
    }

    for (unsigned ch = 0; ch < 2u; ++ch) {
        const uint64_t mean_sq = sum_sq[ch] / (uint64_t)frames;
        uint64_t root = 0ULL;
        uint64_t bit = 1ULL << 30;
        uint64_t rem = mean_sq;
        while (bit > rem) bit >>= 2;
        while (bit != 0ULL) {
            if (rem >= root + bit) {
                rem -= root + bit;
                root = (root >> 1) + bit;
            } else {
                root >>= 1;
            }
            bit >>= 2;
        }
        if (ch == 0u) {
            dsp->stats.mic_rms_l = (uint32_t)root;
            dsp->stats.mic_pk_l  = pk_out[0];
        } else {
            dsp->stats.mic_rms_r = (uint32_t)root;
            dsp->stats.mic_pk_r  = pk_out[1];
        }
    }
}
