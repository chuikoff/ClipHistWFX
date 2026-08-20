#include "clipboard.h"
#include "fsplugin.h"

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {

int g_pluginNr = 0;
tProgressProcW g_progressProc = nullptr;
tLogProcW g_logProc = nullptr;
tRequestProcW g_requestProc = nullptr;

std::mutex g_mutex;
HistorySnapshot g_snap;

struct FindContext {
    std::vector<ClipEntry> items;
    size_t index = 0;
};

void LogMessage(int type, const std::wstring& text) {
    if (!g_logProc) {
        return;
    }
    std::wstring copy = text;
    g_logProc(g_pluginNr, type, copy.data());
}

void ShowMessage(const std::wstring& title, const std::wstring& text) {
    if (!g_requestProc) {
        MessageBoxW(nullptr, text.c_str(), title.c_str(), MB_OK | MB_ICONINFORMATION);
        return;
    }
    std::wstring titleCopy = title;
    std::wstring textCopy = text;
    wchar_t answer[16] = {};
    g_requestProc(g_pluginNr, RT_MsgOK, titleCopy.data(), textCopy.data(), answer, 16);
}

bool AskYesNo(const std::wstring& title, const std::wstring& text) {
    if (!g_requestProc) {
        return MessageBoxW(nullptr, text.c_str(), title.c_str(), MB_YESNO | MB_ICONQUESTION) == IDYES;
    }
    std::wstring titleCopy = title;
    std::wstring textCopy = text;
    wchar_t answer[16] = {};
    return g_requestProc(g_pluginNr, RT_MsgYesNo, titleCopy.data(), textCopy.data(), answer, 16) == TRUE;
}

std::wstring NormalizePath(const wchar_t* path) {
    std::wstring value = path ? path : L"";
    for (wchar_t& c : value) {
        if (c == L'/') {
            c = L'\\';
        }
    }
    while (value.size() > 1 && value.back() == L'\\') {
        value.pop_back();
    }
    if (value.empty()) {
        value = L"\\";
    }
    return value;
}

std::wstring BaseName(const wchar_t* remote) {
    std::wstring path = NormalizePath(remote);
    const size_t pos = path.find_last_of(L'\\');
    if (pos == std::wstring::npos) {
        return path;
    }
    return path.substr(pos + 1);
}

bool IsRootPath(const std::wstring& path) {
    return path == L"\\" || path.empty();
}

HistorySnapshot RefreshSnapshot() {
    HistorySnapshot snap = LoadHistory();
    std::lock_guard<std::mutex> lock(g_mutex);
    g_snap = snap;
    return snap;
}

ClipEntry FindCached(const wchar_t* remote) {
    const std::wstring name = BaseName(remote);
    std::lock_guard<std::mutex> lock(g_mutex);
    for (const auto& item : g_snap.items) {
        if (_wcsicmp(item.fileName.c_str(), name.c_str()) == 0) {
            return item;
        }
    }
    return {};
}

void FillFindData(WIN32_FIND_DATAW& findData, const ClipEntry& entry) {
    ZeroMemory(&findData, sizeof(findData));
    wcsncpy_s(findData.cFileName, entry.fileName.c_str(), _TRUNCATE);
    findData.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
    if (entry.isHelp) {
        findData.dwFileAttributes |= FILE_ATTRIBUTE_READONLY;
    }
    findData.ftLastWriteTime = entry.timestamp;
    findData.ftCreationTime = entry.timestamp;
    findData.ftLastAccessTime = entry.timestamp;
    findData.nFileSizeLow = static_cast<DWORD>(entry.size);
    findData.nFileSizeHigh = static_cast<DWORD>(entry.size >> 32);
}

bool Progress(const wchar_t* source, const wchar_t* target, int percent) {
    if (!g_progressProc) {
        return false;
    }
    return g_progressProc(g_pluginNr, const_cast<wchar_t*>(source), const_cast<wchar_t*>(target), percent) == 1;
}

void CopyWideField(void* dest, const std::wstring& value, int maxlen) {
    if (!dest || maxlen <= 0) {
        return;
    }
    wcsncpy_s(static_cast<wchar_t*>(dest), maxlen, value.c_str(), _TRUNCATE);
}

void CopyAnsiField(char* dest, const std::wstring& value, int maxlen) {
    if (!dest || maxlen <= 0) {
        return;
    }
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, dest, maxlen, nullptr, nullptr);
}

