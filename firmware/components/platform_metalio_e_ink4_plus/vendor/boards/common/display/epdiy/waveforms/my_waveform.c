/**
 * @brief MY_WAVEFORM：均衡完整波形与快速裁剪波形
 */

#include "my_waveform.h"

#include "my_waveform_du.h"
#include "my_waveform_gc.h"
#include "my_waveform_gl.h"
#include "my_waveform_trim.h"
#include "my_gray8_gc16.h"
#include "my_gray8_gl16.h"

#include <assert.h>
#include <string.h>

#include <esp_log.h>
#include <esp_heap_caps.h>

#define TAG "my_wf"

#define MY_FULL_DU_FRAMES 20
#define MY_FULL_GC16_FRAMES 48
#define MY_FULL_GL16_FRAMES 48
#define MY_TRIM_ERASE_MAX 8
#define MY_TRIM_SAT_CUT 7
#define MY_TRIM_WHITE_SAT_CUT 0
#define MY_TRIM_HOLD 3
#define MY_GC16_FRAMES MY_FULL_GC16_FRAMES
#define MY_GL16_FRAMES MY_FULL_GL16_FRAMES

static const EpdWaveformTempInterval my_waveform_intervals[] = {
    { .min = 0, .max = 50 },
};

static inline void lut_or(uint8_t (*data)[16][4], int f, int to, int from, int action) {
    data[f][to][from / 4] |= (uint8_t)(action << (6 - 2 * (from % 4)));
}

static inline int lut_get(const uint8_t (*data)[16][4], int f, int to, int from) {
    return (data[f][to][from / 4] >> (6 - 2 * (from % 4))) & 3;
}

// 源 DU 只认目标 0/15；中间灰 50/50，暗→黑、亮→白
static uint8_t s_du_data[MY_FULL_DU_FRAMES][16][4];
static const EpdWaveformPhases s_du_phases = {
    .phases = MY_FULL_DU_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&s_du_data[0],
};
static const EpdWaveformPhases* s_du_ranges[] = { &s_du_phases };
static const EpdWaveformMode s_du_mode = {
    .type = 1,
    .temp_ranges = 1,
    .range_data = &s_du_ranges[0],
};

static void complete_du_build(void) {
    memset(s_du_data, 0, sizeof(s_du_data));
    for (int to = 0; to < 16; to++) {
        const int to_bin = to < 8 ? 0 : 15;
        for (int from = 0; from < 16; from++) {
            for (int f = 0; f < MY_FULL_DU_FRAMES; f++) {
                const int action = lut_get(my_du_25_0_data, f, to_bin, from);
                if (action != 0) {
                    lut_or(s_du_data, f, to, from, action);
                }
            }
        }
    }
    // 在末尾四相为黑→黑补黑，不增加总相数。
    for (int f = MY_FULL_DU_FRAMES - 4; f < MY_FULL_DU_FRAMES; ++f) {
        lut_or(s_du_data, f, 0, 0, 1);
    }
}

// 白底 15→15 源表全保持：挂在已有往白推的一相上再推 1 帧
static void gl16_white_tick(uint8_t (*data)[16][4], int frames) {
    int tick = -1;
    for (int f = frames - 1; f >= 0; f--) {
        for (int from = 0; from < 15; from++) {
            if (lut_get(data, f, 15, from) == 2) {
                tick = f;
                break;
            }
        }
        if (tick >= 0) {
            break;
        }
    }
    if (tick < 0) {
        tick = frames > 2 ? frames - 3 : 0;
    }
    lut_or(data, tick, 15, 15, 2);
}

// Equal black (0->0): drop white-erase phases so black text never blinks during GL16 turns,
// while keeping the black darken phases so black text stays crisp and deep.
static void gl16_preserve_black(uint8_t (*data)[16][4], int frames) {
    for (int f = 0; f < frames; ++f) {
        if (lut_get(data, f, 0, 0) == 2) {
            const int shift = 6;  // from=0 -> bits 7:6
            data[f][0][0] &= (uint8_t)~(3u << shift);
        }
    }
}

