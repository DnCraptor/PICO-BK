@python -x "%~f0" %* & pause & exit /b
"""Достаёт программу из образа диска или CF-карты БК (MK-DOS).

Перетащите архив .zip или образ на этот файл. Распаковывать архив не нужно.
Рядом с архивом появится bk_extract_result.zip: найденные файлы и списки каталогов.

Без параметров берёт все .zip, .img и .hdi из своей папки.
Другое имя для поиска можно дописать словом: bk_extract.bat dump.zip prince
"""
import mmap, os, re, struct, subprocess, sys, tempfile, zipfile

WORDS = ["appl", "goodap", "badap", "аппл", "эппл"]
RESULT = "bk_extract_result.zip"
IMAGES = (".img", ".hdi", ".bin", ".dsk", ".raw", ".ima", ".dd", ".bkd")
MB = 1 << 20
FILE_MAX = 3 * MB       # от файла длиннее берётся только начало
TOTAL_MAX = 20 * MB     # всего в результате, до сжатия
NEAR_MAX = 4 * MB       # соседние файлы из той же папки
SECTOR = 512
ENTRIES = 173

INVERT = bytes(255 - i for i in range(256))


def swap(data):
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


# Данные на диске АльтПро лежат инвертированными, на дискете - как есть
CODINGS = {
    "как есть": lambda d: d,
    "инверсия": lambda d: d.translate(INVERT),
    "байты переставлены": swap,
    "инверсия, байты переставлены": lambda d: swap(d.translate(INVERT)),
}
SIGNATURE = struct.pack("<2H", 0o123456, 0o51414)


def word(data, offset):
    return struct.unpack_from("<H", data, offset)[0]


class Entry:
    def __init__(self, raw):
        self.status, self.parent = raw[0], raw[1]
        self.start, self.blocks, self.address, self.length = struct.unpack("<4H", raw[16:24])
        self.is_dir = raw[2] == 0o177
        name = raw[3:16] if self.is_dir else raw[2:16]
        text = name.split(b"\0")[0].decode("koi8-r")
        self.name = "".join(c if c.isprintable() else "_" for c in text).strip() or "_"
        self.path = self.name

    @property
    def size(self):
        room = self.blocks * SECTOR
        size = (room & ~0xFFFF) | self.length    # в каталоге только младшие 16 бит длины
        if size > room:
            size -= 0x10000
        return size if size > 0 else room


class Volume:
    def __init__(self, image, base, coding):
        self.image, self.base, self.coding = image, base, coding
        self.decode = CODINGS[coding]
        head = self.read(0, 20 * SECTOR)
        self.ok = (len(head) == 20 * SECTOR and 10 <= word(head, 0o470) < word(head, 0o466)
                   and word(head, 0o30) <= ENTRIES)
        self.files, self.dirs = [], {}
        if not self.ok:
            return
        self.blocks = word(head, 0o466)
        for i in range(ENTRIES):
            raw = head[0o500 + i * 24:0o500 + i * 24 + 24]
            if raw[2] == 0:
                break                            # конец каталога, дальше старый мусор
            if raw[0] == 0o377:
                continue                         # удалён
            entry = Entry(raw)
            if entry.is_dir:
                self.dirs.setdefault(entry.status, entry)
            elif entry.status != 0o200:          # 0200 - плохое место
                self.files.append(entry)
        for entry in list(self.dirs.values()) + self.files:
            names, up, seen = [entry.name], entry.parent, set()
            while up and up in self.dirs and up not in seen:
                seen.add(up)
                names.insert(0, self.dirs[up].name)
                up = self.dirs[up].parent
            entry.path = "/".join(names)

    def read(self, offset, size):
        start = self.base + offset
        return self.decode(bytes(self.image[start:start + size]))

    def data(self, entry, limit):
        return self.read(entry.start * SECTOR, min(entry.size, limit))

    def owner(self, position):
        block = (position - self.base) // SECTOR
        for entry in self.files:
            if entry.start <= block < entry.start + entry.blocks:
                return entry
        return None


def find_volumes(image):
    volumes = []
    for coding, code in CODINGS.items():
        sample, at = code(SIGNATURE), -1
        while True:
            at = image.find(sample, at + 1)
            if at < 0:
                break
            if at % SECTOR == 0o400:
                volume = Volume(image, at - 0o400, coding)
                if volume.ok:
                    volumes.append(volume)
    volumes.sort(key=lambda v: v.base)
    return volumes


