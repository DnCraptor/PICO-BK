#include "smk512.h"

#if SMK512

#include <string.h>
#include <strings.h>
#include <hardware/gpio.h>
#include "ff.h"
#include "emulator.h"
#include "manager.h"
#include "smk_ide.h"

#define SECTOR_SIZE  512u
#define SECTOR_WORDS (SECTOR_SIZE / 2)
#define MULTIPLE_MAX 16

enum { SR_ERR = 0x01, SR_DRQ = 0x08, SR_DSC = 0x10, SR_DWF = 0x20, SR_DRDY = 0x40, SR_BSY = 0x80 };
enum { ER_ABRT = 0x04, ER_IDNF = 0x10, ER_UNC = 0x40 };
enum { DH_HEAD = 0x0F, DH_SLAVE = 0x10, DH_LBA = 0x40 };
enum { CR_SRST = 0x04 };

typedef enum { XFER_NONE, XFER_IDENTIFY, XFER_READ, XFER_WRITE, XFER_BAD } xfer_t;

// Своего секторного буфера нет: слова идут через буфер FIL, как у дисководов в disk.c
static FIL   hdd_file;
static DWORD hdd_clusters[10]; // карта кластеров для быстрого поиска, до 4 фрагментов

static struct {
    bool     mounted;
    uint16_t header;            // размер заголовка образа, байт
    uint32_t total;             // секторов в образе
    uint16_t cyls;              // геометрия образа
    uint8_t  heads, sects;
    uint8_t  cur_heads, cur_sects; // геометрия, заданная командой 0x91

    uint8_t  error, count, sector, cyl_lo, cyl_hi, drive_head, status, control;
    uint8_t  multiple;
    xfer_t   xfer;
    uint16_t left;              // осталось секторов, включая текущий
    uint16_t pos;               // слово внутри сектора
} ide;

static bool image_seek(uint32_t sector, uint32_t offset) {
    return f_lseek(&hdd_file, (FSIZE_t)sector * SECTOR_SIZE + ide.header + offset) == FR_OK;
}

static bool image_word_rd(uint16_t* w) {
    UINT br;
    return f_read(&hdd_file, w, 2, &br) == FR_OK && br == 2;
}

static bool image_word_wr(uint16_t w) {
    UINT bw;
    return f_write(&hdd_file, &w, 2, &bw) == FR_OK && bw == 2;
}

static uint16_t image_word_at(uint32_t sector, uint32_t offset) {
    uint16_t w = 0;
    if (!image_seek(sector, offset) || !image_word_rd(&w)) return 0;
    return w;
}

static bool set_geometry(uint32_t cyls, uint32_t heads, uint32_t sects) {
    if (!cyls || cyls > 0xFFFF || !heads || heads > 16 || !sects || sects > 255) return false;
    ide.cyls = cyls;
    ide.heads = heads;
    ide.sects = sects;
    return true;
}

// Таблица разделов АльтПро в секторе 7: слова инвертированы, заполняется от конца к началу
static bool altpro_geometry(void) {
    #define PT_WORD(offset) ((uint16_t)~image_word_at(7, (offset)))
    if (ide.total < 8) return false;
    const unsigned disks = PT_WORD(0770) & 0xFF;
    if (disks > 125) return false;
    unsigned offset = 0770 - disks * 4 - 2;
    uint16_t sum = PT_WORD(offset);
    while (offset < 0776) {
        offset += 2;
        sum -= PT_WORD(offset);
    }
    if (sum != 012701) return false;
    return set_geometry(PT_WORD(0776), PT_WORD(0774) & 0xFF, PT_WORD(0772));
    #undef PT_WORD
}