constexpr int kFieldType = 0;
constexpr int kFieldPreview = 1;
constexpr int kFieldFormats = 2;
constexpr int kFieldCount = 3;

} // namespace

extern "C" {

int __stdcall FsInitW(int PluginNr, tProgressProcW pProgressProcW,
    tLogProcW pLogProcW, tRequestProcW pRequestProcW) {
    g_pluginNr = PluginNr;
    g_progressProc = pProgressProcW;
    g_logProc = pLogProcW;
    g_requestProc = pRequestProcW;
    return 0;
}

void __stdcall FsGetDefRootName(char* DefRootName, int maxlen) {
    strncpy_s(DefRootName, maxlen, "Clipboard History", _TRUNCATE);
}

HANDLE __stdcall FsFindFirstW(WCHAR* Path, WIN32_FIND_DATAW* FindData) {
    if (!FindData) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }

    const std::wstring path = NormalizePath(Path);
    if (!IsRootPath(path)) {
        SetLastError(ERROR_FILE_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }

    auto ctx = std::make_unique<FindContext>();
    ctx->items = RefreshSnapshot().items;
    if (ctx->items.empty() || ctx->index >= ctx->items.size()) {
        SetLastError(ERROR_NO_MORE_FILES);
        return INVALID_HANDLE_VALUE;
    }

    FillFindData(*FindData, ctx->items[ctx->index++]);
    return reinterpret_cast<HANDLE>(ctx.release());
}

BOOL __stdcall FsFindNextW(HANDLE Hdl, WIN32_FIND_DATAW* FindData) {
    auto* ctx = reinterpret_cast<FindContext*>(Hdl);
    if (!ctx || !FindData) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    if (ctx->index >= ctx->items.size()) {
        SetLastError(ERROR_NO_MORE_FILES);
        return FALSE;
    }
    FillFindData(*FindData, ctx->items[ctx->index++]);
    return TRUE;
}

int __stdcall FsFindClose(HANDLE Hdl) {
    delete reinterpret_cast<FindContext*>(Hdl);
    return 0;
}

int __stdcall FsGetFileW(WCHAR* RemoteName, WCHAR* LocalName, int CopyFlags, RemoteInfoStruct* /*ri*/) {
    if (!RemoteName || !LocalName) {
        return FS_FILE_READERROR;
    }

    if (!(CopyFlags & FS_COPYFLAGS_OVERWRITE)) {
        if (GetFileAttributesW(LocalName) != INVALID_FILE_ATTRIBUTES) {
            return FS_FILE_EXISTS;
        }
    }

    const ClipEntry entry = FindCached(RemoteName);
    if (entry.id.empty()) {
        RefreshSnapshot();
    }
    const ClipEntry found = entry.id.empty() ? FindCached(RemoteName) : entry;
    if (found.id.empty()) {
        return FS_FILE_NOTFOUND;
    }

    if (Progress(RemoteName, LocalName, 0)) {
        return FS_FILE_USERABORT;
    }

    std::wstring error;
    if (!SaveEntryToFile(found.id, LocalName, error)) {
        LogMessage(MSGTYPE_IMPORTANTERROR, error);
        return FS_FILE_READERROR;
    }

    if (Progress(RemoteName, LocalName, 100)) {
        return FS_FILE_USERABORT;
    }

    if ((CopyFlags & FS_COPYFLAGS_MOVE) && !found.isHelp) {
        std::wstring delError;
        DeleteEntry(found.id, delError);
    }
    return FS_FILE_OK;
}

int __stdcall FsPutFileW(WCHAR* LocalName, WCHAR* /*RemoteName*/, int /*CopyFlags*/) {
    if (!LocalName) {
        return FS_FILE_READERROR;
    }

    std::wstring error;
    bool ok = false;
    if (IsImageFileName(LocalName)) {
        ok = PutImageFileOnClipboard(LocalName, error);
    } else {
        std::wstring text;
        if (ReadUtf8File(LocalName, text)) {
            ok = PutTextOnClipboard(text, error);
        } else {
            ok = PutStorageFileOnClipboard(LocalName, error);
        }
    }

    if (!ok) {
        LogMessage(MSGTYPE_IMPORTANTERROR, error);
        return FS_FILE_READERROR;
    }
    LogMessage(MSGTYPE_OPERATIONCOMPLETE, L"Copied to clipboard history");
    return FS_FILE_OK;
}

BOOL __stdcall FsDeleteFileW(WCHAR* RemoteName) {
    if (!RemoteName) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }

    ClipEntry entry = FindCached(RemoteName);
    if (entry.id.empty()) {
        RefreshSnapshot();
        entry = FindCached(RemoteName);
    }
    if (entry.id.empty()) {
        SetLastError(ERROR_FILE_NOT_FOUND);
        return FALSE;
    }
    if (entry.isHelp) {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }

    std::wstring error;
    if (!DeleteEntry(entry.id, error)) {
        LogMessage(MSGTYPE_IMPORTANTERROR, error);
        SetLastError(ERROR_GEN_FAILURE);
        return FALSE;
    }
    return TRUE;
}

