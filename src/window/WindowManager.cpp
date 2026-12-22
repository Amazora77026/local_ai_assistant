#include "window/WindowManager.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace WindowManager {


bool editable(HWND edit) {
    wchar_t cls[64]{};
    GetClassNameW(edit, cls, 64);
    auto style = GetWindowLongPtrW(edit, GWL_STYLE);
    return _wcsicmp(cls, L"Edit") == 0 && IsWindowVisible(edit) && IsWindowEnabled(edit)
        && (style & ES_MULTILINE) && !(style & (ES_PASSWORD | ES_READONLY | ES_NUMBER));
}

// Omit ambiguous windows with several editors.
BOOL CALLBACK collectEdit(HWND child, LPARAM data) {
    if (editable(child)) reinterpret_cast<std::vector<HWND>*>(data)->push_back(child);
    return TRUE;
}

Target inspect(HWND window) {
    if (!IsWindowVisible(window) || !IsWindowEnabled(window)) return {};
    std::vector<HWND> edits;
    EnumChildWindows(window, collectEdit, reinterpret_cast<LPARAM>(&edits));

    wchar_t title[512]{};
    if (!GetWindowTextW(window, title, 512)) return {};
    DWORD pid{};
    GetWindowThreadProcessId(window, &pid);
    return {window, edits.size() == 1 ? edits.front() : nullptr, pid, title, IsIconic(window) != FALSE};
}

BOOL CALLBACK collectWindow(HWND window, LPARAM data) {
    auto target = inspect(window);
    if (target.window) reinterpret_cast<std::vector<Target>*>(data)->push_back(target);
    return TRUE;
}

std::string label(const Target& target) {
    char bytes[2048];
    int n = WideCharToMultiByte(CP_UTF8, 0, target.title.data(), int(target.title.size()),
                                bytes, sizeof(bytes), nullptr, nullptr);
    return nlohmann::json(std::string(bytes, n)).dump() + " (PID " + std::to_string(target.pid) + ")";
}


std::vector<Target> list(const std::string& filter) {
    std::vector<Target> windows;
    EnumWindows(collectWindow, reinterpret_cast<LPARAM>(&windows));
    if (filter.empty()) return windows;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, filter.data(), int(filter.size()), nullptr, 0);
    if (!n) return {};
    std::wstring query(n, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, filter.data(), int(filter.size()), query.data(), n);
    std::erase_if(windows, [&](const Target& item) {
        return FindNLSStringEx(LOCALE_NAME_INVARIANT, FIND_FROMSTART | NORM_IGNORECASE,
            item.title.data(), int(item.title.size()), query.data(), n, nullptr, nullptr, nullptr, 0) < 0;
    });
    return windows;
}
}