bool smk_ide_mount(const char* path) {
    if (ide.mounted) {
        f_close(&hdd_file);
        ide.mounted = false;
        notify_image_insert_action(HDD_DRIVE_NUM, "");
    }
    if (!SD_CARD_AVAILABLE) return false;
    if (f_open(&hdd_file, path, FA_READ | FA_WRITE) != FR_OK &&
        f_open(&hdd_file, path, FA_READ) != FR_OK) return false; // файл "только чтение": запись вернёт ошибку

    hdd_file.cltbl = hdd_clusters;
    hdd_clusters[0] = sizeof(hdd_clusters) / sizeof(hdd_clusters[0]);
    if (f_lseek(&hdd_file, CREATE_LINKMAP) != FR_OK) hdd_file.cltbl = NULL; // сильно фрагментирован

    const size_t len = strlen(path);
    const bool hdi = len > 4 && !strcasecmp(path + len - 4, ".hdi");
    const uint32_t file_sectors = f_size(&hdd_file) / SECTOR_SIZE;
    if (file_sectors < 2) {
        f_close(&hdd_file);
        return false;
    }
    ide.header = 0;
    ide.total = file_sectors;
    bool known = false;
    if (hdi) {
        known = set_geometry(image_word_at(0, 2), image_word_at(0, 6), image_word_at(0, 12));
        ide.header = SECTOR_SIZE;
        ide.total--;
    }
    if (!altpro_geometry() && !known) {
        uint32_t cyls = ide.total / (16 * 63);
        set_geometry(cyls < 1 ? 1 : cyls > 16383 ? 16383 : cyls, 16, 63);
    }
    ide.mounted = true;
    notify_image_insert_action(HDD_DRIVE_NUM, (char*)path);
    smk_ide_reset();
    return true;
}

static void set_signature(void) {
    ide.count = 1;
    ide.sector = 1;
    ide.cyl_lo = ide.cyl_hi = 0;
    ide.drive_head = 0xA0;
    ide.error = 1; // диагностика прошла без ошибок
}

static void device_reset(void) {
    ide.xfer = XFER_NONE;
    ide.multiple = 0;
    ide.cur_heads = ide.heads;
    ide.cur_sects = ide.sects;
    set_signature();
    ide.status = SR_DRDY | SR_DSC;
}

void smk_ide_reset(void) {
    if (!ide.mounted) {
        // smk_ide_mount() при успехе сам вызовет сброс
        if (smk_ide_mount("\\BK\\hdd0.hdi") || smk_ide_mount("\\BK\\hdd0.img")) return;
    }
    ide.control = 0;
    device_reset();
}

static uint32_t current_lba(void) {
    if (ide.drive_head & DH_LBA) {
        return (uint32_t)(ide.drive_head & DH_HEAD) << 24 |
               (uint32_t)ide.cyl_hi << 16 | (uint32_t)ide.cyl_lo << 8 | ide.sector;
    }
    if (!ide.sector) return UINT32_MAX; // секторы нумеруются с единицы
    const uint32_t cyl = (uint32_t)ide.cyl_hi << 8 | ide.cyl_lo;
    return (cyl * ide.cur_heads + (ide.drive_head & DH_HEAD)) * ide.cur_sects + ide.sector - 1;
}

static void next_sector(void) {
    if (ide.drive_head & DH_LBA) {
        const uint32_t lba = current_lba() + 1;
        ide.sector = lba;
        ide.cyl_lo = lba >> 8;
        ide.cyl_hi = lba >> 16;
        ide.drive_head = (ide.drive_head & ~DH_HEAD) | ((lba >> 24) & DH_HEAD);
        return;
    }
    if (ide.sector < ide.cur_sects) {
        ide.sector++;
        return;
    }
    ide.sector = 1;
    unsigned head = (ide.drive_head & DH_HEAD) + 1;
    if (head >= ide.cur_heads) {
        head = 0;
        if (!++ide.cyl_lo) ++ide.cyl_hi;
    }
    ide.drive_head = (ide.drive_head & ~DH_HEAD) | head;
}

static void done(void) {
    ide.xfer = XFER_NONE;
    ide.error = 0;
    ide.status = SR_DRDY | SR_DSC;
    gpio_put(PICO_DEFAULT_LED_PIN, false);
}

static void fail(uint8_t error) {
    ide.xfer = XFER_NONE;
    ide.error = error;
    ide.status = SR_DRDY | SR_DSC | SR_ERR;
    gpio_put(PICO_DEFAULT_LED_PIN, false);
}