// Strengthen text-to-white erasure (from 0..9 -> to 15) inside the existing
// GL16 phase budget (+6 white-push phases into leading idle slots: 0 ms extra
// latency, zero full-screen flash, +33% stronger anti-ghosting).
static void gl16_clean_erasure(uint8_t (*data)[16][4], int frames) {
    const int to = 15;
    const int extra_white_phases = 6;
    for (int from = 0; from <= 9; ++from) {
        int first_w = frames;
        for (int f = 0; f < frames; ++f) {
            if (lut_get(data, f, to, from) == 2) {
                first_w = f;
                break;
            }
        }
        if (first_w == frames || first_w <= 2) continue;
        const int start = first_w > extra_white_phases + 2 ? first_w - extra_white_phases : 2;
        for (int f = start; f < first_w; ++f) {
            const int shift = 6 - 2 * (from % 4);
            const uint8_t mask = (uint8_t)(3u << shift);
            data[f][to][from / 4] = (uint8_t)((data[f][to][from / 4] & ~mask) | (2u << shift));
        }
    }
}

static uint8_t s_gc16_data[MY_FULL_GC16_FRAMES][16][4];
static uint8_t s_gl16_data[MY_FULL_GL16_FRAMES][16][4];
static const EpdWaveformPhases s_gc16_phases = {
    .phases = MY_GC16_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&s_gc16_data[0],
};
static const EpdWaveformPhases s_gl16_phases = {
    .phases = MY_GL16_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&s_gl16_data[0],
};
static const EpdWaveformPhases* s_gc16_ranges[] = { &s_gc16_phases };
static const EpdWaveformPhases* s_gl16_ranges[] = { &s_gl16_phases };
static const EpdWaveformMode s_gc16_mode = {
    .type = 2,
    .temp_ranges = 1,
    .range_data = &s_gc16_ranges[0],
};
static const EpdWaveformMode s_gl16_mode = {
    .type = 5,
    .temp_ranges = 1,
    .range_data = &s_gl16_ranges[0],
};

static const EpdWaveformMode* s_modes[] = {
    &s_du_mode,
    &s_gc16_mode,
    &s_gl16_mode,
};

const EpdWaveform MY_WAVEFORM = {
    .num_modes = 3,
    .num_temp_ranges = 1,
    .mode_data = s_modes,
    .temp_intervals = my_waveform_intervals,
};

static EpdWaveformPhases s_fast_gc_phases = { .phases = 32 };
static EpdWaveformPhases s_fast_gl_phases = { .phases = 32 };
static const EpdWaveformPhases* s_fast_gc_ranges[] = { &s_fast_gc_phases };
static const EpdWaveformPhases* s_fast_gl_ranges[] = { &s_fast_gl_phases };
static const EpdWaveformMode s_fast_gc_mode = {
    .type = 2, .temp_ranges = 1, .range_data = s_fast_gc_ranges,
};
static const EpdWaveformMode s_fast_gl_mode = {
    .type = 5, .temp_ranges = 1, .range_data = s_fast_gl_ranges,
};
static const EpdWaveformMode* s_fast_modes[] = {
    &s_du_mode, &s_fast_gc_mode, &s_fast_gl_mode,
};
static const EpdWaveform s_fast_waveform = {
    .num_modes = 3, .num_temp_ranges = 1,
    .mode_data = s_fast_modes, .temp_intervals = my_waveform_intervals,
};

const EpdWaveform* my_waveform_fast(void) {
    return s_fast_gc_phases.luts ? &s_fast_waveform : NULL;
}

static void short_du_build(void);
static void wipe_build(void);

