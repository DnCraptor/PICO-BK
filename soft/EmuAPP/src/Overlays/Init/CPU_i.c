#include <string.h>
#include "CPU.h"
#include "CPU_i.h"
#include "CPU_e.h"
#include "smk512.h"

#define AT_OVL __attribute__((section(".ovl3_i.text")))

extern volatile bool shiftPressed;

void init_rom() {
    if (!smk_mode_available(g_conf.bk0010mode)) { // БК-0011М + СМК без PSRAM, испорченный bk.conf
        g_conf.bk0010mode = BK_0011M_FDD;
    }
#if SMK512
    smk_disable();
#endif
    switch (g_conf.bk0010mode) {
        case BK_FDD:
            Device_Data.MemPages [8]  = (uintptr_t)CPU_PAGE161_MEM_ADR; // monitor 8k
            Device_Data.MemPages [9]  = (uintptr_t)CPU_PAGE162_MEM_ADR; // monitor 8k
#if BK_FDD_16K
            Device_Data.MemPages [10] = (uintptr_t)CPU_PAGE11_MEM_ADR; // W/A RAM from page 1
            Device_Data.MemPages [11] = (uintptr_t)CPU_PAGE12_MEM_ADR; // W/A
            Device_Data.MemPages [12] = (uintptr_t)CPU_PAGE13_MEM_ADR; // W/A
            Device_Data.MemPages [13] = (uintptr_t)CPU_PAGE14_MEM_ADR; // W/A
#else
            Device_Data.MemPages [10] = 0;
            Device_Data.MemPages [11] = 0;
            Device_Data.MemPages [12] = 0;
            Device_Data.MemPages [13] = 0;
#endif
            Device_Data.MemPages [14] = (uintptr_t)CPU_PAGE193_MEM_ADR; // masked out 8k + fdd rom
            Device_Data.MemPages [15] = (uintptr_t)CPU_PAGE194_MEM_ADR; // masked out 8k + fdd rom
            break;
        case BK_0010:
            Device_Data.MemPages [8]  = (uintptr_t)CPU_PAGE161_MEM_ADR; // monitor 8k
            Device_Data.MemPages [9]  = (uintptr_t)CPU_PAGE162_MEM_ADR; // monitor 8k
            Device_Data.MemPages [10] = (uintptr_t)CPU_PAGE163_MEM_ADR; // focal 8k
            Device_Data.MemPages [11] = (uintptr_t)CPU_PAGE164_MEM_ADR; // focal 8k
            Device_Data.MemPages [12] = (uintptr_t)CPU_PAGE171_MEM_ADR; // empty 8k
            Device_Data.MemPages [13] = (uintptr_t)CPU_PAGE172_MEM_ADR; // empty 8k
            Device_Data.MemPages [14] = (uintptr_t)CPU_PAGE173_MEM_ADR; // tests 8k
            Device_Data.MemPages [15] = (uintptr_t)CPU_PAGE174_MEM_ADR; // tests 7.5k
            break;
        case BK_0010_01:
            Device_Data.MemPages [8]  = (uintptr_t)CPU_PAGE141_MEM_ADR; // monitor 8k
            Device_Data.MemPages [9]  = (uintptr_t)CPU_PAGE142_MEM_ADR; // monitor 8k
            Device_Data.MemPages [10] = (uintptr_t)CPU_PAGE143_MEM_ADR; // basic 8k
            Device_Data.MemPages [11] = (uintptr_t)CPU_PAGE144_MEM_ADR; // basic 8k
            Device_Data.MemPages [12] = (uintptr_t)CPU_PAGE151_MEM_ADR; // + basic 16k
            Device_Data.MemPages [13] = (uintptr_t)CPU_PAGE152_MEM_ADR; // + basic 16k
            Device_Data.MemPages [14] = (uintptr_t)CPU_PAGE153_MEM_ADR; // + basic 16k
            Device_Data.MemPages [15] = (uintptr_t)CPU_PAGE154_MEM_ADR; // + basic 16k
            break;
        case BK_0011M_FDD:
            Device_Data.MemPages [8]  = (uintptr_t)CPU_PAGE81_MEM_ADR; /* ROM Page 0.1 - bk11m_328_basic2.rom */
            Device_Data.MemPages [9]  = (uintptr_t)CPU_PAGE82_MEM_ADR; /* ROM Page 0.2 - bk11m_328_basic2.rom */
            Device_Data.MemPages [10] = (uintptr_t)CPU_PAGE83_MEM_ADR; /* ROM Page 0.3 - bk11m_329_basic3.rom */
            Device_Data.MemPages [11] = (uintptr_t)CPU_PAGE84_MEM_ADR; /* ROM Page 0.4 - bk11m_329_basic3.rom */
            Device_Data.MemPages [12] = (uintptr_t)CPU_PAGE121_MEM_ADR; /* ROM Page 2.1 - bk11m_324_bos.rom */
            Device_Data.MemPages [13] = (uintptr_t)CPU_PAGE122_MEM_ADR; /* ROM Page 2.2 - bk11m_324_bos.rom */
            Device_Data.MemPages [14] = (uintptr_t)CPU_PAGE123_MEM_ADR; /* ROM Page 2.3 - КНГМД */
            Device_Data.MemPages [15] = (uintptr_t)CPU_PAGE124_MEM_ADR; /* ROM Page 2.4 - КНГМД */
            break;
        case BK_0011M:
            Device_Data.MemPages [8]  = (uintptr_t)CPU_PAGE81_MEM_ADR; /* ROM Page 0.1 - bk11m_328_basic2.rom */
            Device_Data.MemPages [9]  = (uintptr_t)CPU_PAGE82_MEM_ADR; /* ROM Page 0.2 - bk11m_328_basic2.rom */
            Device_Data.MemPages [10] = (uintptr_t)CPU_PAGE83_MEM_ADR; /* ROM Page 0.3 - bk11m_329_basic3.rom */
            Device_Data.MemPages [11] = (uintptr_t)CPU_PAGE84_MEM_ADR; /* ROM Page 0.4 - bk11m_329_basic3.rom */
            Device_Data.MemPages [12] = (uintptr_t)CPU_PAGE131_MEM_ADR; /* ROM Page 2.1 - bk11m_324_bos.rom */
            Device_Data.MemPages [13] = (uintptr_t)CPU_PAGE132_MEM_ADR; /* ROM Page 2.2 - bk11m_324_bos.rom */
            Device_Data.MemPages [14] = (uintptr_t)CPU_PAGE133_MEM_ADR; /* ROM Page 2.3 - bk11m_330_mstd.rom */
            Device_Data.MemPages [15] = (uintptr_t)CPU_PAGE134_MEM_ADR; /* ROM Page 2.4 - bk11m_330_mstd.rom */
            break;
#if SMK512
        case BK_0010_SMK:
        case BK_0011M_SMK:
            smk_reset();
            break;
#endif
    }

    // ensure initialized mode
    set_bk0010mode(g_conf.bk0010mode);
}

