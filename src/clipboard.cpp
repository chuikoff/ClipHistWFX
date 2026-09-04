#include "clipboard.h"

#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <cstring>
#include <exception>
#include <optional>
#include <thread>
#include <utility>

using namespace winrt;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Graphics::Imaging;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::Streams;

namespace {

constexpr wchar_t kHelpId[] = L"__help__";
constexpr wchar_t kHelpFileName[] = L"! Readme.txt";

TextFileEncoding g_textEncoding = TextFileEncoding::Utf8Bom;

template <typename F>
auto RunMta(F&& fn) -> decltype(fn()) {
    using R = decltype(fn());
    std::exception_ptr eptr;
    std::optional<R> result;
    std::thread t([&] {
        try {
            init_apartment(apartment_type::multi_threaded);
            result.emplace(fn());
        } catch (...) {
            eptr = std::current_exception();
        }
    });
    t.join();
    if (eptr) {
        std::rethrow_exception(eptr);
    }
    return std::move(*result);
}

template <typename F>
void RunMtaVoid(F&& fn) {
    std::exception_ptr eptr;
    std::thread t([&] {
        try {
            init_apartment(apartment_type::multi_threaded);
            fn();
        } catch (...) {
            eptr = std::current_exception();
        }
    });
    t.join();
    if (eptr) {
        std::rethrow_exception(eptr);
    }
}

std::wstring HresultMessage(const hresult_error& e) {
    std::wstring msg = e.message().c_str();
    if (msg.empty()) {
        wchar_t buf[64] = {};
        swprintf_s(buf, L"HRESULT 0x%08X", static_cast<uint32_t>(e.code()));
        return buf;
    }
    return msg;
}

std::wstring ExceptionMessage() {
    try {
        throw;
    } catch (const hresult_error& e) {
        return HresultMessage(e);
    } catch (const std::exception& e) {
        return Utf8ToWide(e.what());
    } catch (...) {
        return L"Unknown error";
    }
}

FILETIME DateTimeToFileTime(const DateTime& dt) {
    const uint64_t ticks = static_cast<uint64_t>(dt.time_since_epoch().count());
    FILETIME ft{};
    ft.dwLowDateTime = static_cast<DWORD>(ticks);
    ft.dwHighDateTime = static_cast<DWORD>(ticks >> 32);
    return ft;
}

std::wstring FormatTimeLocal(const FILETIME& ft) {
    FILETIME local{};
    FileTimeToLocalFileTime(&ft, &local);
    SYSTEMTIME st{};
    FileTimeToSystemTime(&local, &st);
    wchar_t buf[64] = {};
    swprintf_s(buf, L"%04u-%02u-%02u %02u:%02u:%02u",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

std::wstring Trim(std::wstring value) {
    size_t start = 0;
    while (start < value.size() && iswspace(value[start])) {
        ++start;
    }
    size_t end = value.size();
    while (end > start && iswspace(value[end - 1])) {
        --end;
    }
    return value.substr(start, end - start);
}

std::wstring CollapseSpaces(std::wstring value) {
    std::wstring out;
    out.reserve(value.size());
    bool prevSpace = false;
    for (wchar_t c : value) {
        if (c == L'\r' || c == L'\n' || c == L'\t') {
            c = L' ';
        }
        const bool space = (c == L' ');
        if (space && prevSpace) {
            continue;
        }
        out.push_back(c);
        prevSpace = space;
    }
    return Trim(out);
}

std::wstring SanitizeFilePart(std::wstring value, size_t maxChars) {
    for (wchar_t& c : value) {
        if (c == L':' ) {
            c = L'-';
        } else if (c == L'*' || c == L'|' || c == L'?') {
            c = L' ';
        } else if (c < 32 || wcschr(L"<>\"/\\", c) != nullptr) {
            c = L'_';
        }
    }
    value = CollapseSpaces(value);
    while (!value.empty() && (value.back() == L'.' || value.back() == L' ')) {
        value.pop_back();
    }
    if (value.size() > maxChars) {
        value.resize(maxChars);
        value = Trim(value);
    }
    if (value.empty()) {
        value = L"clip";
    }
    return value;
}

bool LooksLikeUrl(const std::wstring& text) {
    const std::wstring t = Trim(text);
    if (t.size() < 8 || t.size() > 2048) {
        return false;
    }
    if (t.find_first_of(L" \t\r\n") != std::wstring::npos) {
        return false;
    }
    std::wstring lower = t;
    std::transform(lower.begin(), lower.end(), lower.begin(), towlower);
    return lower.rfind(L"http://", 0) == 0 || lower.rfind(L"https://", 0) == 0 ||
        lower.rfind(L"ftp://", 0) == 0;
}

std::wstring UrlHostPreview(const std::wstring& url) {
    std::wstring t = Trim(url);
    const size_t scheme = t.find(L"://");
    if (scheme != std::wstring::npos) {
        t = t.substr(scheme + 3);
    }
    const size_t slash = t.find(L'/');
    if (slash != std::wstring::npos) {
        t = t.substr(0, slash);
    }
    t = SanitizeFilePart(t, 80);
    return t.empty() ? L"Link" : t;
}

std::wstring PreviewFromText(const std::wstring& text) {
    return SanitizeFilePart(text, 80);
}

std::wstring StripHtmlToPreview(const std::wstring& html) {
    std::wstring text;
    bool inTag = false;
    for (wchar_t c : html) {
        if (c == L'<') {
            inTag = true;
            continue;
        }
        if (c == L'>') {
            inTag = false;
            continue;
        }
        if (!inTag) {
            text.push_back(c);
        }
        if (text.size() > 200) {
            break;
        }
    }
    return PreviewFromText(text);
}

std::wstring ExtractHtmlBody(const std::wstring& cfHtml) {
    const size_t lt = cfHtml.find(L'<');
    if (lt != std::wstring::npos) {
        return cfHtml.substr(lt);
    }
    return cfHtml;
}

bool HasFormat(const DataPackageView& content, hstring const& format) {
    try {
        return content.Contains(format);
    } catch (...) {
        return false;
    }
}

std::wstring JoinFormats(const DataPackageView& content) {
    std::wstring out;
    try {
        for (auto const& fmt : content.AvailableFormats()) {
            if (!out.empty()) {
                out += L", ";
            }
            out += fmt.c_str();
        }
    } catch (...) {
    }
    return out;
}

std::vector<uint8_t> ReadStreamBytes(IRandomAccessStream const& stream) {
    stream.Seek(0);
    const uint32_t size = static_cast<uint32_t>(stream.Size());
    if (size == 0) {
        return {};
    }
    Buffer buffer(size);
    stream.ReadAsync(buffer, size, InputStreamOptions::None).get();
    std::vector<uint8_t> data(buffer.Length());
    if (!data.empty()) {
        memcpy(data.data(), buffer.data(), data.size());
    }
    return data;
}

std::vector<uint8_t> EncodePng(IRandomAccessStream const& input) {
    auto decoder = BitmapDecoder::CreateAsync(input).get();
    SoftwareBitmap bitmap = decoder.GetSoftwareBitmapAsync().get();
    if (bitmap.BitmapPixelFormat() != BitmapPixelFormat::Bgra8 ||
        bitmap.BitmapAlphaMode() == BitmapAlphaMode::Straight) {
        bitmap = SoftwareBitmap::Convert(bitmap, BitmapPixelFormat::Bgra8, BitmapAlphaMode::Premultiplied);
    }
    InMemoryRandomAccessStream pngStream;
    auto encoder = BitmapEncoder::CreateAsync(BitmapEncoder::PngEncoderId(), pngStream).get();
    encoder.SetSoftwareBitmap(bitmap);
    encoder.FlushAsync().get();
    return ReadStreamBytes(pngStream);
}

std::optional<ClipboardHistoryItem> FindItemById(hstring const& id) {
    auto result = Clipboard::GetHistoryItemsAsync().get();
    if (result.Status() != ClipboardHistoryItemsResultStatus::Success) {
        return std::nullopt;
    }
    for (auto const& item : result.Items()) {
        if (item.Id() == id) {
            return item;
        }
    }
    return std::nullopt;
}

struct Payload {
    ClipKind kind = ClipKind::Other;
    std::wstring text;
    std::vector<uint8_t> bytes;
    std::wstring error;
};

Payload ExtractPayload(const DataPackageView& content, bool wantFullImage) {
    Payload payload;

    if (HasFormat(content, StandardDataFormats::Bitmap())) {
        payload.kind = ClipKind::Image;
        if (wantFullImage) {
            try {
                auto bmpRef = content.GetBitmapAsync().get();
                auto stream = bmpRef.OpenReadAsync().get();
                try {
                    payload.bytes = EncodePng(stream);
                } catch (...) {
                    payload.bytes = ReadStreamBytes(stream);
                    payload.kind = ClipKind::Other;
                }
            } catch (const hresult_error& e) {
                payload.error = HresultMessage(e);
            }
        }
        return payload;
    }

    if (HasFormat(content, StandardDataFormats::StorageItems())) {
        payload.kind = ClipKind::Files;
        try {
            auto items = content.GetStorageItemsAsync().get();
            std::wstring text;
            for (auto const& item : items) {
                if (!text.empty()) {
                    text += L"\r\n";
                }
                text += item.Path().c_str();
            }
            payload.text = text;
        } catch (const hresult_error& e) {
            payload.error = HresultMessage(e);
        }
        return payload;
    }

    if (HasFormat(content, StandardDataFormats::WebLink()) ||
        HasFormat(content, StandardDataFormats::Uri())) {
        payload.kind = ClipKind::Url;
        try {
            Uri uri{ nullptr };
            if (HasFormat(content, StandardDataFormats::WebLink())) {
                uri = content.GetWebLinkAsync().get();
            } else {
                uri = content.GetUriAsync().get();
            }
            payload.text = L"[InternetShortcut]\r\nURL=";
            payload.text += uri.AbsoluteUri().c_str();
            payload.text += L"\r\n";
        } catch (const hresult_error& e) {
            payload.error = HresultMessage(e);
        }
        return payload;
    }

    if (HasFormat(content, StandardDataFormats::Html()) &&
        !HasFormat(content, StandardDataFormats::Text())) {
        payload.kind = ClipKind::Html;
        try {
            payload.text = ExtractHtmlBody(content.GetHtmlFormatAsync().get().c_str());
        } catch (const hresult_error& e) {
            payload.error = HresultMessage(e);
        }
        return payload;
    }

    if (HasFormat(content, StandardDataFormats::Rtf()) &&
        !HasFormat(content, StandardDataFormats::Text())) {
        payload.kind = ClipKind::Rtf;
        try {
            payload.text = content.GetRtfAsync().get().c_str();
        } catch (const hresult_error& e) {
            payload.error = HresultMessage(e);
        }
        return payload;
    }

    if (HasFormat(content, StandardDataFormats::Text())) {
        try {
            payload.text = content.GetTextAsync().get().c_str();
            if (LooksLikeUrl(payload.text)) {
                payload.kind = ClipKind::Url;
                const std::wstring url = Trim(payload.text);
                payload.text = L"[InternetShortcut]\r\nURL=" + url + L"\r\n";
            } else {
                payload.kind = ClipKind::Text;
            }
        } catch (const hresult_error& e) {
            payload.kind = ClipKind::Text;
            payload.error = HresultMessage(e);
        }
        return payload;
    }

    if (HasFormat(content, StandardDataFormats::Html())) {
        payload.kind = ClipKind::Html;
        try {
            payload.text = ExtractHtmlBody(content.GetHtmlFormatAsync().get().c_str());
        } catch (const hresult_error& e) {
            payload.error = HresultMessage(e);
        }
        return payload;
    }

    payload.kind = ClipKind::Other;
    payload.text = L"(unsupported clipboard format)\r\n";
    return payload;
}

const wchar_t* KindExtension(ClipKind kind) {
    switch (kind) {
    case ClipKind::Html:
        return L".html";
    case ClipKind::Rtf:
        return L".rtf";
    case ClipKind::Image:
        return L".png";
    case ClipKind::Url:
        return L".url";
    case ClipKind::Files:
        return L".txt";
    case ClipKind::Help:
        return L".txt";
    default:
        return L".txt";
    }
}

const wchar_t* KindTypeName(ClipKind kind) {
    switch (kind) {
    case ClipKind::Text:
        return L"Text";
    case ClipKind::Html:
        return L"HTML";
    case ClipKind::Rtf:
        return L"RTF";
    case ClipKind::Image:
        return L"Image";
    case ClipKind::Url:
        return L"Link";
    case ClipKind::Files:
        return L"Files";
    case ClipKind::Help:
        return L"Help";
    default:
        return L"Other";
    }
}

std::wstring DefaultPreview(ClipKind kind) {
    switch (kind) {
    case ClipKind::Image:
        return L"Image";
    case ClipKind::Files:
        return L"Copied files";
    case ClipKind::Url:
        return L"Link";
    case ClipKind::Html:
        return L"HTML";
    case ClipKind::Rtf:
        return L"RTF";
    default:
        return L"clip";
    }
}

uint64_t ExportedTextSize(const std::wstring& text, ClipKind kind) {
    if (kind == ClipKind::Rtf) {
        return WideToUtf8(text).size();
    }
    switch (g_textEncoding) {
    case TextFileEncoding::Ansi: {
        const int bytes = WideCharToMultiByte(CP_ACP, 0, text.c_str(), static_cast<int>(text.size()),
            nullptr, 0, nullptr, nullptr);
        return bytes > 0 ? static_cast<uint64_t>(bytes) : 0;
    }
    case TextFileEncoding::Utf16Le:
        return 2 + text.size() * sizeof(wchar_t);
    default:
        return 3 + WideToUtf8(text).size();
    }
}

uint64_t PayloadSize(const Payload& payload) {
    if (!payload.bytes.empty()) {
        return payload.bytes.size();
    }
    return ExportedTextSize(payload.text, payload.kind);
}

std::wstring UniqueName(std::vector<ClipEntry>& items, std::wstring name) {
    auto exists = [&](const std::wstring& candidate) {
        for (const auto& item : items) {
            if (_wcsicmp(item.fileName.c_str(), candidate.c_str()) == 0) {
                return true;
            }
        }
        return false;
    };
    if (!exists(name)) {
        return name;
    }
    const size_t dot = name.find_last_of(L'.');
    const std::wstring stem = (dot == std::wstring::npos) ? name : name.substr(0, dot);
    const std::wstring ext = (dot == std::wstring::npos) ? L"" : name.substr(dot);
    for (int i = 2; i < 1000; ++i) {
        const std::wstring candidate = stem + L" (" + std::to_wstring(i) + L")" + ext;
        if (!exists(candidate)) {
            return candidate;
        }
    }
    return name;
}

ClipEntry MakeHelpEntry(bool enabled, bool roaming, const std::wstring& error) {
    ClipEntry entry;
    entry.id = kHelpId;
    entry.fileName = kHelpFileName;
    entry.typeName = KindTypeName(ClipKind::Help);
    entry.preview = enabled ? L"Clipboard history help" : L"Enable clipboard history (Win+V)";
    entry.kind = ClipKind::Help;
    entry.isHelp = true;
    GetSystemTimeAsFileTime(&entry.timestamp);
    entry.size = ExportedTextSize(HelpText(enabled, roaming, error), ClipKind::Help);
    return entry;
}

bool LooksLikeImagePath(const std::wstring& path) {
    const size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) {
        return false;
    }
    std::wstring ext = path.substr(dot);
    std::transform(ext.begin(), ext.end(), ext.begin(), towlower);
    return ext == L".png" || ext == L".jpg" || ext == L".jpeg" || ext == L".bmp" ||
        ext == L".gif" || ext == L".tif" || ext == L".tiff" || ext == L".webp";
}

bool LooksLikeTextPath(const std::wstring& path) {
    const size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) {
        return false;
    }
    std::wstring ext = path.substr(dot);
    std::transform(ext.begin(), ext.end(), ext.begin(), towlower);
    return ext == L".txt" || ext == L".text" || ext == L".html" || ext == L".htm" ||
        ext == L".url" || ext == L".rtf" || ext == L".csv" || ext == L".json" ||
        ext == L".md" || ext == L".xml" || ext == L".ini" || ext == L".log" ||
        ext == L".css" || ext == L".js" || ext == L".bat" || ext == L".cmd" ||
        ext == L".ps1" || ext == L".reg" || ext == L".svg";
}

TextFileEncoding ParseTextFileEncoding(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), towlower);
    if (value == L"ansi" || value == L"acp" || value == L"windows-1251" || value == L"cp1251") {
        return TextFileEncoding::Ansi;
    }
    if (value == L"utf-16" || value == L"utf16" || value == L"utf-16le") {
        return TextFileEncoding::Utf16Le;
    }
    return TextFileEncoding::Utf8Bom;
}

