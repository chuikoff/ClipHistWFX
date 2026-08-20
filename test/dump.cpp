#include "clipboard.h"

#include <io.h>
#include <fcntl.h>
#include <iostream>

int wmain() {
    _setmode(_fileno(stdout), _O_U16TEXT);

    const HistorySnapshot snap = LoadHistory();
    std::wcout << L"History enabled: " << (snap.historyEnabled ? L"yes" : L"no") << L"\n";
    std::wcout << L"Roaming enabled: " << (snap.roamingEnabled ? L"yes" : L"no") << L"\n";
    if (!snap.error.empty()) {
        std::wcout << L"Error: " << snap.error << L"\n";
    }
    std::wcout << L"Items: " << snap.items.size() << L"\n\n";

    std::wstring report;
    report += L"History enabled: ";
    report += snap.historyEnabled ? L"yes" : L"no";
    report += L"\r\nRoaming enabled: ";
    report += snap.roamingEnabled ? L"yes" : L"no";
    report += L"\r\n";
    if (!snap.error.empty()) {
        report += L"Error: " + snap.error + L"\r\n";
    }
    report += L"Items: " + std::to_wstring(snap.items.size()) + L"\r\n\r\n";

    for (const auto& item : snap.items) {
        std::wcout << item.fileName << L"\n";
        std::wcout << L"  type=" << item.typeName
                   << L" size=" << item.size
                   << L" help=" << (item.isHelp ? L"yes" : L"no") << L"\n";
        if (!item.preview.empty()) {
            std::wcout << L"  preview=" << item.preview << L"\n";
        }
        if (!item.formats.empty()) {
            std::wcout << L"  formats=" << item.formats << L"\n";
        }
        std::wcout << L"  id=" << item.id << L"\n\n";

        report += item.fileName + L"\r\n";
        report += L"  type=" + item.typeName + L" size=" + std::to_wstring(item.size) + L"\r\n";
        report += L"  preview=" + item.preview + L"\r\n";
        report += L"  formats=" + item.formats + L"\r\n";
        report += L"  id=" + item.id + L"\r\n\r\n";
    }

    WriteUtf8File(L"history-dump.txt", report);
    if (!snap.items.empty() && !snap.items.front().isHelp) {
        std::wstring error;
        SaveEntryToFile(snap.items.front().id, L"first-item-export" + 
            (snap.items.front().kind == ClipKind::Image ? std::wstring(L".png") : std::wstring(L".txt")),
            error);
    }
    return snap.error.empty() || snap.historyEnabled ? 0 : 2;
}
