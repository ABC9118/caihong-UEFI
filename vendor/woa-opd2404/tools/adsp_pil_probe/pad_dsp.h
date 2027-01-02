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
/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* OPD2404 6-speaker (4x woofer + 2x tweeter AW88261) + dual-mic integer DSP engine.
 * Pure 64-bit Q27/Q30/Q31 fixed-point C99 — zero floating-point / NEON instructions
 * so it is safe to run directly in the XNU kernel audio pump thread and deterministically
 * unit-testable on the Linux host.
 */
#ifndef TB710_PAD_DSP_H
#define TB710_PAD_DSP_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PAD_DSP_PRESET_OFF    = 0, /* Raw 6-speaker passthrough (A/B baseline) */
    PAD_DSP_PRESET_FLAT   = 1, /* Studio reference: LR4 2-way crossover + subsonic HPF + limiter only */
    PAD_DSP_PRESET_MUSIC  = 2, /* Default: balanced 6-speaker EQ + equal loudness + virtual bass + MBDRC + widening */
    PAD_DSP_PRESET_CINEMA = 3, /* Wide spatial surround + crosstalk cancellation + deep bass + dialogue clarity */
    PAD_DSP_PRESET_VOICE  = 4, /* Night / vocal clarity: 130 Hz HPF + crisp mids + tight dynamic range */
    PAD_DSP_PRESET_COUNT  = 5,
};

enum {
    PAD_DSP_XOVER_1800 = 0,
    PAD_DSP_XOVER_2200 = 1,
    PAD_DSP_XOVER_2400 = 2,
    PAD_DSP_XOVER_2800 = 3, /* Empirically calibrated OPD2404 4W+2T crossover (+8.3 dB smoother vs 2400 Hz) */
    PAD_DSP_XOVER_3200 = 4,
    PAD_DSP_XOVER_COUNT = 5,
};

enum {
    PAD_DSP_SOLO_ALL     = 0,
    PAD_DSP_SOLO_WOOFER  = 1, /* Only 4 woofers (TDM slots 0,1,2,3) */
    PAD_DSP_SOLO_TWEETER = 2, /* Only 2 tweeters (TDM slots 5,6) */
    PAD_DSP_SOLO_LEFT    = 3, /* Only Left speakers (TDM slots 0,2,6) */
    PAD_DSP_SOLO_RIGHT   = 4, /* Only Right speakers (TDM slots 1,3,5) */
};

typedef struct {
    int32_t preset;          /* PAD_DSP_PRESET_* */
    int32_t xover_idx;       /* PAD_DSP_XOVER_* */
    int32_t spatial;         /* -1 = preset default, else 0..100 */
    int32_t bass;            /* -1 = preset default, else 0..100 */
    int32_t loudness;        /* 0 or 1 (volume-adaptive equal-loudness contour) */
    int32_t mbdrc;           /* 0 or 1 (3-band dynamic range compression) */
    int32_t spin_deg;        /* -1 = auto (follow screen rotation), else 0, 90, 180, or 270 */
    int32_t woofer_trim_q4;  /* -96..+96 (-6.0..+6.0 dB in 1/16 dB steps) */
    int32_t tweeter_trim_q4; /* -96..+96 (-6.0..+6.0 dB in 1/16 dB steps) */
    int32_t solo_mask;       /* PAD_DSP_SOLO_* */
    int32_t mic_hpf;         /* 0 or 1 (100 Hz HPF + DC blocker on dual-mic input) */
    int32_t mic_ns;          /* 0 or 1 (gentle -52 dBFS downward expander on dual-mic input) */
} PadAudioDspParams;

typedef struct {
    uint32_t volume_milli;  /* 0..1000 scalar from CoreAudio HAL */
    int32_t  balance_milli; /* -1000 (full L) .. 0 (center) .. +1000 (full R) */
    uint32_t mute;          /* 0 or 1 */
    uint32_t in_gain_milli; /* 0..1000 scalar from CoreAudio HAL (500 = 0 dB, 1000 = +12 dB) */
    uint32_t in_mute;       /* 0 or 1 */
    int32_t  auto_spin_deg; /* 0, 90, 180, or 270 from display rotation when params.spin_deg < 0 */
} PadAudioDspRuntime;