bool HasNul(const std::string& bytes) {
    return bytes.find('\0') != std::string::npos;
}

std::wstring AcpToWide(const std::string& bytes) {
    if (bytes.empty()) {
        return {};
    }
    const int chars = MultiByteToWideChar(CP_ACP, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
    if (chars <= 0) {
        return {};
    }
    std::wstring wide(static_cast<size_t>(chars), L'\0');
    MultiByteToWideChar(CP_ACP, 0, bytes.data(), static_cast<int>(bytes.size()), wide.data(), chars);
    return wide;
}

std::string WideToAcp(const std::wstring& wide) {
    if (wide.empty()) {
        return {};
    }
    const int bytes = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), static_cast<int>(wide.size()),
        nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_ACP, 0, wide.c_str(), static_cast<int>(wide.size()),
        out.data(), bytes, nullptr, nullptr);
    return out;
}

std::optional<std::wstring> Utf8ToWideStrict(const std::string& utf8) {
    if (utf8.empty()) {
        return std::wstring{};
    }
    const int chars = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(),
        static_cast<int>(utf8.size()), nullptr, 0);
    if (chars <= 0) {
        return std::nullopt;
    }
    std::wstring wide(static_cast<size_t>(chars), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(),
        static_cast<int>(utf8.size()), wide.data(), chars);
    return wide;
}

