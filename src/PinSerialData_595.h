#pragma once

#include "hardware/pio.h"


// Murmulator 1.x pins; other boards set their own in CMakeLists.txt
#ifndef LATCH_595_PIN
#define LATCH_595_PIN (26)
#define CLK_595_PIN (27)
#define DATA_595_PIN (28)
#endif
#define CLK_AY_PIN1 (21)
#define CLK_AY_PIN2 (29)

#define TSPIN_MODE_OFF  (0)
#define TSPIN_MODE_GP21 (1)
#define TSPIN_MODE_GP29 (2)
#define TSPIN_MODE_BOTH (3)

void Init_PWM_175(uint8_t tspin_mode);
void Deinit_PWM_175();
// Call after every clk_sys change: AY clock and 74HC595 timing depend on it.
void Recalc_PWM_175(void);

void send_to_595(uint16_t data);

/// HW TurboSound support
extern uint16_t control_bits;
// The emulator and the sound timer share the 595 on the same core. The emulator
// raises the flag for the whole transaction, the timer then waits for its next tick.
extern volatile bool ts_595_busy;
static inline void ts_595_begin(void) { ts_595_busy = true; __compiler_memory_barrier(); }
static inline void ts_595_end(void) { __compiler_memory_barrier(); ts_595_busy = false; }
#define CS_SAA1099	(1<<15)
#define AY_Enable (1<<14)
#define SAVE (1<<13)
#define Beeper (1<<12)
#define CS_AY1 (1<<11)
#define CS_AY0	(1<<10)
#define BDIR (1<<9)
#define BC1 (1<<8)
#define LOW(x) (control_bits &= ~(x))
#define HIGH(x) (control_bits |= (x))
void AY_to595Beep(bool Beep);