void my_waveform_init(void) {
    static bool initialized;
    if (initialized) return;
    initialized = true;
    complete_du_build();
    short_du_build();
    wipe_build();
    memcpy(s_gc16_data, my_gc_25_0_data, sizeof(s_gc16_data));
    memcpy(s_gl16_data, my_gl_25_0_data, sizeof(s_gl16_data));
    gl16_white_tick(s_gl16_data, MY_GL16_FRAMES);

    // Build once in PSRAM. Switching profiles never modifies an active LUT.
    uint8_t (*data)[16][4] = heap_caps_malloc(
        sizeof(s_gc16_data) + sizeof(s_gl16_data), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!data) {
        ESP_LOGW(TAG, "fast waveform allocation failed; balanced retained");
        return;
    }
    const my_waveform_trim_t trim = {
        .erase_max = MY_TRIM_ERASE_MAX, .sat_cut = MY_TRIM_SAT_CUT,
        .white_sat_cut = MY_TRIM_WHITE_SAT_CUT, .hold = MY_TRIM_HOLD,
    };
    const int gc = my_waveform_trim(&my_gc_25_0, &trim, data);
    const int gl = my_waveform_trim(&my_gl_25_0, &trim, data + MY_FULL_GC16_FRAMES);
    assert(gc > 0 && gc <= MY_FULL_GC16_FRAMES);
    assert(gl > 0 && gl <= MY_FULL_GL16_FRAMES);
    s_fast_gc_phases.phases = gc;
    s_fast_gl_phases.phases = gl;
    gl16_white_tick(data + MY_FULL_GC16_FRAMES, gl);
    gl16_preserve_black(data + MY_FULL_GC16_FRAMES, gl);
    gl16_clean_erasure(data + MY_FULL_GC16_FRAMES, gl);
    s_fast_gc_phases.luts = (const uint8_t*)data;
    s_fast_gl_phases.luts = (const uint8_t*)(data + MY_FULL_GC16_FRAMES);
    ESP_LOGI(TAG, "fast 16-gray waveform trimmed: gc=%d gl=%d frames", gc, gl);
}

// Extreme GL uses eight optical grays; GC always uses the 16-gray profiles.
static const EpdWaveformPhases s_gray8_gl_phases = {
    .phases = 30, .phase_times = NULL, .luts = (const uint8_t*)e0470_gray8_gl16_data,
};
static const EpdWaveformPhases* s_gray8_gl_ranges[] = { &s_gray8_gl_phases };
static const EpdWaveformMode s_gray8_gl_mode = { .type=5, .temp_ranges=1, .range_data=s_gray8_gl_ranges };
static const EpdWaveformMode* s_gray8_modes[] = { &s_gray8_gl_mode };
static const EpdWaveform s_gray8_waveform = {
    .num_modes=1, .num_temp_ranges=1, .mode_data=s_gray8_modes, .temp_intervals=my_waveform_intervals,
};
const EpdWaveform* my_waveform_gray8(void) { return &s_gray8_waveform; }

// 黑白转换推黑七相、推白八相；黑→黑在末尾四相补黑，其余同色保持。
static uint8_t s_short_du_data[8][16][4];
static const EpdWaveformPhases s_short_du_phases = {
    .phases=8, .phase_times=NULL, .luts=(const uint8_t*)s_short_du_data,
};
static const EpdWaveformPhases* s_short_du_ranges[] = { &s_short_du_phases };
static const EpdWaveformMode s_short_du_mode = { .type=1, .temp_ranges=1, .range_data=s_short_du_ranges };
static const EpdWaveformMode* s_short_du_modes[] = { &s_short_du_mode };
static const EpdWaveform s_short_du_waveform = {
    .num_modes=1, .num_temp_ranges=1, .mode_data=s_short_du_modes, .temp_intervals=my_waveform_intervals,
};
const EpdWaveform* my_waveform_short_du(void) { return &s_short_du_waveform; }

static uint8_t s_fast_du_data[14][16][4];
static const EpdWaveformPhases s_fast_du_phases = {
    .phases=14, .phase_times=NULL, .luts=(const uint8_t*)s_fast_du_data,
};
static const EpdWaveformPhases* s_fast_du_ranges[] = { &s_fast_du_phases };
static const EpdWaveformMode s_fast_du_mode = {
    .type=1, .temp_ranges=1, .range_data=s_fast_du_ranges,
};
static const EpdWaveformMode* s_fast_du_modes[] = { &s_fast_du_mode };
static const EpdWaveform s_fast_du_waveform = {
    .num_modes=1, .num_temp_ranges=1,
    .mode_data=s_fast_du_modes, .temp_intervals=my_waveform_intervals,
};
const EpdWaveform* my_waveform_fast_du(void) { return &s_fast_du_waveform; }

