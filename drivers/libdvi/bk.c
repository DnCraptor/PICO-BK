#include "dvi.h"
#include "dvi_timing.h"
#include "common_dvi_pin_configs.h"
#include "tmds_encode.h"

#include <pico/sem.h>
#include <hardware/clocks.h>
#if !PICO_RP2040
    #include <hardware/structs/qmi.h>
    #include <hardware/vreg.h>
#endif
#include <hardware/structs/bus_ctrl.h>

#include "config_em.h"
#include "emulator.h"
#include "vga.h"
#include "butter_psram.h"

#define DVI_TIMING0 dvi_timing_720x576p_50hz
#define DVI_TIMING dvi_timing_800x600p_60hz
#define DVI_TIMING2 dvi_timing_1024x768p_60hz_custom

#define MAX_FRAME_WIDTH 1024

uint32_t FRAME_WIDTH = 720;
uint32_t FRAME_HEIGHT = 576;
extern uint8_t DVI_VERTICAL_REPEAT;

#define DWORDS_PER_PLANE (FRAME_WIDTH / DVI_SYMBOLS_PER_WORD)
#define BYTES_PER_PLANE (DWORDS_PER_PLANE * 4)
#define BLACK 0x7fd00
uint32_t __aligned(4) blank[MAX_FRAME_WIDTH / DVI_SYMBOLS_PER_WORD * 3];
semaphore_t vga_start_semaphore;

struct dvi_inst dvi0;

extern uint64_t tmds_2bpp_table_bk_b[16];   // только 01 - пиксель
extern uint64_t tmds_2bpp_table_bk_g[16];   // только 10 - пиксель
extern uint64_t tmds_2bpp_table_bk_r[16];   // только 11 - пиксель
extern uint64_t tmds_2bpp_table_bk_any[16]; // пиксель 01, 10 и 11, 00 - нет пикселя
extern uint64_t tmds_2bpp_table_bk_n11[16]; // пиксель только 01 и 10, 00 и 11 - нет пикселя
extern uint64_t tmds_2bpp_table_bk_n10[16]; // пиксель только 01 и 11, 00 и 10 - нет пикселя
extern uint64_t tmds_2bpp_table_bk_n01[16]; // пиксель только 10 и 11, 00 и 01 - нет пикселя
extern uint64_t tmds_2bpp_table_bk_noc[16]; // нет пикселя во всех кейсах
extern uint64_t tmds_2bpp_table_bk_2br[16]; // вариант с "честной" двухбиткой
extern uint64_t tmds_2bpp_table_bk_2bb[16]; // вариант с "честной" двухбиткой: 00 - чёрный, но 01 - светлее, чем 10, а 11 - самый светлый

typedef struct tmds_2bpp_tables_bk_s {
    uint64_t* b;
    uint64_t* g;
    uint64_t* r;
} tmds_2bpp_tables_bk_t;

// Palette selectors stay in SRAM as in the last better-performing layout.
static tmds_2bpp_tables_bk_t tmds_2bpp_tables_bk[16] = {
    { tmds_2bpp_table_bk_b  , tmds_2bpp_table_bk_g  , tmds_2bpp_table_bk_r   }, //  0 чёрный-синий-зелёный-красный
    { tmds_2bpp_table_bk_g  , tmds_2bpp_table_bk_b  , tmds_2bpp_table_bk_any }, //  1 чёрный-жёлтый-пурпур-красный
    { tmds_2bpp_table_bk_b  , tmds_2bpp_table_bk_n11, tmds_2bpp_table_bk_r   }, //  2 чёрный-циан-синий-пурпур
    { tmds_2bpp_table_bk_b  , tmds_2bpp_table_bk_any, tmds_2bpp_table_bk_r   }, //  3 чёрный-зелёный-циан-жёлтый
    { tmds_2bpp_table_bk_any, tmds_2bpp_table_bk_n01, tmds_2bpp_table_bk_n10 }, //  4 чёрный-пурпур-циан-белый
    { tmds_2bpp_table_bk_any, tmds_2bpp_table_bk_any, tmds_2bpp_table_bk_any }, //  5 чёрный-белый-белый-белый
    { tmds_2bpp_table_bk_noc, tmds_2bpp_table_bk_noc, tmds_2bpp_table_bk_2bb }, //  6 чёрный-кирпич-тёмный_кирпич-красный
    { tmds_2bpp_table_bk_noc, tmds_2bpp_table_bk_2bb, tmds_2bpp_table_bk_2bb }, //  7
    { tmds_2bpp_table_bk_2bb, tmds_2bpp_table_bk_noc, tmds_2bpp_table_bk_2bb }, //  8
    { tmds_2bpp_table_bk_g  , tmds_2bpp_table_bk_b  , tmds_2bpp_table_bk_n01 }, //  9 - todo
    { tmds_2bpp_table_bk_g  , tmds_2bpp_table_bk_2br, tmds_2bpp_table_bk_n01 }, // 10 - todo
    { tmds_2bpp_table_bk_b  , tmds_2bpp_table_bk_g  , tmds_2bpp_table_bk_n01 }, // 11 чёрный-cyan-yellow-red
    { tmds_2bpp_table_bk_r  , tmds_2bpp_table_bk_n01, tmds_2bpp_table_bk_b   }, // 12 чёрный-red-green-cyan
    { tmds_2bpp_table_bk_n10, tmds_2bpp_table_bk_any, tmds_2bpp_table_bk_n01 }, // 13 чёрный-cyan-yellow-white
    { tmds_2bpp_table_bk_b  , tmds_2bpp_table_bk_any, tmds_2bpp_table_bk_n10 }, // 14 чёрный-yellow-green-white
    { tmds_2bpp_table_bk_n10, tmds_2bpp_table_bk_any, tmds_2bpp_table_bk_r   }, // 15 чёрный-cyan-green-white
};