int __stdcall FsExecuteFileW(HWND MainWin, WCHAR* RemoteName, WCHAR* Verb) {
    const std::wstring verb = Verb ? Verb : L"open";
    const std::wstring path = NormalizePath(RemoteName);

    if (_wcsicmp(verb.c_str(), L"properties") == 0 && IsRootPath(path)) {
        HistorySnapshot snap;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            snap = g_snap;
        }
        if (snap.items.empty()) {
            snap = LoadHistory();
        }
        ShowMessage(L"Clipboard History", HelpText(snap.historyEnabled, snap.roamingEnabled, snap.error));
        return FS_EXEC_OK;
    }

    if (_wcsnicmp(verb.c_str(), L"quote ", 6) == 0) {
        std::wstring command = verb.substr(6);
        while (!command.empty() && command.front() == L' ') {
            command.erase(command.begin());
        }
        if (_wcsicmp(command.c_str(), L"clear") == 0) {
            if (!AskYesNo(L"Clipboard History", L"Clear clipboard history?")) {
                return FS_EXEC_OK;
            }
            std::wstring error;
            if (!ClearClipHistory(error)) {
                ShowMessage(L"Clipboard History", error);
                return FS_EXEC_ERROR;
            }
            return FS_EXEC_OK;
        }
        if (_wcsicmp(command.c_str(), L"help") == 0) {
            HistorySnapshot snap = LoadHistory();
            ShowMessage(L"Clipboard History", HelpText(snap.historyEnabled, snap.roamingEnabled, snap.error));
            return FS_EXEC_OK;
        }
        ShowMessage(L"Clipboard History", L"Known commands: clear, help");
        return FS_EXEC_ERROR;
    }

    ClipEntry entry = FindCached(RemoteName);
    if (entry.id.empty()) {
        RefreshSnapshot();
        entry = FindCached(RemoteName);
    }
    if (entry.id.empty()) {
        return FS_EXEC_ERROR;
    }

    if (_wcsicmp(verb.c_str(), L"properties") == 0) {
        ShowMessage(L"Clipboard History", FormatProperties(entry));
        return FS_EXEC_OK;
    }

    if (_wcsicmp(verb.c_str(), L"open") == 0) {
        if (entry.isHelp) {
            return FS_EXEC_YOURSELF;
        }
        std::wstring error;
        if (!SetEntryAsCurrent(entry.id, error)) {
            ShowMessage(L"Clipboard History", error);
            return FS_EXEC_ERROR;
        }
        LogMessage(MSGTYPE_OPERATIONCOMPLETE, L"Set as current clipboard: " + entry.fileName);
        return FS_EXEC_OK;
    }

    (void)MainWin;
    return FS_EXEC_ERROR;
}

int __stdcall FsGetPreviewBitmapW(WCHAR* RemoteName, int /*width*/, int /*height*/, HBITMAP* ReturnedBitmap) {
    if (!RemoteName || !ReturnedBitmap) {
        return FS_BITMAP_NONE;
    }

    ClipEntry entry = FindCached(RemoteName);
    if (entry.id.empty()) {
        RefreshSnapshot();
        entry = FindCached(RemoteName);
    }
    if (entry.kind != ClipKind::Image) {
        return FS_BITMAP_NONE;
    }

    std::wstring tempPath;
    std::wstring error;
    if (!ExportEntryPngToTemp(entry.id, tempPath, error)) {
        return FS_BITMAP_NONE;
    }

    wcsncpy_s(RemoteName, MAX_PATH, tempPath.c_str(), _TRUNCATE);
    *ReturnedBitmap = nullptr;
    return FS_BITMAP_EXTRACT_YOURSELF_ANDDELETE | FS_BITMAP_CACHE;
}

