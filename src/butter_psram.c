#include "butter_psram.h"

#if !PICO_RP2040

#include <string.h>
#include <pico/stdlib.h>
#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <hardware/sync.h>
#include <hardware/regs/sysinfo.h>
#include <hardware/structs/qmi.h>
#include <hardware/structs/xip_ctrl.h>

#define BUTTER_PSRAM_MAX_KHZ 133000u
// то же окно CS1, но мимо кэша XIP
#define BUTTER_PSRAM_UNCACHED ((volatile uint32_t*)0x15000000)

uint32_t butter_psram_size = 0;

// Раскладка полей как в murmulator-os2, все величины зависят от системной частоты
static uint32_t __not_in_flash_func(psram_m1_timing)(uint32_t khz) {
    uint32_t divisor = (khz + BUTTER_PSRAM_MAX_KHZ - 1) / BUTTER_PSRAM_MAX_KHZ;
    if (divisor == 1 && khz > 100000) divisor = 2;
    uint32_t rxdelay = divisor;
    if (khz / divisor > 100000) rxdelay += 1;
    // CS не дольше 8 мкс (в единицах по 64 такта), пауза между обращениями не меньше 18 нс
    uint32_t max_select = khz / 8000;
    if (max_select > 63) max_select = 63;
    int32_t min_deselect = (int32_t)((18 * khz + 999999) / 1000000) - (int32_t)(divisor + 1) / 2;
    if (min_deselect < 0) min_deselect = 0;
    return 1u << QMI_M1_TIMING_COOLDOWN_LSB |
           QMI_M1_TIMING_PAGEBREAK_VALUE_1024 << QMI_M1_TIMING_PAGEBREAK_LSB |
           max_select << QMI_M1_TIMING_MAX_SELECT_LSB |
           (uint32_t)min_deselect << QMI_M1_TIMING_MIN_DESELECT_LSB |
           rxdelay << QMI_M1_TIMING_RXDELAY_LSB |
           divisor << QMI_M1_TIMING_CLKDIV_LSB;
}

void __not_in_flash_func(butter_psram_set_timing)(uint32_t khz) {
    if (butter_psram_size) qmi_hw->m[1].timing = psram_m1_timing(khz);
}

static __force_inline void psram_direct_cmd(uint32_t tx) {
    qmi_hw->direct_tx = QMI_DIRECT_TX_NOPUSH_BITS | tx;
    while (!(qmi_hw->direct_csr & QMI_DIRECT_CSR_TXEMPTY_BITS)) {}
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}
    for (volatile int i = 0; i < 50; ++i) {} // пауза между командами и после сброса
}

