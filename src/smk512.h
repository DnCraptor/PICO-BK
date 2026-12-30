#pragma once
/*
 * СМК-512 (АльтПро): ДОЗУ до 512 КБ, ПЗУ v2.05, КНГМД и винчестер (IDE).
 *
 * Карта памяти строится из сегментов по 4 КБ, поэтому она целиком ложится на
 * Device_Data.MemPages[8..15]; отдельно хранится только маска записи.
 * ДОЗУ живёт в QSPI PSRAM (см. butter_psram.c). Без PSRAM доступен только
 * вариант БК-0010 + СМК на 64 КБ: он целиком помещается в страницы RAM[],
 * которые в режиме БК-0010 не используются.
 */
#include <pico.h>
#include <stdint.h>
#include <stdbool.h>
#include "config_em.h"

#if PICO_RP2040
#define SMK512 0
#define BK_MODES_COUNT 5
#else
#define SMK512 1
#define BK_MODES_COUNT 7
#endif

#if SMK512

// С этого адреса в страницах СМК начинаются регистры
#define SMK_IO_ADR 0177000

enum {
    SMK_IO_READ_OR    = 1, // Sys, All: выше 0177000 читается память OR регистр
    SMK_IO_WRITE_BOTH = 2  // Hlt10, Hlt11: выше 0177000 запись и в ОЗУ, и в регистр
};

typedef struct smk_state {
    uint8_t  active;    // карта памяти построена диспетчером СМК
    uint16_t mode;      // подключённый режим, биты 0160
    uint16_t bank;      // подключённая страница, биты 02015
    uint16_t ext_codes; // биты 014 последней записи в 0177130
    uint16_t wr_mask;   // бит n - сегмент n*010000 доступен по записи
    uint8_t  io_flags;  // SMK_IO_*
    uint8_t  strobe;    // записан код 06, следующая запись переключит режим
} smk_state_t;

extern smk_state_t smk_state;

// Таблицы тактов рассчитаны на медленное динамическое ОЗУ БК. Обращение к памяти СМК и к регистрам
// короче, разница копится за команду и вычитается в её конце. Значения для ОЗУ и регистров подобраны
// по демо GoodApple: его цикл воспроизведения рассчитан по тактам и с ними даёт 22,7 кГц, как и требует
// темп музыки. Для ПЗУ это оценка: демо из него не исполняется.
#define SMK_FAST_RAM 7
#define SMK_FAST_ROM 4
#define SMK_FAST_REG 9

extern uint8_t  smk_page_fast[16]; // выигрыш на одно обращение к сегменту, тактов
extern uint32_t smk_fast_ticks;    // накоплено за текущую команду

static inline void smk_count_access(uint32_t adr) {
    smk_fast_ticks += adr >= SMK_IO_ADR ? SMK_FAST_REG : smk_page_fast[adr >> 12];
}

static inline bool smk_page_writable(unsigned page) {
    return smk_state.wr_mask & (1u << page);
}

bool     smk_mode_available(bk_mode_t mode);
bool     smk_rom_connected(void);   // ПЗУ на 0160000 (нужно перехвату дисковода)
void     smk_reset(void);           // включить СМК или сбросить: режим Sys, страница 0
void     smk_disable(void);
void     smk_apply_map(void);       // пересобрать MemPages[8..15]
void     smk_write_ctl(uint16_t w); // запись в 0177130
void     smk_prepare_for_bin(void); // обычная карта памяти для .BIN из менеджера
void     smk_set_boot_floppy(bool on); // true - при сбросе грузиться с A:, false - сначала с жёсткого диска
void     smk_start_cpu(void);       // начальные PC и R5

// ДОЗУ для снимков состояния
uint8_t* smk_ram(void);
uint32_t smk_ram_size(void);        // 0, если ДОЗУ уже лежит в RAM[]

#else

static inline bool smk_mode_available(bk_mode_t mode) { return (unsigned)mode < BK_MODES_COUNT; }

#endif
