#pragma once

#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

enum class ClipKind {
    Text,
    Html,
    Rtf,
    Image,
    Url,
    Files,
    Other,
    Help
};

enum class TextFileEncoding {
    Utf8Bom,
    Ansi,
    Utf16Le
};

struct ClipEntry {
    std::wstring id;
    std::wstring fileName;
    std::wstring typeName;
    std::wstring preview;
    std::wstring formats;
    ClipKind kind = ClipKind::Other;
    FILETIME timestamp{};
    uint64_t size = 0;
    bool isHelp = false;
};

struct HistorySnapshot {
    bool historyEnabled = false;
    bool roamingEnabled = false;
    std::wstring error;
    std::vector<ClipEntry> items;
};

HistorySnapshot LoadHistory();
bool SaveEntryToFile(const std::wstring& id, const std::wstring& localPath, std::wstring& error);
bool DeleteEntry(const std::wstring& id, std::wstring& error);
bool SetEntryAsCurrent(const std::wstring& id, std::wstring& error);
bool ClearClipHistory(std::wstring& error);
bool PutTextOnClipboard(const std::wstring& text, std::wstring& error);
bool PutImageFileOnClipboard(const std::wstring& path, std::wstring& error);
bool PutStorageFileOnClipboard(const std::wstring& path, std::wstring& error);
bool ExportEntryPngToTemp(const std::wstring& id, std::wstring& tempPath, std::wstring& error);
std::wstring HelpText(bool enabled, bool roaming, const std::wstring& error);
std::wstring FormatProperties(const ClipEntry& entry);
bool IsImageFileName(const std::wstring& path);
bool IsTextFileName(const std::wstring& path);
bool ReadUtf8File(const std::wstring& path, std::wstring& text);
bool ReadTextFile(const std::wstring& path, std::wstring& text);
bool WriteUtf8File(const std::wstring& path, const std::wstring& text);
bool WriteTextFile(const std::wstring& path, const std::wstring& text);
bool WriteBytes(const std::wstring& path, const void* data, DWORD size);
void LoadTextEncodingSettings();
void SetTextFileEncoding(TextFileEncoding encoding);
TextFileEncoding GetTextFileEncoding();
std::wstring Utf8ToWide(const std::string& utf8);
std::string WideToUtf8(const std::wstring& wide);
