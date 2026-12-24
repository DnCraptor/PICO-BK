#pragma once
/*
 * QSPI PSRAM на QMI CS1 (RP2350): видна процессору как обычная память через XIP.
 * Вывод CS1 зависит от платы, его можно задать явно: BUTTER_PSRAM_GPIO=<n>.
 */
#include <pico.h>
#include <stdint.h>

#if !PICO_RP2040

#ifdef __cplusplus
extern "C" {
#endif

#define BUTTER_PSRAM_DATA ((uint8_t*)0x11000000)

extern uint32_t butter_psram_size; // 0 - микросхемы нет

// Вызывать до запуска второго ядра: на время инициализации XIP недоступен
void butter_psram_init(void);
// Пересчитать тайминги, вызывать перед сменой системной частоты
void butter_psram_set_timing(uint32_t khz);

#ifdef __cplusplus
}
#endif

#endif