extern uint32_t tmds_2bpp_table_bk_1024_b[4];   // только 01 - пиксель
extern uint32_t tmds_2bpp_table_bk_1024_g[4];   // только 10 - пиксель
extern uint32_t tmds_2bpp_table_bk_1024_r[4];   // только 11 - пиксель
extern uint32_t tmds_2bpp_table_bk_1024_any[4]; // пиксель 01, 10 и 11, 00 - нет пикселя
extern uint32_t tmds_2bpp_table_bk_1024_n11[4]; // пиксель только 01 и 10, 00 и 11 - нет пикселя
extern uint32_t tmds_2bpp_table_bk_1024_n10[4]; // пиксель только 01 и 11, 00 и 10 - нет пикселя
extern uint32_t tmds_2bpp_table_bk_1024_n01[4]; // пиксель только 10 и 11, 00 и 01 - нет пикселя
extern uint32_t tmds_2bpp_table_bk_1024_noc[4]; // нет пикселя во всех кейсах
extern uint32_t tmds_2bpp_table_bk_1024_2br[4]; // вариант с "честной" двухбиткой
extern uint32_t tmds_2bpp_table_bk_1024_2bb[4]; // вариант с "честной" двухбиткой: 00 - чёрный, но 01 - светлее, чем 10, а 11 - самый светлый

typedef struct tmds_2bpp_tables_bk_1024_s {
    uint32_t* b;
    uint32_t* g;
    uint32_t* r;
} tmds_2bpp_tables_bk_1024_t;

