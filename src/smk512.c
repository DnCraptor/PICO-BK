#include "smk512.h"

#if SMK512

#include <string.h>
#include "CPU.h"
#include "CPU_ef.h"
#include "butter_psram.h"
#include "smk_ide.h"
#include "smk512_rom.h"

#define SMK_RAM_SIZE  (512u << 10)

#define SMK_STROBE_MASK 017
#define SMK_STROBE_CODE 06
#define SMK_MODE_MASK   0160
#define SMK_BANK_MASK   02015

// Коды режимов, биты 0160 регистра 0177130
#define SMK_HLT11 0000
#define SMK_ALL   0020
#define SMK_OZU11 0040
#define SMK_STD10 0060
#define SMK_HLT10 0100
#define SMK_OZU10 0120
#define SMK_STD11 0140
#define SMK_SYS   0160

smk_state_t smk_state;
uint8_t  smk_page_fast[16]; // не в smk_state: он целиком пишется в снимок
uint32_t smk_fast_ticks;

// Что подключено в сегмент; 0..7 - сегмент выбранной страницы ДОЗУ
enum { RO = 010, BASE = 020, ROM = 021 };

// Раскладка сегментов 010..017 (0100000..0170000), индекс - код режима >> 4.
// Сверено с эмуляторами GID, bkemu и описанием ALTBIOS.
static const uint8_t smk_map[8][8] = {
    /* Hlt11 */ { BASE,   BASE, BASE, BASE, 4, 5, 6,   7      },
    /* All   */ { 4,      5,    6,    7,    0, 1, 2,   3      },
    /* ОЗУ11 */ { BASE,   BASE, BASE, BASE, 4, 5, 6,   7      },
    /* Std10 */ { BASE,   BASE, 2,    3,    4, 5, ROM, 7      },
    /* Hlt10 */ { 0 | RO, 1,    2,    3,    4, 5, 6,   7      },
    /* ОЗУ10 */ { 0,      1,    2,    3,    4, 5, 6,   7      },
    /* Std11 */ { BASE,   BASE, BASE, BASE, BASE, BASE, ROM, 7 },
    /* Sys   */ { BASE,   BASE, 6,    7,    0, 1, ROM, ROM    },
};

static bool smk_uses_psram(void) {
    return butter_psram_size >= SMK_RAM_SIZE;
}

bool smk_mode_available(bk_mode_t mode) {
    return (unsigned)mode < BK_MODES_COUNT && (mode != BK_0011M_SMK || smk_uses_psram());
}

uint8_t* smk_ram(void) {
    return smk_uses_psram() ? BUTTER_PSRAM_DATA : 0;
}

uint32_t smk_ram_size(void) {
    return smk_uses_psram() ? SMK_RAM_SIZE : 0;
}

// Без PSRAM: 64 КБ в страницах ОЗУ БК-0011М 2, 3, 5 и 6, на БК-0010 они свободны.
// Страница 1 занята копией ПЗУ: в нём записан объём ДОЗУ, его надо поправить.
#define SMK_LOW_ROM ((uint8_t*)CPU_PAGE11_MEM_ADR)

static uintptr_t smk_segment(unsigned seg) {
    if (smk_uses_psram()) return (uintptr_t)BUTTER_PSRAM_DATA + (seg << 12);
    seg &= 017; // старших разрядов страницы у контроллера на 64 КБ нет
    return seg < 8 ? (uintptr_t)CPU_PAGE61_MEM_ADR + (seg << 12)
                   : (uintptr_t)CPU_PAGE21_MEM_ADR + ((seg - 8) << 12);
}

static uintptr_t smk_rom(void) {
    return smk_uses_psram() ? (uintptr_t)smk512 : (uintptr_t)SMK_LOW_ROM;
}

bool smk_rom_connected(void) {
    return Device_Data.MemPages[016] == smk_rom();
}

static bool is_bk_ram(uintptr_t page) {
    return page >= (uintptr_t)RAM && page < (uintptr_t)RAM + RAM_SIZE;
}

