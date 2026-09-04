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

void CopyWideField(void* dest, const std::wstring& value, int maxlenBytes) {
    if (!dest || maxlenBytes < static_cast<int>(sizeof(wchar_t))) {
        return;
    }
    const int maxChars = maxlenBytes / static_cast<int>(sizeof(wchar_t));
    wcsncpy_s(static_cast<wchar_t*>(dest), maxChars, value.c_str(), _TRUNCATE);
}

void CopyAnsiField(char* dest, const std::wstring& value, int maxlen) {
    if (!dest || maxlen <= 0) {
        return;
    }
    WideCharToMultiByte(CP_ACP, 0, value.c_str(), -1, dest, maxlen, nullptr, nullptr);
}

std::wstring AcpToWide(const char* value) {
    if (!value || !*value) {
        return {};
    }
    const int chars = MultiByteToWideChar(CP_ACP, 0, value, -1, nullptr, 0);
    if (chars <= 0) {
        return {};
    }
    std::wstring wide(static_cast<size_t>(chars - 1), L'\0');
    MultiByteToWideChar(CP_ACP, 0, value, -1, wide.data(), chars);
    return wide;
}

void FindDataWToA(const WIN32_FIND_DATAW& wide, WIN32_FIND_DATAA& ansi) {
    ZeroMemory(&ansi, sizeof(ansi));
    ansi.dwFileAttributes = wide.dwFileAttributes;
    ansi.ftCreationTime = wide.ftCreationTime;
    ansi.ftLastAccessTime = wide.ftLastAccessTime;
    ansi.ftLastWriteTime = wide.ftLastWriteTime;
    ansi.nFileSizeHigh = wide.nFileSizeHigh;
    ansi.nFileSizeLow = wide.nFileSizeLow;
    WideCharToMultiByte(CP_ACP, 0, wide.cFileName, -1, ansi.cFileName, MAX_PATH, nullptr, nullptr);
    WideCharToMultiByte(CP_ACP, 0, wide.cAlternateFileName, -1, ansi.cAlternateFileName, 14, nullptr, nullptr);
}

constexpr int kFieldType = 0;
constexpr int kFieldPreview = 1;
constexpr int kFieldFormats = 2;
constexpr int kFieldCount = 3;

} // namespace

extern "C" {

int __stdcall FsInit(int PluginNr, tProgressProc /*pProgressProc*/,
    tLogProc /*pLogProc*/, tRequestProc /*pRequestProc*/) {
    g_pluginNr = PluginNr;
    LoadTextEncodingSettings();
    return 0;
}

int __stdcall FsInitW(int PluginNr, tProgressProcW pProgressProcW,
    tLogProcW pLogProcW, tRequestProcW pRequestProcW) {
    g_pluginNr = PluginNr;
    g_progressProc = pProgressProcW;
    g_logProc = pLogProcW;
    g_requestProc = pRequestProcW;
    LoadTextEncodingSettings();
    return 0;
}

void __stdcall FsSetDefaultParams(FsDefaultParamStruct* /*dps*/) {
    LoadTextEncodingSettings();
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

HANDLE __stdcall FsFindFirst(char* Path, WIN32_FIND_DATAA* FindData) {
    if (!FindData) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_HANDLE_VALUE;
    }
    std::wstring widePath = AcpToWide(Path);
    if (widePath.empty()) {
        widePath = L"\\";
    }
    WIN32_FIND_DATAW wideFind{};
    HANDLE handle = FsFindFirstW(widePath.data(), &wideFind);
    if (handle == INVALID_HANDLE_VALUE) {
        return INVALID_HANDLE_VALUE;
    }
    FindDataWToA(wideFind, *FindData);
    return handle;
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

BOOL __stdcall FsFindNext(HANDLE Hdl, WIN32_FIND_DATAA* FindData) {
    if (!FindData) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    WIN32_FIND_DATAW wideFind{};
    if (!FsFindNextW(Hdl, &wideFind)) {
        return FALSE;
    }
    FindDataWToA(wideFind, *FindData);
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

int __stdcall FsGetFile(char* RemoteName, char* LocalName, int CopyFlags, RemoteInfoStruct* ri) {
    std::wstring remote = AcpToWide(RemoteName);
    std::wstring local = AcpToWide(LocalName);
    return FsGetFileW(remote.empty() ? nullptr : remote.data(),
        local.empty() ? nullptr : local.data(), CopyFlags, ri);
}

int __stdcall FsPutFileW(WCHAR* LocalName, WCHAR* /*RemoteName*/, int /*CopyFlags*/) {
    if (!LocalName) {
        return FS_FILE_READERROR;
    }

    std::wstring error;
    bool ok = false;
    if (IsImageFileName(LocalName)) {
        ok = PutImageFileOnClipboard(LocalName, error);
    } else if (IsTextFileName(LocalName)) {
        std::wstring text;
        if (ReadTextFile(LocalName, text)) {
            ok = PutTextOnClipboard(text, error);
        } else {
            error = L"Cannot read the text file.";
        }
    } else {
        ok = PutStorageFileOnClipboard(LocalName, error);
    }

    if (!ok) {
        LogMessage(MSGTYPE_IMPORTANTERROR, error);
        return FS_FILE_READERROR;
    }
    LogMessage(MSGTYPE_OPERATIONCOMPLETE, L"Copied to clipboard history");
    return FS_FILE_OK;
}

int __stdcall FsPutFile(char* LocalName, char* RemoteName, int CopyFlags) {
    std::wstring local = AcpToWide(LocalName);
    std::wstring remote = AcpToWide(RemoteName);
    return FsPutFileW(local.empty() ? nullptr : local.data(),
        remote.empty() ? nullptr : remote.data(), CopyFlags);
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

BOOL __stdcall FsDeleteFile(char* RemoteName) {
    std::wstring remote = AcpToWide(RemoteName);
    return FsDeleteFileW(remote.empty() ? nullptr : remote.data());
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

int __stdcall FsExecuteFile(HWND MainWin, char* RemoteName, char* Verb) {
    std::wstring remote = AcpToWide(RemoteName);
    std::wstring verb = AcpToWide(Verb);
    return FsExecuteFileW(MainWin, remote.empty() ? nullptr : remote.data(),
        verb.empty() ? nullptr : verb.data());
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

int __stdcall FsGetPreviewBitmap(char* RemoteName, int width, int height, HBITMAP* ReturnedBitmap) {
    if (!RemoteName || !ReturnedBitmap) {
        return FS_BITMAP_NONE;
    }
    wchar_t wideName[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, RemoteName, -1, wideName, MAX_PATH);
    const int result = FsGetPreviewBitmapW(wideName, width, height, ReturnedBitmap);
    const int mode = result & 0xFF;
    if (mode == FS_BITMAP_EXTRACT_YOURSELF || mode == FS_BITMAP_EXTRACT_YOURSELF_ANDDELETE) {
        WideCharToMultiByte(CP_ACP, 0, wideName, -1, RemoteName, MAX_PATH, nullptr, nullptr);
    }
    return result;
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
    MultiByteToWideChar(CP_ACP, 0, FileName, -1, wideName, MAX_PATH);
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
