#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef enum BK_MODE {
    BK_FDD,
    BK_0010,
    BK_0010_01,
    BK_0011M_FDD,
    BK_0011M,
    // только RP2350; новые режимы добавлять в конец: номер хранится в bk.conf и снимках
    BK_0010_SMK,
    BK_0011M_SMK
} bk_mode_t;

static inline bool is_bk0011_config(bk_mode_t mode) {
    return mode == BK_0011M_FDD || mode == BK_0011M || mode == BK_0011M_SMK;
}
static inline uint_fast32_t bk_cpu_freq(bk_mode_t mode) {
    return is_bk0011_config(mode) ? 4000000 : 3000000;
}

typedef enum bk_color_mode {
    BK_COLOR_BW = 0,
    BK_COLOR_RGB = 1,
    BK_COLOR_GRAY = 2
} bk_color_mode_t;

typedef struct config_em {
    bool is_covox_on;
    bool is_AY_on;
    uint8_t color_mode; // BK_COLOR_*; keep 1-byte snapshot layout
    bk_mode_t bk0010mode;
    int8_t snd_volume;
    uint8_t graphics_pallette_idx;
    uint8_t shift_y;
    uint16_t graphics_buffer_height;
    size_t v_buff_offset;
    uint_fast32_t cpu_freq; // 3'000'000 for BK0010, 4'000'000 for BK0011M
    uint_fast32_t T;
    uint_fast16_t CodeAndFlags;
    uint_fast16_t Key;
    uint_fast32_t LastKey;
    uint_fast8_t  RunState;
    uint_fast16_t PrevCAF;
    uint8_t manager_pallette_idx;
    bool is_128_48;
    uint8_t dvi_mode;
    bool is_8x8;
} config_em_t;

extern volatile config_em_t g_conf;
extern volatile bool is_dendy_joystick;
extern volatile bool is_kbd_joystick;