bool ReadAllBytes(const std::wstring& path, std::string& bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    const DWORD size = GetFileSize(file, nullptr);
    bytes.assign(size == INVALID_FILE_SIZE ? 0 : size, '\0');
    DWORD read = 0;
    const BOOL ok = bytes.empty() ? TRUE : ReadFile(file, bytes.data(), size, &read, nullptr);
    CloseHandle(file);
    if (!ok) {
        return false;
    }
    bytes.resize(read);
    return true;
}

} // namespace

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) {
        return {};
    }
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
        nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) {
        return {};
    }
    std::string utf8(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
        utf8.data(), bytes, nullptr, nullptr);
    return utf8;
}

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int chars = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(),
        static_cast<int>(utf8.size()), nullptr, 0);
    if (chars <= 0) {
        const int fallback = MultiByteToWideChar(CP_ACP, 0, utf8.data(),
            static_cast<int>(utf8.size()), nullptr, 0);
        if (fallback <= 0) {
            return {};
        }
        std::wstring wide(static_cast<size_t>(fallback), L'\0');
        MultiByteToWideChar(CP_ACP, 0, utf8.data(), static_cast<int>(utf8.size()),
            wide.data(), fallback);
        return wide;
    }
    std::wstring wide(static_cast<size_t>(chars), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(),
        static_cast<int>(utf8.size()), wide.data(), chars);
    return wide;
}