extern volatile uint16_t true_covox; // vga.h
extern volatile uint16_t az_covox_R;
extern volatile uint16_t az_covox_L;

void AT_OVL CPU_Init (void) {
    CPU_Init_e();
    if (!shiftPressed)
        memset (&Device_Data, 0, sizeof (Device_Data));

//  Device_Data.SysRegs.Reg177660   = 0;
//  Device_Data.SysRegs.RdReg177662 = 0;
    Device_Data.SysRegs.Reg177664   = 01330;
//  Device_Data.SysRegs.Reg177706   = 0;
//  Device_Data.SysRegs.Reg177710   = 0177777;
//  Device_Data.SysRegs.Reg177712   = 0177400;
    Device_Data.SysRegs.RdReg177714 = 0;
    Device_Data.SysRegs.RdReg177716 = ((!is_bk0011mode() || shiftPressed ? 0100000 : 0140000) & 0177400) | 0100;
    /// 0300;
    Device_Data.SysRegs.WrReg177662  = 047400;
    Device_Data.SysRegs.Wr1Reg177716 = (1 << 12) | 1;
    true_covox = 0;
    az_covox_R = 0;
    az_covox_L = 0;

/*
 * бит 0: признак 0-ой дорожки
 * бит 1: готовность к работе
 * бит 2: защита от записи
 * бит 7: запрос на чтение/запись данных из регистра данных
 * бит 14: признак записи циклического контрольного кода на диск
 * бит 15: признак 0-го сектора (индексного отверстия)
*/
    Device_Data.SysRegs.RdReg177130 = 0;
/*
 * биты 0-3: выбор накопителя; бит 3: см. примечание (АльтПро)
 * бит 4: включение мотора
 * бит 5: выбор головки, "0" -- верхняя, "1" -- нижняя.
 * бит 6: направление перемещения головок
 * бит 7: шаг (40/80 дорожек?)
 * бит 8: признак "начало чтения"
 * бит 9: признак "запись маркера"
 * бит 10: включение схемы предкоррекции
(АльтПро) При установленном бите 010 при записи в регистр 0177130 для контроллеров с количеством ДОЗУ 64 или 128Кб подключается ПЗУ Бейсика.
 Для остальных контроллеров Бейсик подключается полным его копированием в одну из страниц.
 Однако бит 010 всё равно надо записать в 0177130 (иначе при чтении по адресам портов контроллера будет читаться не Бейсик, а содержимое портов)
*/
    Device_Data.SysRegs.WrReg177130 = 0;
    Device_Data.SysRegs.Reg177132   = 0;

    if (!shiftPressed) {
        Device_Data.MemPages [0] = (uintptr_t)CPU_PAGE01_MEM_ADR; /* RAM Page 0.1 */
        Device_Data.MemPages [1] = (uintptr_t)CPU_PAGE02_MEM_ADR; /* RAM Page 0.2 */
        Device_Data.MemPages [2] = (uintptr_t)CPU_PAGE03_MEM_ADR; /* RAM Page 0.3 */
        Device_Data.MemPages [3] = (uintptr_t)CPU_PAGE04_MEM_ADR; /* RAM Page 0.4 */
        Device_Data.MemPages [4] = (uintptr_t)CPU_PAGE51_MEM_ADR; /* RAM Page 4.1 video 0 */
        Device_Data.MemPages [5] = (uintptr_t)CPU_PAGE52_MEM_ADR; /* RAM Page 4.2 video 0 */
        Device_Data.MemPages [6] = (uintptr_t)CPU_PAGE53_MEM_ADR; /* RAM Page 4.3 video 0 */
        Device_Data.MemPages [7] = (uintptr_t)CPU_PAGE54_MEM_ADR; /* RAM Page 4.4 video 0 */
        init_rom();
    }

    Device_Data.CPU_State.psw   = 0340;
    Device_Data.CPU_State.r [7] = Device_Data.SysRegs.RdReg177716 & 0177400;
#if SMK512
    if (smk_state.active) {
        if (shiftPressed) smk_reset(); // init_rom() не вызывался
        Device_Data.CPU_State.r [7] = smk_start_address(Device_Data.SysRegs.RdReg177716);
    }
#endif
}