typedef struct {
    uint64_t frames_processed;
    uint64_t clip_saves;
    uint32_t peak_woo_q15; /* 0..32767 */
    uint32_t peak_twt_q15; /* 0..32767 */
    uint32_t mic_rms_l;    /* 0..32767 last period RMS on Left mic (AMIC1) */
    uint32_t mic_rms_r;    /* 0..32767 last period RMS on Right mic (AMIC3) */
    uint32_t mic_pk_l;     /* 0..32767 last period peak on Left mic */
    uint32_t mic_pk_r;     /* 0..32767 last period peak on Right mic */
    uint32_t gr_woo_q8;    /* Peak woofer limiter gain reduction in 1/256 dB */
    uint32_t gr_twt_q8;    /* Peak tweeter limiter gain reduction in 1/256 dB */
    uint32_t cpu_us_last;  /* Filled by caller if desired */
    uint32_t cpu_us_max;
} PadAudioDspStats;

typedef struct {
    int64_t s1, s2;
} PadDspBqState;

typedef struct {
    int32_t env;   /* Q27 envelope */
    int32_t gain;  /* Q30 smoothed gain */
} PadDspDynState;

#define PAD_DSP_XTC_DELAY 10u /* 10 samples @ 48 kHz = 0.208 ms (~7.1 cm acoustic delta) */

typedef struct {
    PadAudioDspParams params;
    PadAudioDspStats stats;

    /* Smoothed master/balance gains (Q30, 1.0 = 1<<30) */
    int32_t gain_l_q30;
    int32_t gain_r_q30;
    int32_t loud_q15; /* 0..32768 smoothed equal-loudness intensity */
    int32_t in_gain_q24; /* Q24 smoothed mic input gain (1.0 = 1<<24) */
    uint32_t initialized;
    uint8_t gain_primed;
    uint8_t in_gain_primed;

    /* 5-band parametric EQ (L/R) */
    PadDspBqState eq[2][5];

    /* LR4 active crossover at xover_idx (L/R, LP x2 and HP x2) */
    PadDspBqState xover_lp[2][2];
    PadDspBqState xover_hp[2][2];

    /* Subsonic 4th-order Butterworth HPF @ 75 Hz on woofer path (L/R x2) */
    PadDspBqState subsonic[2][2];

    /* Virtual bass extractor (mono LPF 115 + HPF 45 -> soft harmonics -> BPF 165) */
    PadDspBqState vbass_lp;
    PadDspBqState vbass_hp;
    PadDspBqState vbass_harm_bp;

    /* LR4 Low/Mid split @ 250 Hz on woofer path for independent 3-band MBDRC (L/R) */
    PadDspBqState split_lp[2][2];
    PadDspBqState split_hp[2][2];

    /* Crosstalk cancellation BPF + short interaural delay lines */
    PadDspBqState xtc_bp[2];
    int32_t xtc_ring[2][PAD_DSP_XTC_DELAY];
    uint32_t xtc_pos;

    /* 3-band MBDRC + per-driver brickwall protection limiters */
    PadDspDynState drc_low;
    PadDspDynState drc_mid;
    PadDspDynState drc_high;
    PadDspDynState lim_woo;
    PadDspDynState lim_twt;

    /* Dual-mic capture conditioning (L/R DC blocker + 100 Hz HPF + smooth gate) */
    PadDspBqState mic_hpf[2];
    int64_t mic_dc_x[2];
    int64_t mic_dc_y[2];
    int32_t mic_env;
    int32_t mic_gate_q30;
} PadAudioDsp;

void pad_audio_dsp_init(PadAudioDsp *dsp);
void pad_audio_dsp_reset_filters(PadAudioDsp *dsp);
void pad_audio_dsp_reset_mic(PadAudioDsp *dsp);
void pad_audio_dsp_default_params(PadAudioDspParams *p);
void pad_audio_dsp_set_params(PadAudioDsp *dsp, const PadAudioDspParams *p);
uint32_t pad_audio_dsp_xover_hz(int32_t xover_idx);
const char *pad_audio_dsp_preset_name(int32_t preset);

/* Convert macOS scalar volume [0..1000] to Q30 linear gain using -56 dB perceptual curve. */
int32_t pad_audio_dsp_volume_gain_q30(uint32_t volume_milli);

/* Process one block of stereo Q28 input samples (interleaved L,R where 1.0 == 1<<28)
 * directly into 8-slot 32-bit Secondary TDM Q31 output frames (480 frames x 8 slots). */
void pad_audio_dsp_process_speaker(PadAudioDsp *dsp,
                                   const int32_t *in_stereo_q28,
                                   int32_t *out_tdm8_q31,
                                   uint32_t frames,
                                   const PadAudioDspRuntime *rt,
                                   int fade_in,
                                   int fade_out);

/* Process one block of stereo 16-bit dual-mic capture samples in-place. */
void pad_audio_dsp_process_mic(PadAudioDsp *dsp,
                               int16_t *io_stereo_s16,
                               uint32_t frames,
                               const PadAudioDspRuntime *rt);

#ifdef __cplusplus
}
#endif

#endif /* TB710_PAD_DSP_H */
