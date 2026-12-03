# -*- coding: utf-8 -*-
"""Сборка мастер-базы сигнатур и генерация C++ заголовка.

Источники:
  curated.py       — выверенная вручную база (русские описания + программы)
  wiki_sigs.json   — Wikipedia "List of file signatures"
  gck_sigs.json    — GCK's File Signatures Table
Результат:
  ../signatures_db.h  — таблица для приложения
  ../signatures.csv   — та же база для просмотра/правки
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from curated import CURATED  # noqa: E402

EXT_CATEGORY = {
    # изображения
    "png": "Изображения", "jpg": "Изображения", "jpeg": "Изображения", "gif": "Изображения",
    "bmp": "Изображения", "tif": "Изображения", "tiff": "Изображения", "ico": "Изображения",
    "webp": "Изображения", "psd": "Изображения", "heic": "Изображения", "avif": "Изображения",
    "jp2": "Изображения", "j2k": "Изображения", "svg": "Изображения", "tga": "Изображения",
    "dds": "Изображения", "exr": "Изображения", "pcx": "Изображения",
    # архивы
    "zip": "Архивы", "rar": "Архивы", "7z": "Архивы", "gz": "Архивы", "tgz": "Архивы",
    "bz2": "Архивы", "xz": "Архивы", "tar": "Архивы", "cab": "Архивы", "lz": "Архивы",
    "zst": "Архивы", "lz4": "Архивы", "deb": "Архивы", "rpm": "Архивы", "cpio": "Архивы",
    # документы
    "pdf": "Документы", "doc": "Документы", "docx": "Документы", "xls": "Документы",
    "xlsx": "Документы", "ppt": "Документы", "pptx": "Документы", "odt": "Документы",
    "ods": "Документы", "odp": "Документы", "rtf": "Документы", "epub": "Документы",
    "chm": "Документы", "djvu": "Документы", "ps": "Документы",
    # аудио
    "mp3": "Аудио", "flac": "Аудио", "wav": "Аудио", "ogg": "Аудио", "oga": "Аудио",
    "m4a": "Аудио", "aac": "Аудио", "wma": "Аудио", "aiff": "Аудио", "mid": "Аудио",
    "amr": "Аудио", "opus": "Аудио", "ape": "Аудио", "wv": "Аудио",
    # видео
    "mp4": "Видео", "mkv": "Видео", "webm": "Видео", "avi": "Видео", "mov": "Видео",
    "wmv": "Видео", "flv": "Видео", "mpg": "Видео", "mpeg": "Видео", "m2ts": "Видео",
    "ts": "Видео", "3gp": "Видео", "vob": "Видео", "rm": "Видео",
    # исполняемые
    "exe": "Исполняемые", "dll": "Исполняемые", "elf": "Исполняемые", "so": "Исполняемые",
    "apk": "Исполняемые", "jar": "Исполняемые", "class": "Исполняемые", "msi": "Исполняемые",
    "dex": "Исполняемые", "wasm": "Исполняемые", "sys": "Исполняемые",
    # базы
    "db": "Базы данных", "sqlite": "Базы данных", "mdb": "Базы данных", "accdb": "Базы данных",
    "pst": "Базы данных", "ost": "Базы данных", "parquet": "Базы данных", "avro": "Базы данных",
    # шрифты
    "ttf": "Шрифты", "otf": "Шрифты", "woff": "Шрифты", "woff2": "Шрифты", "ttc": "Шрифты",
    # образы
    "iso": "Образы дисков", "dmg": "Образы дисков", "vhd": "Образы дисков", "vhdx": "Образы дисков",
    "vmdk": "Образы дисков", "qcow2": "Образы дисков", "wim": "Образы дисков", "e01": "Образы дисков",
}

EXT_OPENERS = {
    "zip": "Проводник Windows, 7-Zip, WinRAR", "rar": "7-Zip, WinRAR", "7z": "7-Zip",
    "gz": "7-Zip, WinRAR", "tar": "7-Zip, WinRAR", "bz2": "7-Zip", "xz": "7-Zip",
    "cab": "Проводник Windows, 7-Zip", "iso": "Проводник Windows (подключить), 7-Zip, UltraISO",
    "dmg": "macOS, 7-Zip", "wim": "7-Zip, DISM",
    "pdf": "Adobe Acrobat Reader, браузер, SumatraPDF", "doc": "Microsoft Word, LibreOffice Writer",
    "docx": "Microsoft Word, LibreOffice Writer", "xls": "Microsoft Excel, LibreOffice Calc",
    "xlsx": "Microsoft Excel, LibreOffice Calc", "ppt": "Microsoft PowerPoint, LibreOffice Impress",
    "pptx": "Microsoft PowerPoint, LibreOffice Impress", "rtf": "WordPad, Word, LibreOffice",
    "chm": "Просмотрщик CHM (hh.exe)", "djvu": "DjVu-просмотрщик (WinDjView)",
    "epub": "Calibre, SumatraPDF, Thorium", "ps": "Ghostscript, Adobe Acrobat, SumatraPDF",
    "png": "Просмотр фотографий Windows, Photoshop, GIMP", "jpg": "Просмотр фотографий Windows, Photoshop",
    "jpeg": "Просмотр фотографий Windows, Photoshop", "gif": "Браузер, Просмотр фотографий",
    "bmp": "Просмотр фотографий Windows, Paint", "tif": "Просмотр фотографий, Photoshop, GIMP",
    "tiff": "Просмотр фотографий, Photoshop, GIMP", "webp": "Браузер, Просмотр фотографий, GIMP",
    "psd": "Adobe Photoshop, GIMP, Krita", "heic": "Просмотр фотографий Windows (HEIF), Photoshop",
    "ico": "Проводник Windows, Paint", "svg": "Браузер, Inkscape",
    "mp3": "Проигрыватель Windows Media, VLC, AIMP", "flac": "VLC, foobar2000, AIMP",
    "wav": "Проигрыватель Windows Media, Audacity, VLC", "ogg": "VLC, foobar2000",
    "m4a": "Проигрыватель Windows Media, VLC, iTunes", "wma": "Проигрыватель Windows Media, VLC",
    "aiff": "VLC, Audacity", "mid": "Проигрыватель Windows Media, VLC",
    "mp4": "VLC, Проигрыватель Windows Media, Kinoplayer", "mkv": "VLC, mpv, MPC-HC",
    "webm": "VLC, браузер, mpv", "avi": "VLC, Проигрыватель Windows Media", "mov": "VLC, QuickTime",
    "wmv": "Проигрыватель Windows Media, VLC", "flv": "VLC, mpv", "mpg": "VLC, Проигрыватель Windows Media",
    "exe": "Windows (запуск)", "dll": "Не запускается напрямую; Dependency Walker, PE-bear",
    "msi": "Windows Installer (двойной клик)", "apk": "Android; 7-Zip для распаковки",
    "jar": "Java (java -jar), 7-Zip", "ttf": "Просмотр шрифтов Windows", "otf": "Просмотр шрифтов Windows",
    "woff": "Браузер", "woff2": "Браузер", "sqlite": "DB Browser for SQLite, DBeaver",
    "db": "DB Browser for SQLite / соответствующая СУБД", "mdb": "Microsoft Access",
    "accdb": "Microsoft Access", "pst": "Microsoft Outlook", "ost": "Microsoft Outlook",
    "parquet": "DuckDB, Spark, parquet-tools", "avro": "DuckDB, Spark, avro-tools",
    "pyc": "Python (интерпретатор)", "class": "Java, JD-GUI", "dex": "jadx, apktool",
    "wasm": "Браузер, Node.js, wasmtime", "elf": "Linux; readelf, objdump",
    "ttc": "Просмотр шрифтов Windows", "e01": "EnCase, FTK Imager, Autopsy",
    "vhd": "Проводник Windows (подключить), VirtualBox", "vhdx": "Проводник Windows (подключить), Hyper-V",
    "vmdk": "VMware, VirtualBox", "qcow2": "QEMU, virt-manager",
}


def parse_hex(h):
    """Возвращает (bytes_with_wildcards, длина) или None."""
    if not isinstance(h, str):
        return None
    parts = h.replace(",", " ").split()
    out = []
    for p in parts:
        if p in ("***or***", "or", "|", "/"):
            continue
        if len(p) not in (2, 4):
            return None
        if len(p) == 4:  # склеенные байты без пробелов
            out.extend([p[0:2], p[2:4]])
        else:
            out.append(p)
    if not out or len(out) > 64:
        return None
    norm = []
    for b in out:
        b = b.upper()
        if not re.fullmatch(r"[0-9A-F?]{2}", b):
            return None
        norm.append(b)
    if all(c == "?" for c in norm[0]):
        return None  # сигнатура, начинающаяся с полностью неизвестного байта, бесполезна
    if len(norm) < 2:
        return None
    # сигнатура, состоящая только из нулевых байтов, ничего не отличает:
    # она матчится на любой файл с обнулённой областью (системная зона ISO/UDF/NRG/DMG)
    if all(b == "00" for b in norm):
        return None
    return norm


def key(hexbytes, offset):
    return " ".join(hexbytes) + "@" + str(offset)


def load_json(name):
    path = os.path.join(HERE, name)
    if not os.path.exists(path):
        return []
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def ext_clean(exts):
    if isinstance(exts, str):
        exts = re.split(r"[\s,;]+", exts)
    res = []
    for e in exts or []:
        e = str(e).strip().lower().lstrip(".")
        if not e or e in ("n/a", "none", "??", "unknown", "-"):
            continue
        if re.fullmatch(r"[a-z0-9_+.\-]{1,12}", e) and e not in res:
            res.append(e)
    return res


def int_offset(o):
    if isinstance(o, int):
        return o if o >= 0 else None
    if isinstance(o, str):
        s = o.strip()
        if re.fullmatch(r"\d+", s):
            return int(s)
        if re.fullmatch(r"0x[0-9a-fA-F]+", s):
            return int(s, 16)
    return None


def build():
    rows = []
    seen = set()
    curated_keys = []

    for item in CURATED:
        h, off, exts, name, openers, cat = item
        hb = parse_hex(h)
        if hb is None:
            print("ПРОПУЩЕНО (плохой hex):", item)
            continue
        k = key(hb, off)
        if k in seen:
            print("ДУБЛЬ:", item)
            continue
        seen.add(k)
        curated_keys.append(k)
        rows.append({
            "hex": " ".join(hb), "offset": off, "exts": ext_clean(exts),
            "name": name, "openers": openers, "category": cat, "src": "curated",
        })

    added_ext = 0
    dropped = 0
    curated_pairs = []
    for r in rows:
        if r["src"] == "curated":
            curated_pairs.append((r["hex"].split(), r["offset"], set(r["exts"])))

    for src in ("wiki_sigs.json", "gck_sigs.json"):
        for item in load_json(src):
            hb = parse_hex(item.get("hex"))
            off = int_offset(item.get("offset"))
            if hb is None or off is None or off > 65536:
                continue
            k = key(hb, off)
            if k in seen:
                continue
            seen.add(k)
            exts = ext_clean(item.get("ext"))
            # отбрасываем склеенные строки источников: сигнатура продолжает курируемую,
            # но расширения не совпадают ни с одним из ожидаемых
            bad = False
            for ch, coff, cext in curated_pairs:
                if coff != off or len(ch) >= len(hb):
                    continue
                if hb[:len(ch)] == ch and cext and exts and not (cext & set(exts)):
                    bad = True
                    break
            if bad:
                dropped += 1
                continue
            desc = (item.get("desc") or "").strip()
            desc = re.sub(r"\s+", " ", desc)
            if len(desc) > 160:
                desc = desc[:157].rstrip() + "..."
            cat = "Прочее"
            for e in exts:
                if e in EXT_CATEGORY:
                    cat = EXT_CATEGORY[e]
                    break
            op = ""
            for e in exts:
                if e in EXT_OPENERS:
                    op = EXT_OPENERS[e]
                    break
            if not desc:
                desc = "Формат из расширенной базы сигнатур"
            rows.append({
                "hex": " ".join(hb), "offset": off, "exts": exts,
                "name": desc, "openers": op, "category": cat, "src": src,
            })
            added_ext += 1

    # проверка: какие курируемые сигнатуры не подтверждены источниками
    src_keys = set()
    for src in ("wiki_sigs.json", "gck_sigs.json"):
        for item in load_json(src):
            hb = parse_hex(item.get("hex"))
            off = int_offset(item.get("offset"))
            if hb is not None and off is not None:
                src_keys.add(key(hb, off))
    unconfirmed = [r for r in rows if r["src"] == "curated" and key(r["hex"].split(), r["offset"]) not in src_keys]

    # статистика
    print("Курируемых записей: %d" % len(curated_keys))
    print("Добавлено из Wikipedia/GCK: %d" % added_ext)
    print("Всего: %d" % len(rows))
    print("Не подтверждено внешними источниками: %d" % len(unconfirmed))
    for r in unconfirmed:
        print("   ? %-40s %-16s %s" % (r["hex"], r["name"][:28], ",".join(r["exts"])))

    # CSV
    csv_path = os.path.join(HERE, "..", "signatures.csv")
    with open(csv_path, "w", encoding="utf-8-sig", newline="") as f:
        f.write("hex;offset;extensions;name;openers;category;source\n")
        for r in rows:
            f.write("%s;%d;%s;%s;%s;%s;%s\n" % (
                r["hex"], r["offset"], ",".join(r["exts"]),
                r["name"].replace(";", ","), r["openers"].replace(";", ","),
                r["category"], r["src"]))

    # C++ header
    def esc(s):
        return s.replace("\\", "\\\\").replace('"', '\\"')

    lines = []
    lines.append("// Автоматически сгенерировано build_db.py. Не редактировать вручную.")
    lines.append("#pragma once")
    lines.append("")
    lines.append("struct SigDef {")
    lines.append("    const wchar_t* hex;")
    lines.append("    int offset;")
    lines.append("    const wchar_t* exts;")
    lines.append("    const wchar_t* name;")
    lines.append("    const wchar_t* openers;")
    lines.append("    const wchar_t* category;")
    lines.append("};")
    lines.append("")
    lines.append("static const SigDef kSigDefs[] = {")
    for r in rows:
        lines.append('    { L"%s", %d, L"%s", L"%s", L"%s", L"%s" },' % (
            esc(r["hex"]), r["offset"], esc(",".join(r["exts"])),
            esc(r["name"]), esc(r["openers"]), esc(r["category"])))
    lines.append("};")
    lines.append("static const int kSigCount = %d;" % len(rows))
    lines.append("static const int kCuratedCount = %d;" % len(curated_keys))
    lines.append("")

    hdr_path = os.path.join(HERE, "..", "signatures_db.h")
    with open(hdr_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print("Записано:", os.path.abspath(hdr_path))
    print("Записано:", os.path.abspath(csv_path))


if __name__ == "__main__":
    build()
