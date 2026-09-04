# Changelog

## 0.1.2

- 32-bit Total Commander accepts the plugin (ANSI exports `FsInit` / `FsFindFirst` / `FsFindNext`)
- `pluginst.inf` names both `ClipHist.wfx` and `ClipHist.wfx64`
- Optional `ClipHist.ini` `TextEncoding=utf-8|ansi|utf-16` for exported `.txt`
- Dropping a non-text file into the folder puts the file on the clipboard, not garbled text
- Custom columns no longer overflow on long Preview/Formats values
- PNG listing size matches the exported file; RTF is written without a UTF-8 BOM
- Help file export shows the real history/roaming status

## 0.1.1

- 32-bit plugin: `ClipHist.wfx` (alongside `ClipHist.wfx64`)

## 0.1.0

First public release.

- List Windows clipboard history (Win+V) as files in Total Commander
- Export text, images, HTML, links, and copied file paths
- Enter restores an item to the current clipboard
- Delete / clear history
- Drop a file into the folder to put it on the clipboard
- Custom columns: Type, Preview, Formats
- Thumbnails for image clips
- Plugin icon in Network Neighborhood