bool WriteBytes(const std::wstring& path, const void* data, DWORD size) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(file, data, size, &written, nullptr);
    CloseHandle(file);
    return ok == TRUE && written == size;
}

bool WriteUtf8File(const std::wstring& path, const std::wstring& text) {
    const std::string utf8 = WideToUtf8(text);
    const unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(file, bom, 3, &written, nullptr);
    if (ok && !utf8.empty()) {
        ok = WriteFile(file, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    }
    CloseHandle(file);
    return ok == TRUE;
}

bool ReadUtf8File(const std::wstring& path, std::wstring& text) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    const DWORD size = GetFileSize(file, nullptr);
    std::string bytes(size == INVALID_FILE_SIZE ? 0 : size, '\0');
    DWORD read = 0;
    const BOOL ok = bytes.empty() ? TRUE : ReadFile(file, bytes.data(), size, &read, nullptr);
    CloseHandle(file);
    if (!ok) {
        return false;
    }
    bytes.resize(read);
    if (bytes.size() >= 3 &&
        static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) {
        bytes.erase(0, 3);
    }
    text = Utf8ToWide(bytes);
    return true;
}

bool IsImageFileName(const std::wstring& path) {
    return LooksLikeImagePath(path);
}

bool IsTextFileName(const std::wstring& path) {
    return LooksLikeTextPath(path);
}

