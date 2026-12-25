#pragma once

#include "inttypes.h"
#include "stdbool.h"

#define PIO_VGA (pio0)
#define VGA_DMA_IRQ (DMA_IRQ_0)

enum graphics_mode_t {
    TEXTMODE_80x30,
    TEXTMODE_,
    BK_256x256x2,
    BK_512x256x1,
};

extern volatile bool manager_started;
extern volatile uint16_t true_covox;
extern volatile uint16_t az_covox_L;
extern volatile uint16_t az_covox_R;
extern volatile uint16_t covox_mix;

extern int pallete_mask;
extern uint8_t font_height;
extern uint8_t font_shift;
extern uint32_t font_mask;

void graphics_inc_palleter_offset();

void graphics_init();

void graphics_set_buffer(uint8_t *buffer, uint16_t width, uint16_t height);
uint8_t *get_graphics_buffer(int y);
enum graphics_mode_t get_graphics_mode();
extern bool SELECT_VGA;
extern unsigned int text_buffer_width;
extern unsigned int text_buffer_height;

void graphics_set_offset(int x, int y);

void graphics_shift_screen(uint16_t Word);

enum graphics_mode_t graphics_set_mode(enum graphics_mode_t mode);

void graphics_set_flashmode(bool flash_line, bool flash_frame);

void graphics_set_bgcolor(uint32_t color888);

void clrScr(uint8_t color);

void draw_text(char *string, int x, int y, uint8_t color, uint8_t bgcolor);
void draw_shadow(int x, int y, int w, int h, uint8_t color, uint8_t bgcolor);

void logMsg(char * msg);

void set_start_debug_line(int _start_debug_line);

bool save_video_ram();

bool restore_video_ram();

void graphics_set_page(uint8_t* buffer, uint8_t pallette_idx);

void graphics_set_pallette_idx(uint8_t pallette_idx);

// Палитра каждой видимой строки БК: на БК-0011М её меняют посреди кадра.
// Драйверы берут палитру отсюда, а не из g_conf.graphics_pallette_idx.
#define BK_SCREEN_LINES 256
extern uint8_t bk_line_palette[BK_SCREEN_LINES];
// Луч дошёл до строки line: все строки выше неё закрепляются за текущей палитрой
void graphics_beam_to_line(unsigned int line);
// Луч прошёл все видимые строки кадра
void graphics_beam_frame(void);
