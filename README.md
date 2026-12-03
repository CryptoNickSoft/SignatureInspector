# SignatureInspector

Определитель формата файла по сигнатуре для Windows. Программа смотрит на первые байты файла, а не на расширение, и подсказывает, что это за файл и чем его открыть.

![Скриншот](docs/screenshot-dark.png)

## Возможности

- **База из 828 сигнатур** — от PNG и PDF до RAW-форматов, баз данных, шрифтов, образов дисков, Android-разделов, прошивок Rockchip/Allwinner/Amlogic/Qualcomm, 3D-моделей и форматов по данным libmagic.
- **Перетаскивание файла** в окно или выбор через диалог.
- **Уточняющие проверки**: ZIP-контейнеры (DOCX, XLSX, PPTX, EPUB, APK, JAR), OLE2 (DOC, XLS, PPT, MSI), `ftyp` (MP4, MOV, HEIC, AVIF, CR3), RIFF (WAV, AVI, WebP), Matroska, MPEG-TS, PE32/PE32+ и текстовые форматы.
- **Проверка расширения**: предупреждает, если содержимое не соответствует имени файла.
- **Тёмная и светлая темы** с следованием системной; переключение в системном меню окна (правый клик по иконке).
- **Настройки в INI** рядом с программой: положение и размеры окон, режим темы.
- **Справка в формате CHM** — 12 разделов, оглавление, указатель и поиск.
- **Командная строка** для пакетной проверки.

## Поддерживаемые форматы

Изображения, аудио, видео, документы, архивы, исполняемые файлы, базы данных, шрифты, образы дисков, сертификаты, исходный код, конфигурации (INI), файлы реестра (REG), скрипты (AutoIt, PureBasic, PowerShell и др.).

## Скриншоты

| Тёмная тема | Светлая тема |
|---|---|
| ![Тёмная](docs/screenshot-dark.png) | ![Светлая](docs/screenshot-light.png) |

## Использование

1. Перетащите файл в верхнюю область окна.
2. Прочитайте название формата, расширения и список программ в строке «Чем открыть».
3. При необходимости нажмите «Копировать отчёт» или откройте «Базу сигнатур».

В системном меню окна (правый клик по иконке заголовка или Alt+Space) есть подменю **«Тема»**: «Как в системе», «Светлая», «Тёмная». Выбор запоминается.

## Командная строка

```bat
SignatureInspector.exe "C:\files\photo.bin"
SignatureInspector.exe --dump "C:\files\data.bin" "C:\temp\report.txt"
```

`--dump` определяет файл без показа окна и сохраняет отчёт в UTF-8.

## Скачать

Готовые сборки — в разделе [Releases](../../releases): архив с версиями x86 и x64 и файлом справки.

## Сборка

Требования: Visual Studio Build Tools с рабочей нагрузкой C++ и (для справки) HTML Help Workshop.

```bat
src\build.bat        :: x64  -> src\SignatureInspector_x64.exe
src\build_x86.bat    :: x86  -> src\SignatureInspector.exe
src\help\build_help.bat  :: CHM -> src\SignatureInspector.chm
```

Скрипты сами находят Visual Studio через `vswhere.exe`.

## Структура репозитория

```
src/
  main.cpp            интерфейс, чтение файла, движок сравнения
  signatures_db.h     сгенерированная таблица сигнатур
  signatures.csv      та же база для просмотра и правки
  app.ico, app.rc, app.manifest
  build.bat, build_x86.bat
  research/           источники и генератор базы
  help/               исходники справки
docs/                 скриншоты
```

## Расширение базы

1. Добавьте запись в `src/research/curated.py`.
2. Выполните `python src/research/build_db.py` — обновятся `signatures_db.h` и `signatures.csv`.
3. Пересоберите программу.

## Источники

База сигнатур собрана из открытых таблиц и выверена вручную:

- [List of file signatures — Wikipedia](https://en.wikipedia.org/wiki/List_of_file_signatures)
- [GCK's File Signatures Table — Gary Kessler](https://www.garykessler.net/library/file_sigs_GCK_latest.html)
- [File Signature Database — SEARCH](https://filesig.search.org/)
- [libmagic / file (BSD-2-Clause)](https://github.com/file/file) — заголовочные сигнатуры offset 0

Описания форматов, категории и списки программ написаны для проекта; тексты источников не копировались. Сами сигнатуры — фактические данные (последовательности байт).

## Версия

1.1.1

## Лицензия

Проект распространяется по лицензии MIT — см. [LICENSE](LICENSE).