static void __no_inline_not_in_flash_func(psram_setup)(uint32_t m1_timing) {
    // пока включён прямой режим, обращаться к Flash нельзя - ни отсюда, ни из прерываний
    const uint32_t irq = save_and_disable_interrupts();
    qmi_hw->direct_csr = 30 << QMI_DIRECT_CSR_CLKDIV_LSB |
                         QMI_DIRECT_CSR_EN_BITS |
                         QMI_DIRECT_CSR_AUTO_CS1N_BITS;
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}

    // после перезапуска без снятия питания микросхема остаётся в QPI: вернуть её в SPI
    psram_direct_cmd(QMI_DIRECT_TX_OE_BITS |
                     QMI_DIRECT_TX_IWIDTH_VALUE_Q << QMI_DIRECT_TX_IWIDTH_LSB | 0xF5);
    psram_direct_cmd(0x66); // разрешить сброс
    psram_direct_cmd(0x99); // сброс
    psram_direct_cmd(0x35); // включить QPI

    qmi_hw->m[1].timing = m1_timing;
    qmi_hw->m[1].rfmt =
        QMI_M0_RFMT_PREFIX_WIDTH_VALUE_Q << QMI_M0_RFMT_PREFIX_WIDTH_LSB |
        QMI_M0_RFMT_ADDR_WIDTH_VALUE_Q   << QMI_M0_RFMT_ADDR_WIDTH_LSB |
        QMI_M0_RFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M0_RFMT_SUFFIX_WIDTH_LSB |
        QMI_M0_RFMT_DUMMY_WIDTH_VALUE_Q  << QMI_M0_RFMT_DUMMY_WIDTH_LSB |
        QMI_M0_RFMT_DATA_WIDTH_VALUE_Q   << QMI_M0_RFMT_DATA_WIDTH_LSB |
        QMI_M0_RFMT_PREFIX_LEN_VALUE_8   << QMI_M0_RFMT_PREFIX_LEN_LSB |
        6                                << QMI_M0_RFMT_DUMMY_LEN_LSB;
    qmi_hw->m[1].rcmd = 0xEB;
    qmi_hw->m[1].wfmt =
        QMI_M0_WFMT_PREFIX_WIDTH_VALUE_Q << QMI_M0_WFMT_PREFIX_WIDTH_LSB |
        QMI_M0_WFMT_ADDR_WIDTH_VALUE_Q   << QMI_M0_WFMT_ADDR_WIDTH_LSB |
        QMI_M0_WFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M0_WFMT_SUFFIX_WIDTH_LSB |
        QMI_M0_WFMT_DUMMY_WIDTH_VALUE_Q  << QMI_M0_WFMT_DUMMY_WIDTH_LSB |
        QMI_M0_WFMT_DATA_WIDTH_VALUE_Q   << QMI_M0_WFMT_DATA_WIDTH_LSB |
        QMI_M0_WFMT_PREFIX_LEN_VALUE_8   << QMI_M0_WFMT_PREFIX_LEN_LSB;
    qmi_hw->m[1].wcmd = 0x38;

    qmi_hw->direct_csr = 0;
    restore_interrupts(irq);
    hw_set_bits(&xip_ctrl_hw->ctrl, XIP_CTRL_WRITABLE_M1_BITS);
}

// Микросхемы бывают на 2, 4, 8 и 16 МБ; лишние разряды адреса они игнорируют
static uint32_t psram_detect(void) {
    volatile uint32_t* const mem = BUTTER_PSRAM_UNCACHED;
    mem[0] = 0x5AA5C33C;
    mem[1] = 0xA55A3CC3;
    if (mem[0] != 0x5AA5C33C || mem[1] != 0xA55A3CC3) return 0;
    for (uint32_t size = 1u << 20; size < (16u << 20); size <<= 1) {
        mem[size / 4] = size;
        if (mem[0] != 0x5AA5C33C) return size;
    }
    return 16u << 20;
}

static int psram_cs_pin(void) {
#if defined(BUTTER_PSRAM_GPIO)
    return BUTTER_PSRAM_GPIO;
#elif defined(PICO_PC) || defined(ZERO)
    return -1; // GPIO 19 на этих платах занят видеовыходом или SD-картой
#elif defined(ZERO2)
    return 47;
#else
    const bool rp2350a = *((io_ro_32*)(SYSINFO_BASE + SYSINFO_PACKAGE_SEL_OFFSET)) & 1;
    if (!rp2350a) return 47;
    #if defined(MURM2)
    return 8;
    #else
    return 19;
    #endif
#endif
}

void butter_psram_init(void) {
    const int pin = psram_cs_pin();
    if (pin < 0) return;
    const uint32_t m1_timing = psram_m1_timing(clock_get_hz(clk_sys) / 1000);
    gpio_set_function(pin, GPIO_FUNC_XIP_CS1);
    psram_setup(m1_timing);
    butter_psram_size = psram_detect();
    if (!butter_psram_size) {
        hw_clear_bits(&xip_ctrl_hw->ctrl, XIP_CTRL_WRITABLE_M1_BITS);
        gpio_deinit(pin);
    }
}

#endif
