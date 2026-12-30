PICO-BK 1.6.5 fixes sound: hardware TurboSound (`HWAY`) and Covox, including programs that play music from the SMK-512 hard disk. All files were checked after the build, but most of them have not been run on real hardware, so reports are welcome.

## What's new since 1.6.3

**Hardware TurboSound (`HWAY`)**

- Murmulator 2.0 is supported: 74HC595 on GP9 (LATCH), GP10 (CLK), GP11 (DATA), AY clock on GP29. Not tested on a board.
- The AY clock is 1.75 MHz again. It used to be 3.7 to 5.5 MHz, so the pitch was 2 to 3 times too high.
- Data goes to the 74HC595 more slowly, within the limits of the chip at 3.3 V.
- Covox and AY can be used at the same time.
- The last note no longer hangs when the file manager is opened or AY is switched off.

**Covox**

- The sound is taken from the low byte of port 177714. Programs that write a whole word, such as the GoodApple demo, used to crackle. Stereo programs play the left channel in both speakers.
- No more overflow in the AZBK stereo registers (177200 to 177206) and at high volume on HDMI and I2S.

**Beeper and volume**

- Volume below zero now makes the sound quieter. AY and Covox used to play at full volume at any negative setting.
- The beeper is heard on HDMI, I2S, `HWAY` and Olimex PICO-PC when a program writes a byte, not a word, to port 177716.

**SMK-512, RP2350 only, experimental**

- The fast memory of the controller is taken into account. By calculation GoodApple now plays at the right tempo, it used to be almost twice as slow. Not tested on a board. In Turbo mode the tempo is still wrong.
- Reading the hard disk from the SD card no longer interrupts Covox on every sector.

**Other**

- File manager: a long path in the panel title is shortened, its last part stays visible. A path longer than 126 characters used to corrupt memory.
- The firmware is smaller: by 48 KB for RP2040 and 92 KB for RP2350.

Full history: [CHANGELOG](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.5/CHANGELOG.md). Manual: [README](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.5/README.md) (in Russian).

## Which file to take

File name: `<board><chip>-bk-<video>-<clock>-<sound>-1.6.5.uf2`

| Prefix | Board | Chip | Video | Sound |
|---|---|---|---|---|
| `m1p1` | Murmulator 1.x | RP2040 (Pico) | VGA-HDMI, VGA, TV | PWM, I2S, HWAY |
| `m1p2` | Murmulator 1.x | RP2350 (Pico 2) | VGA-HDMI, VGA, TV | PWM, I2S, HWAY |
| `m2p2` | Murmulator 2.0 | RP2350 (Pico 2) | VGA-HDMI, VGA, TV | PWM, I2S, HWAY |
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

RP2350 firmware needs 4 MB of flash, the standard size for this chip.

## Not in this release

- `I2S` for Olimex PICO-PC: it is not wired on this board.
- `TV` for PiZero boards: they have no VGA resistor DAC for the composite signal.

Details are in the [TODO](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.5/README.md#todo) section of the README.

## What to include in a report

Full file name, board, chip, DAC, display and how it is connected, PSRAM (yes or no, size), the program or disk image, and what happens.

---

PICO-BK 1.6.5 исправляет звук: «железный» TurboSound (`HWAY`) и Covox, в том числе в программах, которые играют музыку с жёсткого диска СМК-512. Все файлы проверены после сборки, но большинство из них не запускали на железе, поэтому отзывы очень нужны.

## Что нового после 1.6.3

**«Железный» TurboSound (`HWAY`)**

- Поддержан Мурмулятор 2.0: 74HC595 на GP9 (LATCH), GP10 (CLK), GP11 (DATA), такт AY с GP29. На плате не проверялось.
- Такт AY снова 1,75 МГц. Раньше получалось 3,7–5,5 МГц, и тон был выше в 2–3 раза.
- Данные в 74HC595 передаются медленнее, в пределах допустимого для этой микросхемы при 3,3 В.
- Covox и AY можно включать одновременно.
- При открытии файлового менеджера и при выключении AY последняя нота больше не висит.

**Covox**

- В звук идёт младший байт порта 177714. Программы, которые пишут в порт слово, например демо GoodApple, раньше хрипели. Стереопрограммы играют левый канал в обе колонки.
- Нет переполнения у стереорегистров AZБК (177200–177206) и на большой громкости HDMI и I2S.

**Бипер и громкость**

- Громкость ниже нуля теперь делает звук тише. Раньше AY и Covox на любом отрицательном значении играли в полную силу.
- Бипер слышен на HDMI, I2S, `HWAY` и Olimex PICO-PC, когда программа пишет в порт 177716 байт, а не слово.

**СМК-512, только RP2350, экспериментальный**

- Учитывается быстрая память контроллера. По расчёту GoodApple теперь играет в правильном темпе, раньше было почти вдвое медленнее. На плате не проверялось. В режиме Turbo темп по-прежнему неверный.
- Чтение жёсткого диска с SD-карты больше не прерывает Covox на каждом секторе.

**Прочее**

- Файловый менеджер: длинный путь в заголовке панели обрезается, видна его последняя часть. Раньше путь длиннее 126 символов портил память.
- Прошивка стала меньше: на 48 КБ для RP2040 и на 92 КБ для RP2350.

Вся история: [CHANGELOG](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.5/CHANGELOG.md). Описание: [README](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.5/README.md).

## Какой файл брать

Имя файла: `<плата><чип>-bk-<видео>-<частота>-<звук>-1.6.5.uf2`

| Префикс | Плата | Чип | Видео | Звук |
|---|---|---|---|---|
| `m1p1` | Мурмулятор 1.x | RP2040 (Pico) | VGA-HDMI, VGA, TV | PWM, I2S, HWAY |
| `m1p2` | Мурмулятор 1.x | RP2350 (Pico 2) | VGA-HDMI, VGA, TV | PWM, I2S, HWAY |
| `m2p2` | Мурмулятор 2.0 | RP2350 (Pico 2) | VGA-HDMI, VGA, TV | PWM, I2S, HWAY |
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

Прошивкам для RP2350 нужна Flash 4 МБ, это штатный размер.

## Чего нет в релизе

- `I2S` для Olimex PICO-PC: на этой плате он не разведён.
- `TV` для плат PiZero: на них нет резисторной матрицы VGA, через которую выводится композитный сигнал.

Подробнее — в разделе [TODO](https://github.com/DnCraptor/PICO-BK/blob/v.1.6.5/README.md#todo) в README.

## Что указать в отзыве

Полное имя файла, плата, чип, ЦАП, экран и как он подключён, PSRAM (есть или нет, объём), программа или образ диска, что происходит.