static tmds_2bpp_tables_bk_1024_t tmds_2bpp_tables_1024_bk[16] = {
    { tmds_2bpp_table_bk_1024_b  , tmds_2bpp_table_bk_1024_g  , tmds_2bpp_table_bk_1024_r   }, //  0 чёрный-синий-зелёный-красный
    { tmds_2bpp_table_bk_1024_g  , tmds_2bpp_table_bk_1024_b  , tmds_2bpp_table_bk_1024_any }, //  1 чёрный-жёлтый-пурпур-красный
    { tmds_2bpp_table_bk_1024_b  , tmds_2bpp_table_bk_1024_n11, tmds_2bpp_table_bk_1024_r   }, //  2 чёрный-циан-синий-пурпур
    { tmds_2bpp_table_bk_1024_b  , tmds_2bpp_table_bk_1024_any, tmds_2bpp_table_bk_1024_r   }, //  3 чёрный-зелёный-циан-жёлтый
    { tmds_2bpp_table_bk_1024_any, tmds_2bpp_table_bk_1024_n01, tmds_2bpp_table_bk_1024_n10 }, //  4 чёрный-пурпур-циан-белый
    { tmds_2bpp_table_bk_1024_any, tmds_2bpp_table_bk_1024_any, tmds_2bpp_table_bk_1024_any }, //  5 чёрный-белый-белый-белый
    { tmds_2bpp_table_bk_1024_noc, tmds_2bpp_table_bk_1024_noc, tmds_2bpp_table_bk_1024_2bb }, //  6 чёрный-кирпич-тёмный_кирпич-красный
    { tmds_2bpp_table_bk_1024_noc, tmds_2bpp_table_bk_1024_2bb, tmds_2bpp_table_bk_1024_2bb }, //  7
    { tmds_2bpp_table_bk_1024_2bb, tmds_2bpp_table_bk_1024_noc, tmds_2bpp_table_bk_1024_2bb }, //  8
    { tmds_2bpp_table_bk_1024_g  , tmds_2bpp_table_bk_1024_b  , tmds_2bpp_table_bk_1024_n01 }, //  9 - todo
    { tmds_2bpp_table_bk_1024_g  , tmds_2bpp_table_bk_1024_2br, tmds_2bpp_table_bk_1024_n01 }, // 10 - todo
    { tmds_2bpp_table_bk_1024_b  , tmds_2bpp_table_bk_1024_g  , tmds_2bpp_table_bk_1024_n01 }, // 11 чёрный-cyan-yellow-red
    { tmds_2bpp_table_bk_1024_r  , tmds_2bpp_table_bk_1024_n01, tmds_2bpp_table_bk_1024_b   }, // 12 чёрный-red-green-cyan
    { tmds_2bpp_table_bk_1024_n10, tmds_2bpp_table_bk_1024_any, tmds_2bpp_table_bk_1024_n01 }, // 13 чёрный-cyan-yellow-white
    { tmds_2bpp_table_bk_1024_b  , tmds_2bpp_table_bk_1024_any, tmds_2bpp_table_bk_1024_n10 }, // 14 чёрный-yellow-green-white
    { tmds_2bpp_table_bk_1024_n10, tmds_2bpp_table_bk_1024_any, tmds_2bpp_table_bk_1024_r   }, // 15 чёрный-cyan-green-white
};

// Precomputed TMDS tables: no per-frame preparation on the rendering core.
#include "bk_gray_palette.h"

#define tmds_encode_2bpp_bk_800_b(t) tmds_encode_2bpp_bk_800(bk_page, tmdsbuf, t)
#define tmds_encode_2bpp_bk_800_g(t) tmds_encode_2bpp_bk_800(bk_page, tmdsbuf + DWORDS_PER_PLANE, t)
#define tmds_encode_2bpp_bk_800_r(t) tmds_encode_2bpp_bk_800(bk_page, tmdsbuf + 2 * DWORDS_PER_PLANE, t)

#define tmds_encode_2bpp_bk_720_b(t) tmds_encode_2bpp_bk_720(bk_page, tmdsbuf, t)
#define tmds_encode_2bpp_bk_720_g(t) tmds_encode_2bpp_bk_720(bk_page, tmdsbuf + DWORDS_PER_PLANE, t)
#define tmds_encode_2bpp_bk_720_r(t) tmds_encode_2bpp_bk_720(bk_page, tmdsbuf + 2 * DWORDS_PER_PLANE, t)

#define tmds_encode_2bpp_bk_1024_b(t) tmds_encode_2bpp_bk_1024(bk_page, tmdsbuf, t)
#define tmds_encode_2bpp_bk_1024_g(t) tmds_encode_2bpp_bk_1024(bk_page, tmdsbuf + DWORDS_PER_PLANE, t)
#define tmds_encode_2bpp_bk_1024_r(t) tmds_encode_2bpp_bk_1024(bk_page, tmdsbuf + 2 * DWORDS_PER_PLANE, t)

struct dvi_inst dvi0;

static void __not_in_flash() flash_timings2() {
    uint khz = dvi0.timing->bit_clk_khz;
#if !PICO_RP2040
    if (khz >= 400000) {
        if (khz >= 500000) {
            vreg_set_voltage(VREG_VOLTAGE_1_60);
        } else {
            vreg_set_voltage(VREG_VOLTAGE_1_50);
        }
    }
	const uint max_flash_freq = 66 * 1000000;
	const uint clock_hz = khz * 1000;
	int divisor = (clock_hz + max_flash_freq - 1) / max_flash_freq;
	if (divisor == 1 && clock_hz > 100000000) {
		divisor = 2;
	}
	int rxdelay = divisor;
	if (clock_hz / divisor > 100000000) {
		rxdelay += 1;
	}
	qmi_hw->m[0].timing = 0x60007000 |
						rxdelay << QMI_M0_TIMING_RXDELAY_LSB |
						divisor << QMI_M0_TIMING_CLKDIV_LSB;
	butter_psram_set_timing(khz);
#endif
    sleep_ms(100);
	set_sys_clock_khz(khz, true);
}