void SetTextFileEncoding(TextFileEncoding encoding) {
    g_textEncoding = encoding;
}

TextFileEncoding GetTextFileEncoding() {
    return g_textEncoding;
}

void LoadTextEncodingSettings() {
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&LoadTextEncodingSettings), &module) ||
        !module) {
        return;
    }
    wchar_t path[MAX_PATH] = {};
    if (!GetModuleFileNameW(module, path, MAX_PATH)) {
        return;
    }
    std::wstring ini(path);
    const size_t dot = ini.find_last_of(L'.');
    if (dot != std::wstring::npos && ini.find_last_of(L"\\/") < dot) {
        ini.resize(dot);
    }
    ini += L".ini";
    wchar_t value[64] = {};
    GetPrivateProfileStringW(L"ClipHist", L"TextEncoding", L"utf-8", value, 64, ini.c_str());
    g_textEncoding = ParseTextFileEncoding(value);
}

bool WriteTextFile(const std::wstring& path, const std::wstring& text) {
    switch (g_textEncoding) {
    case TextFileEncoding::Ansi: {
        const std::string bytes = WideToAcp(text);
        return WriteBytes(path, bytes.data(), static_cast<DWORD>(bytes.size()));
    }
    case TextFileEncoding::Utf16Le: {
        const unsigned char bom[] = { 0xFF, 0xFE };
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            return false;
        }
        DWORD written = 0;
        BOOL ok = WriteFile(file, bom, 2, &written, nullptr);
        if (ok && !text.empty()) {
            ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size() * sizeof(wchar_t)),
                &written, nullptr);
        }
        CloseHandle(file);
        return ok == TRUE;
    }
    default:
        return WriteUtf8File(path, text);
    }
}