def partitions(image):
    """Таблица разделов АльтПро: сектор 7, заполняется от конца к началу."""
    for header in (0, 1):
        raw = bytes(image[(7 + header) * SECTOR:(8 + header) * SECTOR])
        if len(raw) < SECTOR:
            continue
        for coding, code in CODINGS.items():
            w = struct.unpack("<256H", code(raw))
            count, sectors, heads = w[252] & 0xFF, w[253], w[254] & 0xFF
            if not 0 < count <= 125 or not sectors or not heads:
                continue
            check = (0o12701 + sum(w[255 - i] for i in range(count * 2 + 4))) & 0xFFFF
            if w[251 - count * 2] != check:
                continue
            table = []
            for n in range(count):
                place = w[251 - n * 2]
                if place & 0x8000:
                    place ^= 0xFFFF              # раздел защищён от записи
                first = ((place >> 4) * heads + (place & 15)) * sectors + header
                table.append((first, w[250 - n * 2], coding))
            return table
    return []


def search_text(image, volumes):
    """По именам ничего нет: ищем слово внутри файлов."""
    found = []
    for coding in ("как есть", "инверсия"):
        mine = [v for v in volumes if v.coding == coding]
        if not mine:
            continue
        code = CODINGS[coding]
        words = [w for w in WORDS if w.isascii()]
        pattern = b"|".join(b"".join(
            b"[" + b"".join(b"\\x%02x" % b for b in code((c.lower() + c.upper()).encode())) + b"]"
            for c in w) for w in words)
        if not pattern:
            continue
        for match in re.finditer(pattern, image):
            for volume in reversed(mine):        # вложенный образ начинается позже внешнего
                entry = volume.owner(match.start()) if volume.base <= match.start() else None
                if entry:
                    if (volume, entry) not in found:
                        found.append((volume, entry))
                    break
            if len(found) >= 20:
                return found
    return found


def choose(image, volumes):
    def fits(text):
        text = text.lower()
        return any(w in text for w in WORDS)

    main = [(v, e) for v in volumes for e in v.files if fits(e.path)]
    how = "по имени"
    if not main:
        print("  По имени не нашлось, ищу внутри файлов...")
        main, how = search_text(image, volumes), "по тексту внутри"
    near = []
    for volume, entry in list(main):
        first = volume.base + entry.start * SECTOR
        for inner in volumes:                    # найденный файл сам может быть образом диска
            if inner is not volume and first <= inner.base < first + entry.blocks * SECTOR:
                near += [(inner, e) for e in inner.files]
        if entry.parent:
            near += [(volume, e) for e in volume.files if e.parent == entry.parent]
    main_set = set(main)
    unique = []
    for item in near:
        if item not in main_set and item not in unique:
            unique.append(item)
    unique.sort(key=lambda item: item[1].size)
    return main, unique, how


def safe(path):
    return "/".join(re.sub(r'[<>:"\\|?*]', "_", p).strip(". ") or "_" for p in path.split("/"))


def process(path, label, out, budget):
    with open(path, "rb") as f:
        if os.path.getsize(path) < 40 * SECTOR:
            print("  Файл слишком мал для образа диска.")
            return 0
        with mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as image:
            return process_image(image, label, out, budget)


