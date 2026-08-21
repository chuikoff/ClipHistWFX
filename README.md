# ClipHist 0.1

<p align="center">
  <img src="res/cliphist-128.png" width="128" height="128" alt="Иконка ClipHist">
</p>

**WFX-плагин Total Commander**, который показывает историю буфера обмена Windows (**Win+V**) как папку с файлами.

Используется официальный WinRT API `Clipboard.GetHistoryItemsAsync()`, а не разбор скрытого кэша на диске.

[![release](https://img.shields.io/github/v/release/chuikoff/ClipHistWFX)](https://github.com/chuikoff/ClipHistWFX/releases)

## Установка

1. Скачайте `ClipHist-0.1.0.zip` со страницы [Releases](https://github.com/chuikoff/ClipHistWFX/releases).
2. Откройте zip в Total Commander — подхватится `pluginst.inf`.
3. Либо: **Конфигурация → Настройки → Плагины → Плагины файловой системы → Добавить** → `ClipHist.wfx64`.
4. Откройте **Сетевое окружение** → **Clipboard History**.

Нужен **64-битный Total Commander** и **Windows 10 1809+** / **Windows 11**. Историю буфера надо включить: нажмите **Win+V**.

## Что умеет

Каждый элемент истории становится файлом:

| Что скопировали | Файл |
| --- | --- |
| Текст | `.txt` (UTF-8) |
| Скриншот / картинка | `.png` |
| Только HTML | `.html` |
| Ссылка | `.url` |
| Файлы из Проводника | `.txt` со списком путей |

Самый новый элемент — `01  ...`.

| Клавиша | Действие |
| --- | --- |
| Enter | Сделать элемент текущим буфером (как клик в Win+V) |
| F3 | Посмотреть содержимое |
| F5 | Скопировать на диск как обычный файл |
| F8 | Удалить из истории Windows |
| Alt+Enter | Свойства |
| F2 | Обновить |

Если перекинуть файл *в* эту папку, он попадёт в буфер и в историю.

В командной строке TC, стоя в папке плагина:

- `clear` — очистить историю (закреплённые обычно остаются)
- `help` — показать справку

## Ограничения

- Windows хранит около **25** элементов.
- Публичный API **не говорит**, какой клип закреплён кнопкой-пин.
- «Чувствительные» копирования (например часть паролей) могут не попадать в историю.
- Облачные клипы с других устройств видны, только если включена синхронизация буфера.

## Сборка

Visual Studio 2022 Build Tools + Windows 10/11 SDK (заголовки C++/WinRT).

```bat
build.bat
```

`bin\cliphist-dump.exe` печатает ту же историю в консоль.

Исходник иконки — `res/source.jpg`. Пересобрать PNG/ICO:

```bat
python tools\make_ico.py
```

## Лицензия

MIT. См. [LICENSE](LICENSE).

## Поддержка

Если модуль помог — можно поддержать автора на Boosty:

**[Поддержать на Boosty](https://boosty.to/chuikoff)**

---

**ClipHist** is a Total Commander WFX plugin that shows Windows clipboard history (Win+V) as a folder of files.