bool ReadTextFile(const std::wstring& path, std::wstring& text) {
    std::string bytes;
    if (!ReadAllBytes(path, bytes)) {
        return false;
    }
    if (bytes.size() >= 3 &&
        static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) {
        auto converted = Utf8ToWideStrict(bytes.substr(3));
        if (!converted) {
            return false;
        }
        text = std::move(*converted);
        return true;
    }
    if (bytes.size() >= 2 &&
        static_cast<unsigned char>(bytes[0]) == 0xFF &&
        static_cast<unsigned char>(bytes[1]) == 0xFE) {
        const size_t chars = (bytes.size() - 2) / sizeof(wchar_t);
        text.assign(reinterpret_cast<const wchar_t*>(bytes.data() + 2), chars);
        return true;
    }
    if (bytes.size() >= 2 &&
        static_cast<unsigned char>(bytes[0]) == 0xFE &&
        static_cast<unsigned char>(bytes[1]) == 0xFF) {
        if (bytes.size() % 2 != 0) {
            return false;
        }
        text.resize((bytes.size() - 2) / 2);
        for (size_t i = 0; i < text.size(); ++i) {
            const auto hi = static_cast<unsigned char>(bytes[2 + i * 2]);
            const auto lo = static_cast<unsigned char>(bytes[3 + i * 2]);
            text[i] = static_cast<wchar_t>((hi << 8) | lo);
        }
        return true;
    }
    if (!HasNul(bytes)) {
        if (auto converted = Utf8ToWideStrict(bytes)) {
            text = std::move(*converted);
            return true;
        }
    }
    if (HasNul(bytes)) {
        return false;
    }
    text = AcpToWide(bytes);
    return true;
}

std::wstring HelpText(bool enabled, bool roaming, const std::wstring& error) {
    std::wstring text;
    text += L"Windows clipboard history (Win+V) as a Total Commander folder.\r\n\r\n";
    text += L"Status\r\n";
    text += L"  History: ";
    text += enabled ? L"on" : L"off";
    text += L"\r\n  Cloud sync: ";
    text += roaming ? L"on" : L"off";
    text += L"\r\n";
    if (!error.empty()) {
        text += L"  Error: ";
        text += error;
        text += L"\r\n";
    }
    text += L"\r\n";
    text += L"If history is off, press Win+V and enable it, or open Settings > System > Clipboard.\r\n\r\n";
    text += L"Keys\r\n";
    text += L"  Enter       Make this item the current clipboard (same as clicking it in Win+V)\r\n";
    text += L"  F3          View exported content\r\n";
    text += L"  F5          Copy the item out as a real file\r\n";
    text += L"  F8          Delete the item from history\r\n";
    text += L"  Alt+Enter   Properties\r\n";
    text += L"  F2          Refresh\r\n\r\n";
    text += L"Copy a .txt / image / any file into this folder to put it on the clipboard.\r\n\r\n";
    text += L"Command line in this folder:\r\n";
    text += L"  clear       Clear history (pinned items usually stay)\r\n";
    text += L"  help        Show this file\r\n\r\n";
    text += L"Optional ClipHist.ini next to the plugin:\r\n";
    text += L"  [ClipHist]\r\n";
    text += L"  TextEncoding=utf-8    (utf-8 | ansi | utf-16)\r\n\r\n";
    text += L"Limits: Windows 10 1809+ / Windows 11, typically 25 items, no pin flag in the public API.\r\n";
    return text;
}

std::wstring FormatProperties(const ClipEntry& entry) {
    std::wstring text;
    text += L"File: ";
    text += entry.fileName;
    text += L"\r\nType: ";
    text += entry.typeName;
    text += L"\r\nTime: ";
    text += FormatTimeLocal(entry.timestamp);
    text += L"\r\nSize: ";
    text += std::to_wstring(entry.size);
    text += L" bytes\r\n";
    if (!entry.preview.empty()) {
        text += L"Preview: ";
        text += entry.preview;
        text += L"\r\n";
    }
    if (!entry.formats.empty()) {
        text += L"Formats: ";
        text += entry.formats;
        text += L"\r\n";
    }
    if (!entry.id.empty() && entry.id != kHelpId) {
        text += L"Id: ";
        text += entry.id;
        text += L"\r\n";
    }
    text += L"\r\nEnter puts this item back on the clipboard.\r\n";
    return text;
}