static void __not_in_flash() dvi_init_bk() {
    if (g_conf.dvi_mode == 0) {
        FRAME_WIDTH = 720;
        FRAME_HEIGHT = 576 / 2;
        dvi0.timing = &DVI_TIMING0;
        DVI_VERTICAL_REPEAT = 2;
        flash_timings2();
#if PICO_RP2350
    } else if (g_conf.dvi_mode == 2) {
        FRAME_WIDTH = 1024;
        FRAME_HEIGHT = (768 / 3);
        dvi0.timing = &DVI_TIMING2;
        DVI_VERTICAL_REPEAT = 3;
        flash_timings2();
#endif
    } else {
        FRAME_WIDTH = 800;
        FRAME_HEIGHT = 300;
        DVI_VERTICAL_REPEAT = 2;
        dvi0.timing = &DVI_TIMING;
        flash_timings2();
    }
    dvi0.ser_cfg = DVI_DEFAULT_SERIAL_CONFIG;
}

#define AUDIO_BUFFER_SIZE   256
audio_sample_t      audio_buffer[AUDIO_BUFFER_SIZE];
struct repeating_timer audio_timer;

// Called from AY_timer_callback on core 0 at 44100 Hz — one sample per call.
// Writes directly into the DVI audio ring; no separate timer needed.
void __not_in_flash_func(push_audio_sample)(int16_t l, int16_t r) {
	while(true) {
        if (get_write_size(&dvi0.audio_ring, false) == 0) return;
        audio_sample_t *p = get_write_pointer(&dvi0.audio_ring);
        p->channels[0] = l;
        p->channels[1] = r;
        increase_write_pointer(&dvi0.audio_ring, 1);
    }
}

static inline void memcpy32(uint32_t* target, const uint32_t* src, const size_t cnt) {
    for (size_t i = 0; i < cnt; ++i) {
        *target++ = *src++;
    }
}

// GrS scanline encoder: independent hot path, no per-line mode test.
static uint32_t* __not_in_flash_func(dvi_on_core1_720x576_gray)(uint32_t *tmdsbuf, const uint64_t *b, uint height) {
    for (uint y = 0; y < height; ++y) {
        register uint32_t* bk_page = (uint32_t*)get_graphics_buffer(y);
        queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
        tmds_encode_2bpp_bk_720_b(b);
        memcpy32(tmdsbuf + DWORDS_PER_PLANE, tmdsbuf, DWORDS_PER_PLANE);
        memcpy32(tmdsbuf + 2 * DWORDS_PER_PLANE, tmdsbuf, DWORDS_PER_PLANE);
        queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
    }
    return tmdsbuf;
}