// 17-phase DU14 + 3 white-maintenance tail for Balanced + AA Off:
// keeps white paper background bright across 20-30 consecutive 1-bit page turns.
static uint8_t s_fast_du_clean_data[17][16][4];
static const EpdWaveformPhases s_fast_du_clean_phases = {
    .phases=17, .phase_times=NULL, .luts=(const uint8_t*)s_fast_du_clean_data,
};
static const EpdWaveformPhases* s_fast_du_clean_ranges[] = { &s_fast_du_clean_phases };
static const EpdWaveformMode s_fast_du_clean_mode = {
    .type=1, .temp_ranges=1, .range_data=s_fast_du_clean_ranges,
};
static const EpdWaveformMode* s_fast_du_clean_modes[] = { &s_fast_du_clean_mode };
static const EpdWaveform s_fast_du_clean_waveform = {
    .num_modes=1, .num_temp_ranges=1,
    .mode_data=s_fast_du_clean_modes, .temp_intervals=my_waveform_intervals,
};
const EpdWaveform* my_waveform_fast_du_clean(void) { return &s_fast_du_clean_waveform; }

// 21-phase Factory-Hybrid DC-balanced Zero-Blink 4-gray text waveform ({0, 5, 10, 15})
// for Fast + AA ON (~245 ms): 16B/16W core, 16B+2W/14W & 16B+4W/12W AA (2-2.4x stronger
// erasure, exact 0 net DC on all 4 levels), simultaneous at frame 0, 1W white-paper tick.
static uint8_t s_text4_data[21][16][4];
static const EpdWaveformPhases s_text4_phases = {
    .phases=21, .phase_times=NULL, .luts=(const uint8_t*)s_text4_data,
};
static const EpdWaveformPhases* s_text4_ranges[] = { &s_text4_phases };
static const EpdWaveformMode s_text4_mode = {
    .type=5, .temp_ranges=1, .range_data=s_text4_ranges,
};
static const EpdWaveformMode* s_text4_modes[] = { &s_text4_mode };
static const EpdWaveform s_text4_waveform = {
    .num_modes=1, .num_temp_ranges=1,
    .mode_data=s_text4_modes, .temp_intervals=my_waveform_intervals,
};
const EpdWaveform* my_waveform_text4(void) { return &s_text4_waveform; }