HistorySnapshot LoadHistory() {
    try {
        return RunMta([] {
            HistorySnapshot snap;
            try {
                snap.historyEnabled = Clipboard::IsHistoryEnabled();
            } catch (...) {
                snap.historyEnabled = false;
            }
            try {
                snap.roamingEnabled = Clipboard::IsRoamingEnabled();
            } catch (...) {
                snap.roamingEnabled = false;
            }

            if (!snap.historyEnabled) {
                snap.error = L"Clipboard history is disabled. Press Win+V and turn it on.";
                snap.items.push_back(MakeHelpEntry(false, snap.roamingEnabled, snap.error));
                return snap;
            }

            auto result = Clipboard::GetHistoryItemsAsync().get();
            const auto status = result.Status();
            if (status == ClipboardHistoryItemsResultStatus::ClipboardHistoryDisabled) {
                snap.historyEnabled = false;
                snap.error = L"Clipboard history is disabled. Press Win+V and turn it on.";
                snap.items.push_back(MakeHelpEntry(false, snap.roamingEnabled, snap.error));
                return snap;
            }
            if (status != ClipboardHistoryItemsResultStatus::Success) {
                snap.error = L"Access to clipboard history was denied.";
                snap.items.push_back(MakeHelpEntry(snap.historyEnabled, snap.roamingEnabled, snap.error));
                return snap;
            }

            int index = 1;
            for (auto const& item : result.Items()) {
                ClipEntry entry;
                entry.id = item.Id().c_str();
                entry.timestamp = DateTimeToFileTime(item.Timestamp());
                DataPackageView content = item.Content();
                entry.formats = JoinFormats(content);

                Payload payload = ExtractPayload(content, false);
                entry.kind = payload.kind;
                entry.typeName = KindTypeName(payload.kind);

                if (payload.kind == ClipKind::Image) {
                    try {
                        auto bmpRef = content.GetBitmapAsync().get();
                        auto stream = bmpRef.OpenReadAsync().get();
                        try {
                            entry.size = EncodePng(stream).size();
                        } catch (...) {
                            entry.size = stream.Size();
                        }
                    } catch (...) {
                        entry.size = 0;
                    }
                    entry.preview = DefaultPreview(ClipKind::Image);
                } else {
                    if (payload.kind == ClipKind::Html) {
                        entry.preview = StripHtmlToPreview(payload.text);
                    } else if (payload.kind == ClipKind::Url) {
                        auto pos = payload.text.find(L"URL=");
                        entry.preview = (pos == std::wstring::npos)
                            ? DefaultPreview(ClipKind::Url)
                            : UrlHostPreview(payload.text.substr(pos + 4));
                    } else {
                        entry.preview = PreviewFromText(payload.text);
                    }
                    if (entry.preview.empty() || entry.preview == L"clip") {
                        entry.preview = DefaultPreview(payload.kind);
                    }
                    entry.size = PayloadSize(payload);
                }

                wchar_t prefix[8] = {};
                swprintf_s(prefix, L"%02d  ", index);
                entry.fileName = UniqueName(snap.items,
                    std::wstring(prefix) + entry.preview + KindExtension(entry.kind));
                snap.items.push_back(std::move(entry));
                ++index;
            }

            if (snap.items.empty()) {
                snap.items.push_back(MakeHelpEntry(true, snap.roamingEnabled, L"History is empty."));
            }
            return snap;
        });
    } catch (...) {
        HistorySnapshot snap;
        snap.error = ExceptionMessage();
        snap.items.push_back(MakeHelpEntry(false, false, snap.error));
        return snap;
    }
}

bool SaveEntryToFile(const std::wstring& id, const std::wstring& localPath, std::wstring& error) {
    if (id == kHelpId) {
        bool enabled = false;
        bool roaming = false;
        std::wstring statusError;
        try {
            const auto flags = RunMta([] {
                bool en = false;
                bool roam = false;
                try {
                    en = Clipboard::IsHistoryEnabled();
                } catch (...) {
                }
                try {
                    roam = Clipboard::IsRoamingEnabled();
                } catch (...) {
                }
                return std::pair<bool, bool>{en, roam};
            });
            enabled = flags.first;
            roaming = flags.second;
            if (!enabled) {
                statusError = L"Clipboard history is disabled. Press Win+V and turn it on.";
            }
        } catch (...) {
            statusError = ExceptionMessage();
        }
        return WriteTextFile(localPath, HelpText(enabled, roaming, statusError));
    }
    try {
        auto payload = RunMta([&] {
            Payload empty;
            auto item = FindItemById(hstring(id));
            if (!item) {
                empty.error = L"Item is no longer in clipboard history. Press F2 to refresh.";
                return empty;
            }
            Payload extracted = ExtractPayload(item->Content(), true);
            if (extracted.kind == ClipKind::Image && extracted.bytes.empty() && extracted.error.empty()) {
                extracted.error = L"Failed to read image from clipboard history.";
            }
            return extracted;
        });
        if (!payload.error.empty()) {
            error = payload.error;
            return false;
        }
        if (!payload.bytes.empty()) {
            return WriteBytes(localPath, payload.bytes.data(), static_cast<DWORD>(payload.bytes.size()));
        }
        if (payload.kind == ClipKind::Rtf) {
            const std::string rtf = WideToUtf8(payload.text);
            return WriteBytes(localPath, rtf.data(), static_cast<DWORD>(rtf.size()));
        }
        return WriteTextFile(localPath, payload.text);
    } catch (...) {
        error = ExceptionMessage();
        return false;
    }
}

