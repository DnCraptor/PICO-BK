PICO-BK 1.6.3 is the first release since 1.5.6. The main additions are the SMK-512 controller with a hard disk (RP2350 only) and accurate BK-0011M frame and palette timing. All files were checked after the build, but most of them have not been run on real hardware, so reports are welcome.

## What's new since 1.5.6

**SMK-512 controller (AltPro), RP2350 only, experimental**

- New modes: 5 (BK-0010 + SMK-512) and 6 (BK-0011M + SMK-512). Select them with F11 in the file manager.
- 512 KB of extra RAM in QSPI PSRAM. Without PSRAM only BK-0010 works, with 64 KB.
- IDE hard disk: `\BK\hdd0.hdi` or `\BK\hdd0.img` is attached at start, other images can be mounted from the file manager as HDD0.
- Mounting a floppy as FDD0 with reset boots from A:, the hard disk stays attached.

**BK-0011M**

- The 0100 frame interrupt follows the emulated CPU clock (48.8 Hz) and no longer depends on the monitor refresh rate.
- Emulation runs at the exact nominal speed. It used to be slightly slower.
- The palette is kept for every screen line on VGA, HDMI and TV. Programs that change it in the middle of a frame no longer flicker and switch colours on the right line.

**Fixes**

- Keyboard: the key queue could be corrupted while the keyboard script was running.
- Dendy (NES) gamepads: no false presses from an unplugged gamepad, correct polling speed after the clock change, the second port is enabled. START + SELECT opens the file manager after a 50 ms hold.
- A BK program writing to ROM addresses no longer reaches the microcontroller flash.
- Floppy controller: the parameter table address was taken from an uninitialised variable.
- VGA-only firmware for RP2040 runs at 378 MHz instead of 390 MHz.

Full history: [CHANGELOG](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.3/CHANGELOG.md). Manual: [README](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.3/README.md) (in Russian).

## Which file to take

File name: `<board><chip>-bk-<video>-<clock>-<sound>-1.6.3.uf2`

| Prefix | Board | Chip | Video | Sound |
|---|---|---|---|---|
| `m1p1` | Murmulator 1.x | RP2040 (Pico) | VGA-HDMI, VGA, TV | PWM, I2S, HWAY |
| `m1p2` | Murmulator 1.x | RP2350 (Pico 2) | VGA-HDMI, VGA, TV | PWM, I2S, HWAY |
| `m2p2` | Murmulator 2.0 | RP2350 (Pico 2) | VGA-HDMI, VGA, TV | PWM, I2S |
| `PCp1` | Olimex RP2040-PICO-PC | RP2040 | VGA-HDMI | PWM |
| `PCp2` | Olimex RP2040-PICO-PC | RP2350 | VGA-HDMI | PWM |
| `z0p1` | Waveshare RP2040-PiZero | RP2040 | HDMI | PWM, I2S |
| `z0p2` | Waveshare RP2350-PiZero | RP2350B | HDMI | PWM, I2S |

Video:

- `VGA-HDMI`: VGA or HDMI, detected at start. On PiZero boards it is always HDMI.
- `VGA`: VGA only.
- `TV`: composite PAL output.

HDMI on RP2040 is unstable.

Sound:

- `PWM`: PWM output on the board pins.
- `I2S`: external TDA1387 DAC.
- `HWAY`: hardware TurboSound, two AY-3-8910 or compatible chips.

RP2350 firmware needs at least 4 MB of flash. Pico 2 has 4 MB.

## Not in this release

- `HWAY` for Murmulator 2.0: the AY pins are fixed for Murmulator 1.x, so there would be no sound.
- `I2S` for Olimex PICO-PC: it is not wired on this board.
- `TV` for PiZero boards: they have no VGA resistor DAC for the composite signal.