int __stdcall FsContentGetSupportedField(int FieldIndex, char* FieldName, char* Units, int maxlen) {
    static const char* names[] = { "Type", "Preview", "Formats" };
    if (FieldIndex < 0 || FieldIndex >= kFieldCount) {
        return ft_nomorefields;
    }
    if (Units && maxlen > 0) {
        Units[0] = '\0';
    }
    if (FieldName && maxlen > 0) {
        strncpy_s(FieldName, maxlen, names[FieldIndex], _TRUNCATE);
    }
    return ft_stringw;
}

int __stdcall FsContentGetValueW(WCHAR* FileName, int FieldIndex, int /*UnitIndex*/, void* FieldValue,
    int maxlen, int /*flags*/) {
    if (!FileName || !FieldValue || FieldIndex < 0 || FieldIndex >= kFieldCount) {
        return ft_nosuchfield;
    }

    const ClipEntry entry = FindCached(FileName);
    if (entry.id.empty()) {
        return ft_fieldempty;
    }

    std::wstring value;
    switch (FieldIndex) {
    case kFieldType:
        value = entry.typeName;
        break;
    case kFieldPreview:
        value = entry.preview;
        break;
    case kFieldFormats:
        value = entry.formats;
        break;
    default:
        return ft_nosuchfield;
    }
    if (value.empty()) {
        return ft_fieldempty;
    }
    CopyWideField(FieldValue, value, maxlen);
    return ft_stringw;
}

int __stdcall FsContentGetValue(char* FileName, int FieldIndex, int UnitIndex, void* FieldValue,
    int maxlen, int flags) {
    if (!FileName) {
        return ft_nosuchfield;
    }
    wchar_t wideName[MAX_PATH] = {};
    MultiByteToWideChar(CP_UTF8, 0, FileName, -1, wideName, MAX_PATH);
    return FsContentGetValueW(wideName, FieldIndex, UnitIndex, FieldValue, maxlen, flags);
}

int __stdcall FsContentGetSupportedFieldFlags(int /*FieldIndex*/) {
    return 0;
}

int __stdcall FsContentGetDefaultSortOrder(int FieldIndex) {
    return FieldIndex == kFieldType ? 1 : 0;
}

BOOL __stdcall FsContentGetDefaultViewW(WCHAR* ViewContents, WCHAR* ViewHeaders, WCHAR* ViewWidths,
    WCHAR* ViewOptions, int maxlen) {
    if (!ViewContents || !ViewHeaders || !ViewWidths || !ViewOptions || maxlen <= 0) {
        return FALSE;
    }
    wcsncpy_s(ViewContents, maxlen, L"[=<fs>.Type]\\n[=<fs>.Preview]", _TRUNCATE);
    wcsncpy_s(ViewHeaders, maxlen, L"Type\\nPreview", _TRUNCATE);
    wcsncpy_s(ViewWidths, maxlen, L"220,-36,70,320", _TRUNCATE);
    wcsncpy_s(ViewOptions, maxlen, L"-1|0", _TRUNCATE);
    return TRUE;
}

BOOL __stdcall FsContentGetDefaultView(char* ViewContents, char* ViewHeaders, char* ViewWidths,
    char* ViewOptions, int maxlen) {
    wchar_t contents[512] = {};
    wchar_t headers[256] = {};
    wchar_t widths[128] = {};
    wchar_t options[32] = {};
    if (!FsContentGetDefaultViewW(contents, headers, widths, options, 512)) {
        return FALSE;
    }
    CopyAnsiField(ViewContents, contents, maxlen);
    CopyAnsiField(ViewHeaders, headers, maxlen);
    CopyAnsiField(ViewWidths, widths, maxlen);
    CopyAnsiField(ViewOptions, options, maxlen);
    return TRUE;
}

void __stdcall FsContentPluginUnloading() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_snap = {};
}

} // extern "C"