bool DeleteEntry(const std::wstring& id, std::wstring& error) {
    if (id == kHelpId) {
        error = L"Cannot delete the help file.";
        return false;
    }
    try {
        return RunMta([&] {
            auto item = FindItemById(hstring(id));
            if (!item) {
                error = L"Item is no longer in clipboard history.";
                return false;
            }
            return Clipboard::DeleteItemFromHistory(*item);
        });
    } catch (...) {
        error = ExceptionMessage();
        return false;
    }
}

bool SetEntryAsCurrent(const std::wstring& id, std::wstring& error) {
    if (id == kHelpId) {
        error = L"This is the help file, not a clipboard item.";
        return false;
    }
    try {
        auto status = RunMta([&] {
            auto item = FindItemById(hstring(id));
            if (!item) {
                return SetHistoryItemAsContentStatus::ItemDeleted;
            }
            return Clipboard::SetHistoryItemAsContent(*item);
        });
        if (status == SetHistoryItemAsContentStatus::Success) {
            return true;
        }
        if (status == SetHistoryItemAsContentStatus::AccessDenied) {
            error = L"Access denied while setting clipboard content.";
        } else if (status == SetHistoryItemAsContentStatus::ItemDeleted) {
            error = L"Item is no longer in clipboard history. Press F2 to refresh.";
        } else {
            error = L"Windows did not set this item as the current clipboard.";
        }
        return false;
    } catch (...) {
        error = ExceptionMessage();
        return false;
    }
}

bool ClearClipHistory(std::wstring& error) {
    try {
        const bool ok = RunMta([] { return Clipboard::ClearHistory(); });
        if (!ok) {
            error = L"Windows refused to clear clipboard history.";
        }
        return ok;
    } catch (...) {
        error = ExceptionMessage();
        return false;
    }
}

bool PutTextOnClipboard(const std::wstring& text, std::wstring& error) {
    if (!OpenClipboard(nullptr)) {
        error = L"Cannot open the clipboard.";
        return false;
    }
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem) {
        CloseClipboard();
        error = L"Out of memory.";
        return false;
    }
    void* locked = GlobalLock(mem);
    if (!locked) {
        GlobalFree(mem);
        CloseClipboard();
        error = L"Out of memory.";
        return false;
    }
    memcpy(locked, text.c_str(), bytes);
    GlobalUnlock(mem);
    if (!SetClipboardData(CF_UNICODETEXT, mem)) {
        GlobalFree(mem);
        CloseClipboard();
        error = L"SetClipboardData failed.";
        return false;
    }
    CloseClipboard();
    return true;
}

bool PutImageFileOnClipboard(const std::wstring& path, std::wstring& error) {
    try {
        RunMtaVoid([&] {
            auto file = StorageFile::GetFileFromPathAsync(path).get();
            auto stream = file.OpenReadAsync().get();
            auto reference = RandomAccessStreamReference::CreateFromStream(stream);
            DataPackage package;
            package.SetBitmap(reference);
            Clipboard::SetContent(package);
            Clipboard::Flush();
        });
        return true;
    } catch (...) {
        error = ExceptionMessage();
        return false;
    }
}

bool PutStorageFileOnClipboard(const std::wstring& path, std::wstring& error) {
    try {
        RunMtaVoid([&] {
            auto file = StorageFile::GetFileFromPathAsync(path).get();
            auto items = single_threaded_vector<IStorageItem>();
            items.Append(file);
            DataPackage package;
            package.SetStorageItems(items.GetView());
            Clipboard::SetContent(package);
            Clipboard::Flush();
        });
        return true;
    } catch (...) {
        error = ExceptionMessage();
        return false;
    }
}

bool ExportEntryPngToTemp(const std::wstring& id, std::wstring& tempPath, std::wstring& error) {
    wchar_t dir[MAX_PATH] = {};
    wchar_t file[MAX_PATH] = {};
    if (!GetTempPathW(MAX_PATH, dir) || !GetTempFileNameW(dir, L"cbh", 0, file)) {
        error = L"Cannot create a temp file.";
        return false;
    }
    std::wstring pngPath = file;
    pngPath += L".png";
    MoveFileW(file, pngPath.c_str());
    if (!SaveEntryToFile(id, pngPath, error)) {
        DeleteFileW(pngPath.c_str());
        DeleteFileW(file);
        return false;
    }
    tempPath = pngPath;
    return true;
}
