#pragma once
/*
 * Звук Covox: текущее значение и короткая очередь для режимов с СМК.
 *
 * Чтение сектора винчестера с SD-карты останавливает эмуляцию на доли миллисекунды. Программы,
 * которые играют звук прямо с диска (GoodApple), из-за этого трещат. В режимах с СМК значения
 * Covox складываются в очередь по времени БК, а таймер звука забирает их по настоящему времени
 * с задержкой около 3 мс. За это время эмуляция успевает догнать.
 *
 * Пишет emu_start(), читает AY_timer_callback(). Оба на ядре 0, прерывание только читает,
 * поэтому блокировки не нужны.
 */
#include <stdint.h>
#include <stdbool.h>
#include "smk512.h"
#include "aySoundSoft.h"

#define SOUND_TIMER_US (1000000 / 44100) // период таймера звука

typedef struct { uint16_t l, r; } covox_sample_t; // 0..255

#if SMK512
#define COVOX_QUEUE_SIZE  256   // степень двойки, 1 КБ
#define COVOX_QUEUE_DELAY 128   // с такого заполнения начинается вывод, 2,8 мс
#define COVOX_QUEUE_LAG   10000 // тактов БК, на столько эмуляция может отстать и догнать, 2,5 мс

extern covox_sample_t    covox_queue[COVOX_QUEUE_SIZE];
extern volatile uint16_t covox_queue_wr, covox_queue_rd;
extern volatile bool     covox_queue_on;
#endif

static __force_inline covox_sample_t covox_current(void) {
    const uint32_t l = (uint32_t)az_covox_L + true_covox;
    const uint32_t r = (uint32_t)az_covox_R + true_covox;
    const covox_sample_t s = { (uint16_t)(l > 255 ? 255 : l), (uint16_t)(r > 255 ? 255 : r) };
    return s;
}

// Очередной отсчёт для таймера звука
static __force_inline covox_sample_t covox_next(void) {
    static covox_sample_t last;
#if SMK512
    static bool playing;
    if (covox_queue_on) {
        const uint16_t count = covox_queue_wr - covox_queue_rd;
        if (!count) playing = false; // эмуляция стоит слишком долго: держим последнее значение
        else if (count >= COVOX_QUEUE_DELAY) playing = true;
        if (playing) {
            last = covox_queue[covox_queue_rd % COVOX_QUEUE_SIZE];
            covox_queue_rd = covox_queue_rd + 1;
        }
        return last;
    }
    playing = false;
#endif
    last = covox_current();
    return last;
}