static void __not_in_flash_func(dvi_on_core1_720x576)() {
    uint32_t *tmdsbuf = 0;
    sem_acquire_blocking(&vga_start_semaphore);
    while (true) {
        register enum graphics_mode_t gmode = get_graphics_mode();
        switch(gmode) {
            case TEXTMODE_: {
                register uint8_t* bk_text = (uint8_t*)TEXT_VIDEO_RAM;
                register uint32_t bytes_per_string = text_buffer_width << 1;
                for (uint y = 0; y < FRAME_HEIGHT; ++y) {
                    register uint32_t glyph_line = y & font_mask;
                    register uint8_t* bk_line = bk_text + (y >> font_shift) * bytes_per_string;
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    if(!bk_text) {
                        memcpy32(tmdsbuf, blank, sizeof(blank) >> 2);
                    } else {
#if PICO_RP2350
                        tmds_encode_64c_b_90(bk_line, tmdsbuf, glyph_line);
                        tmds_encode_64c_g_90(bk_line, tmdsbuf + DWORDS_PER_PLANE, glyph_line);
                        tmds_encode_64c_r_90(bk_line, tmdsbuf + DWORDS_PER_PLANE * 2, glyph_line);
#else
                        tmds_encode_64c_b_90(bk_line, tmdsbuf, glyph_line);
                        memcpy32(tmdsbuf + DWORDS_PER_PLANE, tmdsbuf, DWORDS_PER_PLANE);
                        memcpy32(tmdsbuf + DWORDS_PER_PLANE*2, tmdsbuf, DWORDS_PER_PLANE);
#endif
                    }
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                break;
            }
            case BK_256x256x2: {
                uint total_y = 0;
                for (uint y = 0; y < (FRAME_HEIGHT - 256) / 2; ++y, ++total_y) {
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    memcpy32(tmdsbuf, blank, sizeof(blank) >> 2);
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                const uint height = g_conf.graphics_buffer_height;
                if (g_conf.color_mode == BK_COLOR_GRAY) {
                    tmdsbuf = dvi_on_core1_720x576_gray(tmdsbuf,
                        bk_gray_pairs[g_conf.graphics_pallette_idx & 15], height);
                } else {
                    const tmds_2bpp_tables_bk_t* t = &tmds_2bpp_tables_bk[g_conf.graphics_pallette_idx & 15];
                    register const uint64_t* b = t->b;
                    register const uint64_t* g = t->g;
                    register const uint64_t* r = t->r;
                    for (uint y = 0; y < height; ++y) {
                        register uint32_t* bk_page = (uint32_t*)get_graphics_buffer(y);
                        queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                        tmds_encode_2bpp_bk_720_b(b);
                        tmds_encode_2bpp_bk_720_g(g);
                        tmds_encode_2bpp_bk_720_r(r);
                        queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                    }
                }
                total_y += height;
                for (; total_y < FRAME_HEIGHT; ++total_y) {
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    memcpy32(tmdsbuf, blank, sizeof(blank) >> 2);
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                *vsync_ptr = 1;
                break;
            }
            default: { // 512*256
                uint total_y = 0;
                for (uint y = 0; y < (FRAME_HEIGHT - 256) / 2; ++y, ++total_y) {
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    memcpy32(tmdsbuf, blank, sizeof(blank) >> 2);
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                for (uint y = 0; y < g_conf.graphics_buffer_height; ++y, ++total_y) {
                    register uint32_t* bk_page = (uint32_t*)get_graphics_buffer(y);
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    tmds_encode_1bpp_bk_720(bk_page, tmdsbuf, FRAME_WIDTH);
                    memcpy32(tmdsbuf + DWORDS_PER_PLANE, tmdsbuf, BYTES_PER_PLANE >> 2);
                    memcpy32(tmdsbuf + 2 * DWORDS_PER_PLANE, tmdsbuf, BYTES_PER_PLANE >> 2);
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                for (; total_y < FRAME_HEIGHT; ++total_y) {
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    memcpy32(tmdsbuf, blank, sizeof(blank) >> 2);
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                *vsync_ptr = 1;
                break;
            }
        }
    }
}

// GrS scanline encoder: independent hot path, no per-line mode test.
static uint32_t* __not_in_flash_func(dvi_on_core1_800x600_gray)(uint32_t *tmdsbuf, const uint64_t *b, uint height) {
    for (uint y = 0; y < height; ++y) {
        register uint32_t* bk_page = (uint32_t*)get_graphics_buffer(y);
        queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
        tmds_encode_2bpp_bk_800_b(b);
        memcpy32(tmdsbuf + DWORDS_PER_PLANE, tmdsbuf, DWORDS_PER_PLANE);
        memcpy32(tmdsbuf + 2 * DWORDS_PER_PLANE, tmdsbuf, DWORDS_PER_PLANE);
        queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
    }
    return tmdsbuf;
}

static void __not_in_flash_func(dvi_on_core1_800x600)() {
    uint32_t *tmdsbuf = 0;
    sem_acquire_blocking(&vga_start_semaphore);
    while (true) {
        register enum graphics_mode_t gmode = get_graphics_mode();
        switch(gmode) {
            case TEXTMODE_: {
                register uint8_t* bk_text = (uint8_t*)TEXT_VIDEO_RAM;
                register uint32_t bytes_per_string = text_buffer_width << 1;
                for (uint y = 0; y < FRAME_HEIGHT; ++y) {
                    register uint32_t glyph_line = y & font_mask;
                    register uint8_t* bk_line = bk_text + (y >> font_shift) * bytes_per_string;
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    if(!bk_text) {
                        memcpy32(tmdsbuf, blank, sizeof(blank) >> 2);
                    } else {
#if PICO_RP2350
                        tmds_encode_64c_b_100(bk_line, tmdsbuf, glyph_line);
                        tmds_encode_64c_g_100(bk_line, tmdsbuf + DWORDS_PER_PLANE, glyph_line);
                        tmds_encode_64c_r_100(bk_line, tmdsbuf + DWORDS_PER_PLANE * 2, glyph_line);
#else
                        tmds_encode_64c_b_100(bk_line, tmdsbuf, glyph_line);
                        memcpy32(tmdsbuf + DWORDS_PER_PLANE, tmdsbuf, DWORDS_PER_PLANE);
                        memcpy32(tmdsbuf + DWORDS_PER_PLANE*2, tmdsbuf, DWORDS_PER_PLANE);
#endif
                    }
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                break;
            }
            case BK_256x256x2: {
                uint total_y = 0;
                for (uint y = 0; y < (FRAME_HEIGHT - 256) / 2; ++y, ++total_y) {
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    memcpy32(tmdsbuf, blank, sizeof(blank) >> 2);
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                const uint height = g_conf.graphics_buffer_height;
                if (g_conf.color_mode == BK_COLOR_GRAY) {
                    tmdsbuf = dvi_on_core1_800x600_gray(tmdsbuf,
                        bk_gray_pairs[g_conf.graphics_pallette_idx & 15], height);
                } else {
                    const tmds_2bpp_tables_bk_t* t = &tmds_2bpp_tables_bk[g_conf.graphics_pallette_idx & 15];
                    register const uint64_t* b = t->b;
                    register const uint64_t* g = t->g;
                    register const uint64_t* r = t->r;
                    for (uint y = 0; y < height; ++y) {
                        register uint32_t* bk_page = (uint32_t*)get_graphics_buffer(y);
                        queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                        tmds_encode_2bpp_bk_800_b(b);
                        tmds_encode_2bpp_bk_800_g(g);
                        tmds_encode_2bpp_bk_800_r(r);
                        queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                    }
                }
                total_y += height;
                for (; total_y < FRAME_HEIGHT; ++total_y) {
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    memcpy32(tmdsbuf, blank, sizeof(blank) >> 2);
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                *vsync_ptr = 1;
                break;
            }
            default: { // 512*256
                uint total_y = 0;
                for (uint y = 0; y < (FRAME_HEIGHT - 256) / 2; ++y, ++total_y) {
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    memcpy32(tmdsbuf, blank, sizeof(blank) >> 2);
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                for (uint y = 0; y < g_conf.graphics_buffer_height; ++y, ++total_y) {
                    register uint32_t* bk_page = (uint32_t*)get_graphics_buffer(y);
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    tmds_encode_1bpp_bk_800(bk_page, tmdsbuf, FRAME_WIDTH);
                    memcpy32(tmdsbuf + DWORDS_PER_PLANE, tmdsbuf, BYTES_PER_PLANE >> 2);
                    memcpy32(tmdsbuf + 2 * DWORDS_PER_PLANE, tmdsbuf, BYTES_PER_PLANE >> 2);
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                for (; total_y < FRAME_HEIGHT; ++total_y) {
                    queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
                    memcpy32(tmdsbuf, blank, sizeof(blank) >> 2);
                    queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
                }
                *vsync_ptr = 1;
                break;
            }
        }
    }
}

// Fixed-width 1024x768 TMDS plane: no FRAME_WIDTH load/divide per scanline.
// The DVI IRQ repeats each prepared line three times (256 * 3 = 768).
#define BK_1024_PLANE_WORDS (1024u / DVI_SYMBOLS_PER_WORD)

// For this mode the BK screen is exactly 16 KiB, 256 lines of 64 bytes.
// Resolve the scrolling origin once per frame instead of calling the
// modulo/while-based get_graphics_buffer() for each encoded scanline.
typedef struct {
    uint8_t *base;
    uint32_t row;
} bk_1024_cursor_t;

static inline __attribute__((always_inline)) bk_1024_cursor_t bk_1024_cursor_init(void) {
    const uint32_t row = ((uint32_t)g_conf.shift_y - 0330u) & 255u;
    bk_1024_cursor_t c = { get_graphics_buffer(0) - (row << 6), row };
    return c;
}

static inline __attribute__((always_inline)) uint32_t *bk_1024_cursor_next(bk_1024_cursor_t *c) {
    uint32_t *p = (uint32_t *)(c->base + (c->row << 6));
    c->row = (c->row + 1u) & 255u;
    return p;
}

// Immutable after core-0 startup. A single aligned pointer publication
// changes both the frame encoder and all three TMDS palette pointers.
typedef struct dvi_1024_profile_s dvi_1024_profile_t;
typedef void (*dvi_1024_encoder_t)(const dvi_1024_profile_t *);
struct dvi_1024_profile_s {
    dvi_1024_encoder_t encode;
    uint32_t *b;
    uint32_t *g;
    uint32_t *r;
};

static dvi_1024_profile_t dvi_1024_rgb_profiles[16];
static dvi_1024_profile_t dvi_1024_gray_profiles[16];
static dvi_1024_profile_t dvi_1024_text_profile;
static dvi_1024_profile_t dvi_1024_bw_profile;
static const dvi_1024_profile_t *volatile dvi_1024_active_profile;

// Publish only on changes to video mode, palette or RGB/GrS setting.
// This runs on core 0, never from a DMA interrupt or the render loop.
void dvi_1024_select_renderer(enum graphics_mode_t mode) {
    const dvi_1024_profile_t *profile;
    if (mode == TEXTMODE_ || mode == TEXTMODE_80x30) {
        profile = &dvi_1024_text_profile;
    } else if (mode == BK_256x256x2) {
        const uint palette = g_conf.graphics_pallette_idx & 15u;
        profile = (g_conf.color_mode == BK_COLOR_GRAY)
            ? &dvi_1024_gray_profiles[palette]
            : &dvi_1024_rgb_profiles[palette];
    } else {
        profile = &dvi_1024_bw_profile;
    }
    __atomic_store_n(&dvi_1024_active_profile, profile, __ATOMIC_RELEASE);
}

static __attribute__((noinline)) void __not_in_flash_func(dvi_on_core1_1024x768_text)(const dvi_1024_profile_t *profile) {
    (void)profile;
    uint32_t *tmdsbuf;
    register const uint8_t *bk_text = TEXT_VIDEO_RAM; // Static array: never NULL.
    register const uint32_t bytes_per_string = text_buffer_width << 1;
    register const uint32_t glyph_mask = font_mask;
    register const uint32_t glyph_shift = font_shift;
    for (uint y = 0; y < 256u; ++y) {
        register const uint32_t glyph_line = y & glyph_mask;
        register const uint8_t *bk_line = bk_text + (y >> glyph_shift) * bytes_per_string;
        queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
        tmds_encode_64c_b_128(bk_line, tmdsbuf, glyph_line);
        tmds_encode_64c_g_128(bk_line, tmdsbuf + BK_1024_PLANE_WORDS, glyph_line);
        tmds_encode_64c_r_128(bk_line, tmdsbuf + 2 * BK_1024_PLANE_WORDS, glyph_line);
        queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
    }
}

static __attribute__((noinline)) void __not_in_flash_func(dvi_on_core1_1024x768_bw)(const dvi_1024_profile_t *profile) {
    (void)profile;
    uint32_t *tmdsbuf;
    bk_1024_cursor_t cursor = bk_1024_cursor_init();
    // The old 768-iteration loop was feeding three complete frames to a
    // DMA consumer which already performs DVI_VERTICAL_REPEAT == 3.
    for (uint y = 0; y < 256u; ++y) {
        register uint32_t *bk_page = bk_1024_cursor_next(&cursor);
        queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
        tmds_encode_1bpp_bk_1024(bk_page, tmdsbuf, 1024u);
        memcpy32(tmdsbuf + BK_1024_PLANE_WORDS, tmdsbuf, BK_1024_PLANE_WORDS);
        memcpy32(tmdsbuf + 2 * BK_1024_PLANE_WORDS, tmdsbuf, BK_1024_PLANE_WORDS);
        queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
    }
    *vsync_ptr = 1;
}

// In short-screen modes the DVI consumer still needs all 256 lines.
static __attribute__((noinline)) void __not_in_flash_func(dvi_on_core1_1024x768_blank_tail)(uint height) {
    uint32_t *tmdsbuf;
    for (uint y = height; y < 256u; ++y) {
        queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
        memcpy32(tmdsbuf, blank, 3u * BK_1024_PLANE_WORDS);
        queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
    }
}

// RGB and GrS use the identical 2-bpp encoder. Its three tables were
// selected on core 0, so the scanline loop has no mode or palette tests.
static __attribute__((noinline)) void __scratch_x("dvi_on_core1_1024x768_2bpp")
 dvi_on_core1_1024x768_2bpp(const dvi_1024_profile_t *profile) {
    register uint32_t *b = profile->b;
    register uint32_t *g = profile->g;
    register uint32_t *r = profile->r;
    uint32_t *tmdsbuf;
    register const uint height = g_conf.graphics_buffer_height;
    bk_1024_cursor_t cursor = bk_1024_cursor_init();
    for (register uint y = 0; y < height; ++y) {
        register uint32_t *bk_page = bk_1024_cursor_next(&cursor);
        queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
        tmds_encode_2bpp_bk_1024(bk_page, tmdsbuf, b);
        tmds_encode_2bpp_bk_1024(bk_page, tmdsbuf + BK_1024_PLANE_WORDS, g);
        tmds_encode_2bpp_bk_1024(bk_page, tmdsbuf + 2 * BK_1024_PLANE_WORDS, r);
        queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
    }
    dvi_on_core1_1024x768_blank_tail(height);
    *vsync_ptr = 1;
}

// Runs once on core 0, after bk_init_gray_palettes(), before core 1 starts.
void dvi_1024_init_profiles(void) {
    dvi_1024_text_profile.encode = dvi_on_core1_1024x768_text;
    dvi_1024_bw_profile.encode = dvi_on_core1_1024x768_bw;
    for (unsigned i = 0; i < 16; ++i) {
        dvi_1024_profile_t *rgb = &dvi_1024_rgb_profiles[i];
        const tmds_2bpp_tables_bk_1024_t *t = &tmds_2bpp_tables_1024_bk[i];
        rgb->encode = dvi_on_core1_1024x768_2bpp;
        rgb->b = t->b;
        rgb->g = t->g;
        rgb->r = t->r;

        dvi_1024_profile_t *gray = &dvi_1024_gray_profiles[i];
        gray->encode = dvi_on_core1_1024x768_2bpp;
        gray->b = gray->g = gray->r = bk_gray_pixels[i];
    }
    dvi_1024_select_renderer(get_graphics_mode());
}

static void __not_in_flash_func(dvi_on_core1_1024x768)() {
    sem_acquire_blocking(&vga_start_semaphore);
    while (true) {
        const dvi_1024_profile_t *profile =
            __atomic_load_n(&dvi_1024_active_profile, __ATOMIC_ACQUIRE);
        profile->encode(profile);
    }
}

void __not_in_flash_func(dvi_on_core1)() {
    dvi_init_bk();
	for (int i = 0; i < sizeof(blank) / sizeof(blank[0]); ++i) {
		blank[i] = BLACK;
	}
#if defined(ZERO2)
    pio_set_gpio_base(dvi0.ser_cfg.pio, 16);
#endif
    dvi_init(&dvi0, next_striped_spin_lock_num(), next_striped_spin_lock_num());
	hw_set_bits(&bus_ctrl_hw->priority, BUSCTRL_BUS_PRIORITY_PROC1_BITS);
	// HDMI Audio related
#if PICO_RP2350
    if (g_conf.dvi_mode == 2) { // it is impossible to inject audio-ring in 1024*768 (not enough space in blank messages)
    }
    else
#endif
    {
        dvi_get_blank_settings(&dvi0)->top    = 4 * 0;
        dvi_get_blank_settings(&dvi0)->bottom = 4 * 0;
        dvi_audio_sample_buffer_set(&dvi0, audio_buffer, AUDIO_BUFFER_SIZE);
        if (g_conf.dvi_mode == 0) {
            //dvi_set_audio_freq(&dvi0, 44100, 28000, 6272);
            dvi_set_audio_freq(&dvi0, 48000, 27000, 6144);
        } else {
            //dvi_set_audio_freq(&dvi0, 44100, 40000, 6272);
            dvi_set_audio_freq(&dvi0, 48000, 40000, 6144);
        }
    }

    dvi_register_irqs_this_core(&dvi0, DMA_IRQ_1);
    dvi_start(&dvi0);
    if (g_conf.dvi_mode == 0) {
        dvi_on_core1_720x576();
        __unreachable();
    }
#if PICO_RP2350
    if (g_conf.dvi_mode == 2) {
        dvi_on_core1_1024x768();
        __unreachable();
    }
#endif
    dvi_on_core1_800x600();
    __unreachable();
}