def process_image(image, label, out, budget):
    print("  Ищу диски MK-DOS...")
    volumes, table = find_volumes(image), partitions(image)
    main, near, how = choose(image, volumes)
    log = ["%s: %d байт" % (label, len(image)), ""]
    log.append("Разделы АльтПро: %s" % (len(table) or "нет"))
    begins = {v.base for v in volumes}
    for n, (first, size, coding) in enumerate(table):
        known = first * SECTOR in begins
        log.append("  %s: блок %d, длина %d, %s%s" % (chr(67 + n) if n < 24 else n, first, size, coding,
                                                      "" if known else ", не MK-DOS"))
    if table:
        out.writestr(label + "/disk_start.bin", bytes(image[:32 * SECTOR]))

    saved, taken, near_taken = {}, 0, 0
    numbers = {id(v): i for i, v in enumerate(volumes)}
    for item in main + near:
        volume, entry = item
        extra = item not in main
        limit = min(FILE_MAX, budget[0], NEAR_MAX - near_taken if extra else FILE_MAX)
        if limit < min(entry.size, 64 * 1024):
            continue
        data = volume.data(entry, limit)
        cut = len(data) < entry.size
        name = "%s/disk%02d/%s%s" % (label, numbers[id(volume)], safe(entry.path), ".part" if cut else "")
        while name in out.namelist():
            name += "_"
        out.writestr(name, data)
        budget[0] -= len(data)
        near_taken += len(data) if extra else 0
        taken += not extra
        saved[item] = "взято %d" % len(data) if cut else "взят"
        if not extra:
            print("  Найден %s: %s, %d байт%s" % (how, entry.path, entry.size,
                                                 " (взято начало)" if cut else ""))

    for i, volume in enumerate(volumes):
        log += ["", "disk%02d: блок %d, длина %d, %s" % (i, volume.base // SECTOR, volume.blocks, volume.coding)]
        for entry in sorted(volume.files, key=lambda e: (e.path.count("/"), e.path)):
            log.append("  %-44s блок %5d  блоков %5d  длина %9d  адрес %06o  %s" % (
                entry.path, entry.start, entry.blocks, entry.size, entry.address,
                saved.get((volume, entry), "")))
    out.writestr(label + "/catalog.txt", ("\ufeff" + "\r\n".join(log) + "\r\n").encode("utf-8"))
    print("  Дисков: %d, файлов: %d, взято: %d" % (len(volumes), sum(len(v.files) for v in volumes), len(saved)))
    if not volumes:
        print("  Дисков MK-DOS в образе нет.")
    return taken


def unpack(archive, info, folder):
    target = os.path.join(folder, "image.bin")
    done, shown = 0, -1
    with archive.open(info) as src, open(target, "wb") as dst:
        while True:
            part = src.read(4 * MB)
            if not part:
                break
            dst.write(part)
            done += len(part)
            percent = done * 100 // max(info.file_size, 1)
            if percent // 10 != shown:
                shown = percent // 10
                print("\r  Распаковываю во временную папку: %d%%" % percent, end="", flush=True)
    print()
    return target


def handle(source, out, budget):
    print(os.path.basename(source))
    stem = safe(os.path.splitext(os.path.basename(source))[0])
    if not zipfile.is_zipfile(source):
        if source.lower().endswith(".zip"):
            print("  Архив повреждён или не докачан.")
            return 0
        return process(source, stem, out, budget)
    taken = 0
    with zipfile.ZipFile(source) as archive:
        files = [i for i in archive.infolist() if not i.is_dir()]
        images = [i for i in files if i.filename.lower().endswith(IMAGES)] or \
                 [i for i in files if i.file_size >= 100 * 1024]
        if not images:
            print("  В архиве нет образа диска:", ", ".join(i.filename for i in files[:10]))
        for info in images:
            print(" ", info.filename)
            label = stem if len(images) == 1 else stem + "/" + safe(os.path.splitext(info.filename)[0])
            with tempfile.TemporaryDirectory() as folder:
                taken += process(unpack(archive, info, folder), label, out, budget)
    return taken


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(errors="replace")
    sources = [a for a in sys.argv[1:] if os.path.isfile(a)]
    words = [a for a in sys.argv[1:] if not os.path.isfile(a)]
    lost = [w for w in words if "\\" in w or "/" in w or "." in w]
    if lost:
        print("Нет такого файла:", ", ".join(lost))
        return 1
    if words:
        WORDS[:] = [w.lower() for w in words]
    if not sources:
        here = os.path.dirname(os.path.abspath(__file__))
        sources = [os.path.join(here, n) for n in sorted(os.listdir(here))
                   if n.lower().endswith((".zip", ".img", ".hdi")) and n.lower() != RESULT]
    if not sources:
        print("Перетащите архив .zip или образ диска на этот файл.")
        return 1

    result = os.path.join(os.path.dirname(os.path.abspath(sources[0])), RESULT)
    taken, budget = 0, [TOTAL_MAX]
    with zipfile.ZipFile(result, "w", zipfile.ZIP_DEFLATED) as out:
        for source in sources:
            try:
                taken += handle(source, out, budget)
            except (NotImplementedError, zipfile.BadZipFile, RuntimeError) as error:
                print("\n  Архив не читается (%s). Распакуйте его и перетащите сам образ." % error)
            except OSError as error:
                print("\n  Ошибка:", error)
        empty = not out.namelist()
    if empty:
        os.remove(result)
        print("\nНичего не получилось, файла с результатом нет.")
        return 1
    print()
    if not taken:
        print("Программа не нашлась, но в файле есть списки каталогов. Пришлите его всё равно.")
    print("Готово: %s (%.1f МБ)" % (result, os.path.getsize(result) / MB))
    if os.name == "nt":
        subprocess.Popen('explorer /select,"%s"' % result)
    return 0


if __name__ == "__main__":
    sys.exit(main())