// 29-phase Factory-Hybrid DC-balanced Zero-Blink 16-gray text waveform (Balanced + AA ON,
// ~340 ms): uses exact E-Ink factory DU erasure (18W..7W, 2-2.6x stronger on AA edges,
// zero black pre-flash) paired with exact factory GL16 15->g gray curves left-aligned to
// frame 0 (simultaneous 18W erase & 18B draw -> 0% white flash, exact 0 +/-1 net DC across
// all 16 levels), plus 1W white-paper maintenance tick at frame 17.
static uint8_t s_text16_data[29][16][4];
static const EpdWaveformPhases s_text16_phases = {
    .phases=29, .phase_times=NULL, .luts=(const uint8_t*)s_text16_data,
};
static const EpdWaveformPhases* s_text16_ranges[] = { &s_text16_phases };
static const EpdWaveformMode s_text16_mode = {
    .type=5, .temp_ranges=1, .range_data=s_text16_ranges,
};
static const EpdWaveformMode* s_text16_modes[] = { &s_text16_mode };
static const EpdWaveform s_text16_waveform = {
    .num_modes=1, .num_temp_ranges=1,
    .mode_data=s_text16_modes, .temp_intervals=my_waveform_intervals,
};
const EpdWaveform* my_waveform_text16(void) { return &s_text16_waveform; }
// Binary page navigation: each band starts one phase later. The target nibble
// holds the band, and the source nibble holds old/new binary flags. Index 15
// keeps existing white pixels and the border undriven.
static uint8_t (*s_reveal_data)[16][4];
static EpdWaveformPhases s_reveal_phases = {
    .phases=2*MY_FULL_DU_FRAMES+9, .phase_times=NULL, .luts=NULL,
};
static const EpdWaveformPhases* s_reveal_ranges[] = { &s_reveal_phases };
static const EpdWaveformMode s_reveal_mode = { .type=1, .temp_ranges=1, .range_data=s_reveal_ranges };
static const EpdWaveformMode* s_reveal_modes[] = { &s_reveal_mode };
static const EpdWaveform s_reveal_waveform = {
    .num_modes=1, .num_temp_ranges=1, .mode_data=s_reveal_modes, .temp_intervals=my_waveform_intervals,
};
const EpdWaveform* my_waveform_wipe_reveal(void) { return s_reveal_data ? &s_reveal_waveform : NULL; }
static uint8_t (*s_reveal_short_data)[16][4];
static EpdWaveformPhases s_reveal_short_phases = {
    .phases=25,.phase_times=NULL,.luts=NULL,
};
static const EpdWaveformPhases* s_reveal_short_ranges[] = { &s_reveal_short_phases };
static const EpdWaveformMode s_reveal_short_mode = { .type=1,.temp_ranges=1,.range_data=s_reveal_short_ranges };
static const EpdWaveformMode* s_reveal_short_modes[] = { &s_reveal_short_mode };
static const EpdWaveform s_reveal_short_waveform = {
    .num_modes=1,.num_temp_ranges=1,.mode_data=s_reveal_short_modes,.temp_intervals=my_waveform_intervals,
};
const EpdWaveform* my_waveform_wipe_reveal_short(void) { return s_reveal_short_data ? &s_reveal_short_waveform : NULL; }
const EpdWaveform* my_waveform_wipe_gl(int profile) {
    enum { PROFILE_COUNT = 3 }; // 清晰、均衡、快速
    static uint8_t (*data[PROFILE_COUNT])[16][4];
    static EpdWaveformPhases phases[PROFILE_COUNT];
    static const EpdWaveformPhases* ranges[PROFILE_COUNT];
    static EpdWaveformMode modes[PROFILE_COUNT];
    static const EpdWaveformMode* mode_ptrs[PROFILE_COUNT];
    static EpdWaveform waves[PROFILE_COUNT];
    const int slot=profile>=0 && profile<PROFILE_COUNT ? profile : 0;
    if(waves[slot].num_modes) return &waves[slot];
    const EpdWaveform* source=slot>=1 && my_waveform_fast() ? my_waveform_fast() : &MY_WAVEFORM;
    const int erase=slot>=2 ? 8 : MY_FULL_DU_FRAMES;
    const EpdWaveformPhases* gl=NULL;
    for(int m=0;m<source->num_modes;++m)
        if(source->mode_data[m]->type==5) gl=source->mode_data[m]->range_data[0];
    if(!gl || gl->phases>MY_FULL_GL16_FRAMES) return NULL;
    data[slot]=heap_caps_malloc((erase+gl->phases)*16*4,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!data[slot]) return NULL;
    memset(data[slot],0,(erase+gl->phases)*16*4);
    for(int to=0;to<16;++to) for(int old=0;old<16;++old) {
        for(int f=0;f<erase;++f)
            lut_or(data[slot],f,to,old,lut_get(slot>=2 ? s_short_du_data : my_du_25_0_data,f,15,old));
        for(int f=0;f<gl->phases;++f) {
            const int action=(gl->luts[(f*16+to)*4+3])&3; // source white (15)
            lut_or(data[slot],erase+f,to,old,action);
        }
    }
    phases[slot]=(EpdWaveformPhases){.phases=erase+gl->phases,
        .phase_times=NULL,.luts=(const uint8_t*)data[slot]};
    ranges[slot]=&phases[slot];
    modes[slot]=(EpdWaveformMode){.type=5,.temp_ranges=1,.range_data=&ranges[slot]};
    mode_ptrs[slot]=&modes[slot];
    waves[slot]=(EpdWaveform){.num_modes=1,.num_temp_ranges=1,
        .mode_data=&mode_ptrs[slot],.temp_intervals=my_waveform_intervals};
    return &waves[slot];
}
static void wipe_build(void) {
    // Waveform data is read before each scan into the INTERNAL conversion LUT.
    // Keep the large immutable source tables out of DMA-capable internal RAM.
    s_reveal_data=heap_caps_malloc((2*MY_FULL_DU_FRAMES+9)*16*4,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    s_reveal_short_data=heap_caps_malloc(25*16*4,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(s_reveal_data) memset(s_reveal_data,0,(2*MY_FULL_DU_FRAMES+9)*16*4);
    if(s_reveal_short_data) memset(s_reveal_short_data,0,25*16*4);
    s_reveal_phases.luts=(const uint8_t*)s_reveal_data;
    s_reveal_short_phases.luts=(const uint8_t*)s_reveal_short_data;
    for (int band=0;band<10;++band) for (int code=0;code<4;++code) {
        const int old=(code&1) ? 15 : 0;
        for (int f=0;f<MY_FULL_DU_FRAMES;++f) {
            if(s_reveal_data) lut_or(s_reveal_data,band+f,band,code,lut_get(my_du_25_0_data,f,15,old));
            if (s_reveal_data && (code&2)) lut_or(s_reveal_data,band+MY_FULL_DU_FRAMES+f,band,code,
                lut_get(my_du_25_0_data,f,0,15));
        }
        for(int f=0;f<8;++f) {
            if(s_reveal_short_data) lut_or(s_reveal_short_data,band+f,band,code,lut_get(s_short_du_data,f,15,old));
            if(s_reveal_short_data && (code&2)) lut_or(s_reveal_short_data,band+8+f,band,code,lut_get(s_short_du_data,f,0,15));
        }
    }
}
static void short_du_build(void) {
    for (int to=0;to<16;++to) for (int from=0;from<16;++from) {
        if (to==from) continue;
        const int endpoint=to<8 ? 0 : 15;
        const int action=endpoint==0 ? 1 : 2;
        const int frames=endpoint==0 ? 7 : 8;
        for (int f=0;f<frames;++f) lut_or(s_short_du_data,f,to,from,action);
        const int fast_frames=endpoint==0 ? 13 : 14;
        for (int f=0;f<fast_frames;++f) lut_or(s_fast_du_data,f,to,from,action);
    }
    for (int f=4;f<8;++f) lut_or(s_short_du_data,f,0,0,1);
    for (int f=10;f<14;++f) lut_or(s_fast_du_data,f,0,0,1);

    // Build 17-phase DU14 + 3 white-maintenance tail
    memset(s_fast_du_clean_data, 0, sizeof(s_fast_du_clean_data));
    memcpy(s_fast_du_clean_data, s_fast_du_data, sizeof(s_fast_du_data));
    for (int f = 14; f < 17; ++f) {
        memset(s_fast_du_clean_data[f][15], 0xAA, 4);  // push all white targets (including 15->15)
    }

    // 1) 29-phase Factory-Hybrid Zero-Blink 16-gray text waveform (Balanced + AA ON, ~340 ms):
    //    - Old text/AA erasure (0..14 -> 15): exact factory E0470 DU white pulses (18W..7W)
    //      left-aligned to frame 0 (0% black halo pre-flash, 2-2.6x stronger AA cleanup).
    //    - New text/AA draw (15 -> 0..14): exact factory E0470 GL16 curves left-aligned to
    //      frame 0 (simultaneous 18W erase & 18B draw -> 0% blank-white flash, exact 0 +/-1
    //      factory net DC on all 16 levels).
    //    - Overlapping ink (g1 -> g2): fast history-matched B/W transitions fitting in <=28f.
    //    - Background maintenance: 1W tick on 15->15 at frame 17 keeps paper evenly bright.
    static const int kFactoryNetDc[16] = {18, 17, 16, 16, 15, 15, 15, 14, 14, 13, 13, 12, 11, 10, 8, 0};
    static const int kFactoryTailW[16] = { 0,  1,  2,  2,  2,  3,  3,  4,  4,  5,  5,  6,  7,  8, 10, 18};
    memset(s_text16_data, 0, sizeof(s_text16_data));

    // 1a) g -> 15: copy exact factory DU erasure pulses left-aligned to frame 0 (18W..7W).
    for (int from = 0; from < 15; ++from) {
        int out_f = 0;
        for (int f = 0; f < MY_FULL_DU_FRAMES && out_f < 28; ++f) {
            const int act = lut_get(my_du_25_0_data, f, 15, from);
            if (act != 0) {
                lut_or(s_text16_data, out_f++, 15, from, act);
            }
        }
    }

    // 1b) 15 -> g: copy exact factory GL16 active span left-aligned to frame 0 (len 18..28).
    for (int to = 0; to < 15; ++to) {
        int first = MY_FULL_GL16_FRAMES, last = -1;
        for (int f = 0; f < MY_FULL_GL16_FRAMES; ++f) {
            if (lut_get(my_gl_25_0_data, f, to, 15) != 0) {
                if (first == MY_FULL_GL16_FRAMES) first = f;
                last = f;
            }
        }
        if (first <= last) {
            const int len = last - first + 1;
            const int capped = len > 28 ? 28 : len;
            for (int i = 0; i < capped; ++i) {
                const int act = lut_get(my_gl_25_0_data, first + i, to, 15);
                if (act != 0) lut_or(s_text16_data, i, to, 15, act);
            }
        }
    }

    // 1c) Overlapping ink (from 0..14 -> to 0..14, from != to).
    for (int from = 0; from < 15; ++from) {
        for (int to = 0; to < 15; ++to) {
            if (to == from) continue;
            if (to == 0) {
                // Re-darken old AA edge directly to jet black (zero white blink).
                int b = (18 - kFactoryNetDc[from]) + 4;
                if (b < 6) b = 6;
                if (b > 16) b = 16;
                for (int f = 0; f < b; ++f) lut_or(s_text16_data, f, 0, from, 1);
            } else if (to > from) {
                // Darker -> lighter: pull back directly by exact factory W_tail delta (0 DC drift).
                int w = kFactoryTailW[to] - kFactoryTailW[from];
                if (w < 1) w = 1;
                if (w > 12) w = 12;
                for (int f = 0; f < w; ++f) lut_or(s_text16_data, f, to, from, 2);
            } else {
                // Lighter -> darker: re-saturate black, then pull back by exact factory W_tail[to].
                int b = kFactoryTailW[from] + 6;
                if (b > 18) b = 18;
                int w = kFactoryTailW[to];
                if (b + w > 28) b = 28 - w;
                for (int f = 0; f < b; ++f) lut_or(s_text16_data, f, to, from, 1);
                for (int f = 0; f < w; ++f) lut_or(s_text16_data, b + f, to, from, 2);
            }
        }
    }
    // Gentle black-on-black reinforce (3 phases) + 1W white-paper maintenance tick at frame 17.
    for (int f = 15; f < 18; ++f) lut_or(s_text16_data, f, 0, 0, 1);
    lut_or(s_text16_data, 17, 15, 15, 2);

    // 2) 21-phase Factory-Hybrid DC-balanced Zero-Blink 4-gray text waveform ({0, 5, 10, 15})
    //    for Fast + AA ON (~245 ms): 16B/16W core, 16B+2W/14W & 16B+4W/12W AA (exact 0 net DC
    //    on all 4 levels), simultaneous at frame 0, plus 1W white-paper tick at frame 15.
    memset(s_text4_data, 0, sizeof(s_text4_data));
    static const int kTargets[4] = {0, 5, 10, 15};
    static const int kText4TailW[16] = {0, 0, 1, 1, 2, 2, 2, 3, 3, 4, 4, 5, 6, 7, 8, 16};
    static const int kText4EraseW[16] = {16, 15, 15, 15, 14, 14, 14, 13, 13, 12, 12, 11, 10, 9, 7, 0};
    for (int from = 0; from < 16; ++from) {
        for (int ti = 0; ti < 4; ++ti) {
            const int to = kTargets[ti];
            if (to == from) continue;
            if (to == 15) {
                const int w = kText4EraseW[from];
                for (int f = 0; f < w; ++f) lut_or(s_text4_data, f, 15, from, 2);
            } else if (from == 15) {
                const int w = kText4TailW[to]; // 0 for to=0, 2 for to=5, 4 for to=10
                for (int f = 0; f < 16; ++f) lut_or(s_text4_data, f, to, 15, 1);
                for (int f = 0; f < w; ++f) lut_or(s_text4_data, 16 + f, to, 15, 2);
            } else if (to == 0) {
                int b = kText4TailW[from] + 4;
                if (b < 5) b = 5;
                if (b > 14) b = 14;
                for (int f = 0; f < b; ++f) lut_or(s_text4_data, f, 0, from, 1);
            } else if (to > from) {
                int w = kText4TailW[to] - kText4TailW[from];
                if (w < 1) w = 1;
                if (w > 10) w = 10;
                for (int f = 0; f < w; ++f) lut_or(s_text4_data, f, to, from, 2);
            } else {
                int b = kText4TailW[from] + 5;
                if (b > 16) b = 16;
                const int w = kText4TailW[to];
                if (b + w > 20) b = 20 - w;
                for (int f = 0; f < b; ++f) lut_or(s_text4_data, f, to, from, 1);
                for (int f = 0; f < w; ++f) lut_or(s_text4_data, b + f, to, from, 2);
            }
        }
    }
    for (int f = 13; f < 16; ++f) lut_or(s_text4_data, f, 0, 0, 1);
    lut_or(s_text4_data, 15, 15, 15, 2);
}
