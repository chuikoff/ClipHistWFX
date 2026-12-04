# ClipHist

<p align="center">
  <img src="res/cliphist-128.png" width="128" height="128" alt="ClipHist icon">
</p>

[Русский](#русский) · [English](#english)

[![Release](https://img.shields.io/github/v/release/chuikoff/ClipHistWFX)](https://github.com/chuikoff/ClipHistWFX/releases)
[![License: MIT](https://img.shields.io/github/license/chuikoff/ClipHistWFX)](LICENSE)
[![Total Commander](https://img.shields.io/badge/Total%20Commander-WFX-green.svg)](https://www.ghisler.com/)
[![Windows](https://img.shields.io/badge/Windows-x86%20%7C%20x64-lightgrey.svg)](#)

Плагин файловой системы Total Commander: история буфера обмена Windows (Win+V) как папка с файлами.  
Total Commander file system plugin: the Windows clipboard history (Win+V) as a folder of files.

---

## Русский

**WFX-плагин Total Commander**, который показывает историю буфера обмена Windows (**Win+V**) как папку с файлами.

Используется официальный WinRT API `Clipboard.GetHistoryItemsAsync()`, а не разбор скрытого кэша на диске.

### Возможности

Каждый элемент истории становится файлом:

| Что скопировали | Файл |
| --- | --- |
| Текст | `.txt` (UTF-8, можно сменить в ini) |
| Скриншот / картинка | `.png` |
| Только HTML | `.html` |
| Ссылка | `.url` |
| Файлы из Проводника | `.txt` со списком путей |

Самый новый элемент — `01  ...`.

Если перекинуть файл *в* эту папку, он попадёт в буфер и в историю. Картинки копируются как картинки, `.txt`/`.html`/`.url` — как текст, остальные файлы — как файлы.

### Требования

- Total Commander **32- или 64-бит** (в архиве `ClipHist.wfx` и `ClipHist.wfx64`).
- **Windows 10 1809+** / **Windows 11**.
- Историю буфера надо включить: нажмите **Win+V**.

### Установка

1. Скачайте `ClipHist-<версия>.zip` со страницы [Releases](https://github.com/chuikoff/ClipHistWFX/releases).
2. Откройте zip в Total Commander — подхватится `pluginst.inf`. 32-битный TC ставит `ClipHist.wfx`, 64-битный — `ClipHist.wfx64`.
3. Либо: **Конфигурация → Настройки → Плагины → Плагины файловой системы → Добавить** → `ClipHist.wfx` или `ClipHist.wfx64`.
4. Откройте **Сетевое окружение** → **Clipboard History**.

### Использование

| Клавиша | Действие |
| --- | --- |
| Enter | Сделать элемент текущим буфером (как клик в Win+V) |
| F3 | Посмотреть содержимое |
| F5 | Скопировать на диск как обычный файл |
| F8 | Удалить из истории Windows |
| Alt+Enter | Свойства |
| F2 | Обновить |

В командной строке TC, стоя в папке плагина:

- `clear` — очистить историю (закреплённые обычно остаются)
- `help` — показать справку

### Настройки

Кодировка экспортируемых `.txt` по умолчанию UTF-8 с BOM. Рядом с плагином можно положить `ClipHist.ini`:

```ini
[ClipHist]
TextEncoding=utf-8
```

Допустимо: `utf-8`, `ansi` (системная кодовая страница), `utf-16`.

### Ограничения

- Windows хранит около **25** элементов.
- Публичный API **не говорит**, какой клип закреплён кнопкой-пин.
- «Чувствительные» копирования (например часть паролей) могут не попадать в историю.
- Облачные клипы с других устройств видны, только если включена синхронизация буфера.

### Сборка

Visual Studio 2022 Build Tools + Windows 10/11 SDK (заголовки C++/WinRT).

```bat
build.bat
```

Собирает `ClipHist.wfx` (x86) и `ClipHist.wfx64` (x64). `bin\cliphist-dump.exe` печатает ту же историю в консоль.

Исходник иконки — `res/source.jpg`. Пересобрать PNG/ICO:

```bat
python tools\make_ico.py
```

### Лицензия

MIT, текст в файле [LICENSE](LICENSE).

---

## English

**Total Commander WFX plugin** that shows the Windows clipboard history (**Win+V**) as a folder of files.

Uses the public WinRT API `Clipboard.GetHistoryItemsAsync()`, not an undocumented disk cache.

### Features

Each history item becomes a file:

| Clipboard data | File |
| --- | --- |
| Text | `.txt` (UTF-8, configurable) |
| Screenshot / bitmap | `.png` |
| HTML only | `.html` |
| Link | `.url` |
| Copied files | `.txt` with paths |

Newest item is `01  ...`.

Copy a file *into* this folder to place it on the clipboard (and therefore into history). Images are copied as bitmaps, `.txt`/`.html`/`.url` as text, other files as files.

### Requirements

- **32- or 64-bit** Total Commander (the archive contains `ClipHist.wfx` and `ClipHist.wfx64`).
- **Windows 10 1809+** / **Windows 11**.
- History must be on: press **Win+V**.

### Install

1. Download `ClipHist-<version>.zip` from [Releases](https://github.com/chuikoff/ClipHistWFX/releases).
2. Open the zip in Total Commander — it will pick up `pluginst.inf`. 32-bit TC installs `ClipHist.wfx`, 64-bit installs `ClipHist.wfx64`.
3. Or: **Configuration → Options → Plugins → File system plugins → Add** → `ClipHist.wfx` or `ClipHist.wfx64`.
4. Open **Network Neighborhood** → **Clipboard History**.

### Usage

| Key | Action |
| --- | --- |
| Enter | Put this item back on the current clipboard (same as clicking it in Win+V) |
| F3 | View exported content |
| F5 | Copy out as a real file |
| F8 | Delete from Windows clipboard history |
| Alt+Enter | Properties |
| F2 | Refresh |

In the TC command line, while you are in this folder:

- `clear` — clear history (pinned items usually remain)
- `help` — show the readme

### Settings

Exported `.txt` is UTF-8 with BOM by default. Optional `ClipHist.ini` next to the plugin:

```ini
[ClipHist]
TextEncoding=utf-8
```

Values: `utf-8`, `ansi` (system code page), `utf-16`.

### Limitations

- Windows keeps about **25** items.
- The public API does **not** say which items are pinned.
- Sensitive copies may never enter history.
- Cloud-roamed clips appear only if clipboard sync is on.

### Build

Visual Studio 2022 Build Tools + Windows 10/11 SDK (C++/WinRT headers).

```bat
build.bat
```

Produces `ClipHist.wfx` (x86) and `ClipHist.wfx64` (x64). `bin\cliphist-dump.exe` prints the same history to the console.

Icon source is `res/source.jpg`. Rebuild PNG/ICO with:

```bat
python tools\make_ico.py
```

### License

MIT, see [LICENSE](LICENSE).

---

## Support / Поддержка

Если модуль помог — можно поддержать автора на Boosty.  
If this module helped you, you can support the author on Boosty:

**[Поддержать на Boosty / Support on Boosty](https://boosty.to/chuikoff)**
