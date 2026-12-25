#pragma once
/*
 * Винчестер контроллера СМК-512: IDE (только PIO, одно устройство - ведущее).
 * Регистры 0177740..0177757, данные на шине БК инвертированы.
 * Образ - файл на SD-карте: .hdi (512 байт заголовка IDENTIFY) или сырой .img.
 */
#include <stdint.h>
#include <stdbool.h>

#define SMK_IDE_ADR      0177740
#define SMK_IDE_ADR_LAST 0177757

static inline bool is_smk_ide_adr(uint32_t adr) {
    return adr >= SMK_IDE_ADR && adr <= SMK_IDE_ADR_LAST;
}

// Номер жёсткого диска в менеджере, следом за FDD0..FDD3
#define HDD_DRIVE_NUM 4

bool     smk_ide_mount(const char* path); // false - файл не открылся или мал
void     smk_ide_reset(void);             // подключает \BK\hdd0.hdi (.img), если образа ещё нет
// Нечётные 0177741 и 0177743 - отдельные регистры 3F7 и 3F6 и при словном обращении
uint16_t smk_ide_read(uint16_t adr);
void     smk_ide_write(uint16_t adr, uint16_t data);