// Встать на текущий сектор и выставить DRQ
static void start_sector(xfer_t xfer) {
    const uint32_t lba = current_lba();
    if (lba >= ide.total || !image_seek(lba, 0)) {
        // ПЗУ СМК ждёт DRQ без тайм-аута и смотрит на ERR только после пересылки
        // сектора, поэтому ошибка приходит вместе с DRQ, а данные ничего не значат
        fail(ER_IDNF);
        ide.xfer = XFER_BAD;
        ide.pos = 0;
        ide.status |= SR_DRQ;
        return;
    }
    gpio_put(PICO_DEFAULT_LED_PIN, true);
    ide.xfer = xfer;
    ide.pos = 0;
    ide.error = 0;
    ide.status = SR_DRDY | SR_DSC | SR_DRQ;
}

static void sector_done(void) {
    const xfer_t xfer = ide.xfer;
    if (xfer == XFER_BAD) {
        fail(ide.error);
        return;
    }
    if (xfer != XFER_IDENTIFY) ide.count--; // 0 означает 256 и корректно досчитывает до 0
    if (xfer == XFER_IDENTIFY || !--ide.left) {
        if (xfer == XFER_WRITE && f_sync(&hdd_file) != FR_OK) {
            fail(ER_UNC);
            ide.status |= SR_DWF;
            return;
        }
        done();
        return;
    }
    next_sector();
    start_sector(xfer);
}

static uint16_t identify_word(unsigned i) {
    static const char model[] = "PICO-BK SMK-512 HDD";
    static const char serial[] = "BK0001";
    const char* text = 0;
    unsigned first = 0, len = 0;
    const uint32_t capacity = (uint32_t)ide.cyls * ide.heads * ide.sects;

    if (i >= 10 && i < 20)      { text = serial;        first = 10; len = sizeof(serial) - 1; }
    else if (i >= 23 && i < 27) { text = "1.0";         first = 23; len = 3; }
    else if (i >= 27 && i < 47) { text = model;         first = 27; len = sizeof(model) - 1; }
    if (text) { // строки дополняются пробелами, первый символ пары - в старшем байте
        const unsigned p = (i - first) * 2;
        const uint8_t hi = p < len ? text[p] : ' ';
        const uint8_t lo = p + 1 < len ? text[p + 1] : ' ';
        return hi << 8 | lo;
    }
    switch (i) {
        case 0:  return 0x0040;                  // несъёмный диск
        case 1:  return ide.cyls;
        case 3:  return ide.heads;
        case 4:  return SECTOR_SIZE * ide.sects;
        case 5:  return SECTOR_SIZE;
        case 6:  return ide.sects;
        case 47: return 0x8000 | MULTIPLE_MAX;
        case 49: return 1 << 9;                  // LBA
        case 51: return 0x200;                   // PIO 2
        case 53: return 1;                       // слова 54..58 действительны
        case 54: return ide.cyls;
        case 55: return ide.cur_heads;
        case 56: return ide.cur_sects;
        case 57: return capacity;
        case 58: return capacity >> 16;
        case 59: return ide.multiple ? 0x100 | ide.multiple : 0;
        case 60: return ide.total;
        case 61: return ide.total >> 16;
    }
    return 0;
}

static void start_transfer(xfer_t xfer) {
    ide.left = ide.count ? ide.count : 256;
    start_sector(xfer);
}