Details are in the [TODO](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.3/README.md#todo) section of the README.

## What to include in a report

Full file name, board, chip, DAC, display and how it is connected, PSRAM (yes or no, size), the program or disk image, and what happens.

---

PICO-BK 1.6.3 — первый релиз после 1.5.6. Главное в нём — контроллер СМК-512 с жёстким диском (только RP2350) и точные кадр и палитра БК-0011М. Все файлы проверены после сборки, но большинство из них не запускали на железе, поэтому отзывы очень нужны.

## Что нового после 1.5.6

**Контроллер СМК-512 (АльтПро), только RP2350, экспериментальный**

- Новые режимы: 5 (БК-0010 + СМК-512) и 6 (БК-0011М + СМК-512). Выбираются по F11 в файловом менеджере.
- Дополнительное ОЗУ 512 КБ в QSPI PSRAM. Без PSRAM работает только БК-0010, и ОЗУ у неё 64 КБ.
- Жёсткий диск IDE: при запуске подключается `\BK\hdd0.hdi` или `\BK\hdd0.img`, другие образы можно смонтировать из файлового менеджера как HDD0.
- Монтирование дискеты как FDD0 со сбросом загружает систему с A:, жёсткий диск остаётся подключён.

**БК-0011М**

- Прерывание кадра 0100 идёт по тактам эмулируемого процессора (48,8 Гц) и не зависит от частоты кадров монитора.
- Эмуляция идёт точно с номинальной скоростью, раньше была чуть медленнее.
- Палитра запоминается для каждой строки экрана на VGA, HDMI и TV. Программы, которые меняют её посреди кадра, больше не мерцают, и цвета переключаются на нужной строке.

**Исправления**

- Клавиатура: очередь нажатий могла портиться, пока работал клавиатурный скрипт.
- Dendy-джойстики: неподключённый джойстик не даёт ложных нажатий, частота опроса верна после смены частоты процессора, включён второй порт. START + SELECT открывает файловый менеджер после удержания 50 мс.
- Запись программы БК по адресам ПЗУ больше не попадает во Flash микроконтроллера.
- КНГМД: адрес таблицы параметров брался из неинициализированной переменной.
- Прошивки только для VGA на RP2040 работают на 378 МГц вместо 390.

Вся история: [CHANGELOG](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.3/CHANGELOG.md). Описание: [README](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.3/README.md).

## Какой файл брать

Имя файла: `<плата><чип>-bk-<видео>-<частота>-<звук>-1.6.3.uf2`

| Префикс | Плата | Чип | Видео | Звук |
|---|---|---|---|---|
| `m1p1` | Мурмулятор 1.x | RP2040 (Pico) | VGA-HDMI, VGA, TV | PWM, I2S, HWAY |
| `m1p2` | Мурмулятор 1.x | RP2350 (Pico 2) | VGA-HDMI, VGA, TV | PWM, I2S, HWAY |
| `m2p2` | Мурмулятор 2.0 | RP2350 (Pico 2) | VGA-HDMI, VGA, TV | PWM, I2S |
| `PCp1` | Olimex RP2040-PICO-PC | RP2040 | VGA-HDMI | PWM |
| `PCp2` | Olimex RP2040-PICO-PC | RP2350 | VGA-HDMI | PWM |
| `z0p1` | Waveshare RP2040-PiZero | RP2040 | HDMI | PWM, I2S |
| `z0p2` | Waveshare RP2350-PiZero | RP2350B | HDMI | PWM, I2S |

Видео:

- `VGA-HDMI`: VGA или HDMI, выход определяется при старте. На платах PiZero всегда HDMI.
- `VGA`: только VGA.
- `TV`: композитный выход PAL.

HDMI на RP2040 работает нестабильно.

Звук:

- `PWM`: ШИМ на выводах платы.
- `I2S`: внешний ЦАП TDA1387.
- `HWAY`: «железный» TurboSound, два AY-3-8910 или совместимых.

Прошивкам для RP2350 нужна Flash от 4 МБ. У Pico 2 — 4 МБ.

## Чего нет в релизе

- `HWAY` для Мурмулятора 2.0: выводы AY заданы под Мурмулятор 1.x, звука не будет.
- `I2S` для Olimex PICO-PC: на этой плате он не разведён.
- `TV` для плат PiZero: на них нет резисторной матрицы VGA, через которую выводится композитный сигнал.

Подробнее — в разделе [TODO](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.3/README.md#todo) в README.

## Что указать в отзыве

Полное имя файла, плата, чип, ЦАП, экран и как он подключён, PSRAM (есть или нет, объём), программа или образ диска, что происходит.