void smk_apply_map(void) {
    const bool is_11m = g_conf.bk0010mode == BK_0011M_SMK;
    const uint8_t* map = smk_map[smk_state.mode >> 4];
    const unsigned bank =
        (smk_state.bank & 02000 ? 0010 : 0) +
        (smk_state.bank & 04    ? 0020 : 0) +
        (smk_state.bank & 010   ? 0040 : 0) +
        (smk_state.bank & 01    ? 0100 : 0);
    uintptr_t* pages = Device_Data.MemPages;

    // то, что без СМК видно с адреса 0100000
    if (is_11m) {
        cpu_select_11_page(Device_Data.SysRegs.Wr1Reg177716); // сегменты 4..013
        pages[014] = (uintptr_t)CPU_PAGE121_MEM_ADR;
        pages[015] = (uintptr_t)CPU_PAGE122_MEM_ADR;
        if (smk_state.mode == SMK_SYS || smk_state.mode == SMK_STD10)
            pages[010] = pages[011] = 0; // окно 1 отключено
    } else {
        pages[010] = (uintptr_t)CPU_PAGE161_MEM_ADR;
        pages[011] = (uintptr_t)CPU_PAGE162_MEM_ADR;
        pages[012] = pages[013] = pages[014] = pages[015] = 0;
    }

    uint16_t wr_mask = 0x00FF; // ниже 0100000 всегда ОЗУ БК
    for (unsigned i = 0; i < 8; ++i) {
        const unsigned page = 010 + i;
        smk_page_fast[page] = map[i] == BASE ? 0 : map[i] == ROM ? SMK_FAST_ROM : SMK_FAST_RAM;
        switch (map[i]) {
            case BASE:
                if (is_bk_ram(pages[page])) wr_mask |= 1u << page;
                break;
            case ROM:
                pages[page] = smk_rom();
                break;
            default:
                pages[page] = smk_segment(bank + (map[i] & 7));
                if (!(map[i] & RO)) wr_mask |= 1u << page;
                break;
        }
    }
    smk_state.wr_mask = wr_mask;
    smk_state.io_flags =
        smk_state.mode == SMK_SYS   || smk_state.mode == SMK_ALL   ? SMK_IO_READ_OR :
        smk_state.mode == SMK_HLT10 || smk_state.mode == SMK_HLT11 ? SMK_IO_WRITE_BOTH : 0;
}

void smk_reset(void) {
    static bool ram_cleared = false;
    if (!smk_uses_psram()) {
        memcpy(SMK_LOW_ROM, smk512, sizeof(smk512));
        SMK_LOW_ROM[07777] = 0374; // 64 КБ, см. ALTBIOS, приложение 4
    } else if (!ram_cleared) {
        // только после включения: сброс содержимое ДОЗУ не трогает
        memset(BUTTER_PSRAM_DATA, 0, SMK_RAM_SIZE);
        ram_cleared = true;
    }
    smk_state.active = 1;
    smk_state.strobe = 0;
    smk_state.ext_codes = 0;
    smk_state.bank = 0;
    smk_state.mode = SMK_SYS;
    smk_apply_map();
    smk_ide_reset();
}

void smk_disable(void) {
    smk_state.active = 0;
}

// Режим меняется двумя записями: код 06 в младшей тетраде, затем новые режим и страница
void smk_write_ctl(uint16_t w) {
    smk_state.ext_codes = w & 014;
    if ((w & SMK_STROBE_MASK) == SMK_STROBE_CODE) {
        smk_state.strobe = 1;
    } else if (smk_state.strobe) {
        smk_state.strobe = 0;
        smk_state.mode = w & SMK_MODE_MASK;
        smk_state.bank = w & SMK_BANK_MASK;
        smk_apply_map();
    }
}

void smk_prepare_for_bin(void) {
    smk_state.mode = g_conf.bk0010mode == BK_0011M_SMK ? SMK_STD11 : SMK_STD10;
    smk_apply_map();
}

// При сбросе ПЗУ видно и на месте регистров, чтение 0177716 даёт его слово OR регистр
static uint16_t smk_start_address(void) {
    return (Device_Data.SysRegs.RdReg177716 | smk512[07716] | (smk512[07717] << 8)) & 0177400;
}

// Сюда ПЗУ v2.05 приходит со стартового адреса 0166400, обнулив R5. В R5 код клавиши,
// нажатой при включении: 0 - автозагрузка (винчестер, затем A: и B:), 'A' - только с A:
#define SMK_ROM_BOOT_ADR 0166360

static bool boot_floppy = false;

void smk_set_boot_floppy(bool on) {
    boot_floppy = on;
}

void smk_start_cpu(void) {
    Device_Data.CPU_State.r [5] = boot_floppy ? 'A' : 0;
    Device_Data.CPU_State.r [7] = boot_floppy ? SMK_ROM_BOOT_ADR : smk_start_address();
}

#endif