static void command(uint8_t cmd) {
    switch (cmd) {
        case 0xEC: // IDENTIFY DEVICE
            ide.xfer = XFER_IDENTIFY;
            ide.pos = 0;
            ide.error = 0;
            ide.status = SR_DRDY | SR_DSC | SR_DRQ;
            break;
        case 0xC4: // READ MULTIPLE
            if (!ide.multiple) { fail(ER_ABRT); break; }
            // fallthrough
        case 0x20: case 0x21: // READ SECTORS
            start_transfer(XFER_READ);
            break;
        case 0xC5: // WRITE MULTIPLE
            if (!ide.multiple) { fail(ER_ABRT); break; }
            // fallthrough
        case 0x30: case 0x31: // WRITE SECTORS
            start_transfer(XFER_WRITE);
            break;
        case 0x40: case 0x41: // READ VERIFY
            for (unsigned n = ide.count ? ide.count : 256;;) {
                if (current_lba() >= ide.total) { fail(ER_IDNF); return; }
                ide.count--;
                if (!--n) break;
                next_sector();
            }
            done();
            break;
        case 0xC6: // SET MULTIPLE
            if (!ide.count || ide.count > MULTIPLE_MAX || (ide.count & (ide.count - 1))) {
                fail(ER_ABRT);
                break;
            }
            ide.multiple = ide.count;
            done();
            break;
        case 0x91: // INITIALIZE DEVICE PARAMETERS
            if (!ide.count) { fail(ER_ABRT); break; }
            ide.cur_sects = ide.count;
            ide.cur_heads = (ide.drive_head & DH_HEAD) + 1;
            done();
            break;
        case 0x90: // EXECUTE DEVICE DIAGNOSTIC
            set_signature();
            ide.xfer = XFER_NONE;
            ide.status = SR_DRDY | SR_DSC;
            break;
        case 0xE5: // CHECK POWER MODE
            ide.count = 0xFF;
            done();
            break;
        case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE7: // питание, FLUSH CACHE
            done();
            break;
        default:
            // 0x1x - RECALIBRATE, 0x7x - SEEK
            if ((cmd & 0xF0) == 0x10 || (cmd & 0xF0) == 0x70) done();
            else fail(ER_ABRT);
            break;
    }
}

static uint16_t data_read(void) {
    uint16_t w = 0;
    if (ide.xfer == XFER_IDENTIFY) {
        w = identify_word(ide.pos);
    } else if (ide.xfer == XFER_NONE || ide.xfer == XFER_WRITE) {
        return 0;
    } else if (ide.xfer == XFER_READ && !image_word_rd(&w)) {
        fail(ER_UNC);
        return 0;
    }
    if (++ide.pos == SECTOR_WORDS) sector_done();
    return w;
}

static void data_write(uint16_t w) {
    if (ide.xfer != XFER_WRITE && ide.xfer != XFER_BAD) return;
    if (ide.xfer == XFER_WRITE && !image_word_wr(w)) {
        fail(ER_UNC);
        ide.status |= SR_DWF;
        return;
    }
    if (++ide.pos == SECTOR_WORDS) sector_done();
}

static bool device_selected(void) {
    return ide.mounted && !(ide.drive_head & DH_SLAVE);
}

uint16_t smk_ide_read(uint16_t adr) {
    uint16_t w = 0; // нет устройства - нули, на шине БК все единицы
    if (device_selected()) {
        switch (adr & ~1) {
            case 0177740: // состояние; старший байт - 3F7, адрес привода (разряды инверсные)
                w = ide.status | (0x80 | ((~ide.drive_head & DH_HEAD) << 2) | 0x02) << 8;
                break;
            case 0177742: w = ide.drive_head | ide.status << 8; break; // старший байт - 3F6
            case 0177744: w = ide.cyl_hi;  break;
            case 0177746: w = ide.cyl_lo;  break;
            case 0177750: w = ide.sector;  break;
            case 0177752: w = ide.count;   break;
            case 0177754: w = ide.error;   break;
            case 0177756: w = data_read(); break;
        }
        if (adr & 1) w >>= 8;
    }
    return ~w;
}

void smk_ide_write(uint16_t adr, uint16_t data) {
    data = ~data;
    if (!ide.mounted) return;
    if (adr == 0177743) { // 3F6
        if (!(ide.control & CR_SRST) && (data & CR_SRST)) {
            ide.xfer = XFER_NONE;
            ide.status = SR_BSY;
        } else if ((ide.control & CR_SRST) && !(data & CR_SRST)) {
            device_reset();
        }
        ide.control = data;
        return;
    }
    if (ide.status & SR_BSY) return;
    switch (adr & ~1) {
        case 0177740:
            if (!(adr & 1) && device_selected()) command(data);
            break;
        case 0177742: ide.drive_head = data; break;
        case 0177744: ide.cyl_hi = data;     break;
        case 0177746: ide.cyl_lo = data;     break;
        case 0177750: ide.sector = data;     break;
        case 0177752: ide.count = data;      break;
        case 0177756: if (device_selected()) data_write(data); break;
    }
}

#endif
