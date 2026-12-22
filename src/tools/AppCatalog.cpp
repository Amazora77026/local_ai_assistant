#include "tools/AppName.h"
#include "tools/AppCatalog.h"
#include "ConsoleInput.h"
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <algorithm>
#include <charconv>
#include <memory>
#include <map>
#include <sstream>
#include <vector>

namespace {
using Microsoft::WRL::ComPtr;
struct Apartment {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ~Apartment() { if (SUCCEEDED(hr)) CoUninitialize(); }
};

std::wstring key(std::wstring s) {
    CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
    s.erase(0, s.find_first_not_of(L" \t\"«"));
    s.erase(s.find_last_not_of(L" \t\"»") + 1);
    if (s.ends_with(L".exe")) s.resize(s.size()-4);
    return s;
}

std::wstring fromUtf8(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(n, 0);
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

std::string display(const std::wstring& s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string result(n, 0);
    if (n) WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), result.data(), n, nullptr, nullptr);
    for (auto& ch : result) if (static_cast<unsigned char>(ch) < 32) ch = ' ';
    return result;
}

struct App {
    std::wstring title, path;
    std::shared_ptr<void> id;
};

void addExe(std::vector<App>& apps, std::wstring title, std::wstring path) {
    if (path.size() < 4 || path[1] != ':' || path[2] != '\\' ||
        _wcsicmp(PathFindExtensionW(path.c_str()), L".exe") || !PathFileExistsW(path.c_str())) return;
    for (const auto& app : apps)
        if (!_wcsicmp(app.path.c_str(), path.c_str()) && key(app.title)==key(title)) return;
    apps.push_back({title, path, {}});
}

void collectRegistry(std::vector<App>& apps, HKEY hive, REGSAM view) {
    HKEY root{};
    if (RegOpenKeyExW(hive, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths",
                      0, KEY_READ | view, &root) != ERROR_SUCCESS) return;
    wchar_t name[256];
    for (DWORD i = 0; ; ++i) {
        DWORD len = 256;
        if (RegEnumKeyExW(root, i, name, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        if (_wcsicmp(PathFindExtensionW(name), L".exe")) continue;
        wchar_t path[4096]{};
        DWORD bytes = sizeof(path);
        if (RegGetValueW(root, name, nullptr, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
                         nullptr, path, &bytes) != ERROR_SUCCESS) continue;
        PathUnquoteSpacesW(path);
        PathRemoveExtensionW(name);
        addExe(apps, name, path);
    }
    RegCloseKey(root);
}

std::vector<App> scan() {
    std::vector<App> apps;
    wchar_t dir[MAX_PATH]{};
    GetSystemDirectoryW(dir, MAX_PATH);
    for (auto name : {L"calc", L"notepad", L"mspaint"})
        addExe(apps, name, std::wstring(dir) + L"\\" + name + L".exe");
    GetWindowsDirectoryW(dir, MAX_PATH);
    addExe(apps, L"explorer", std::wstring(dir) + L"\\explorer.exe");
    wchar_t browser[4096]{};
    DWORD size = 4096;
    if (AssocQueryStringW(ASSOCF_IS_PROTOCOL, ASSOCSTR_EXECUTABLE, L"https", L"open", browser, &size) == S_OK
        && _wcsicmp(PathFindFileNameW(browser), L"explorer.exe"))
        addExe(apps, L"browser", browser);

    for (auto hive : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
        for (auto view : {KEY_WOW64_64KEY, KEY_WOW64_32KEY}) collectRegistry(apps, hive, view);

    // Windows AppsFolder includes registered desktop shortcuts and packaged apps.
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> items;
    if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder))) &&
        SUCCEEDED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items)))) {
        ComPtr<IShellItem> item;
        while (items->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
            PWSTR title{};
            if (FAILED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &title))) continue;
            PIDLIST_ABSOLUTE id{};
            if (*title && SUCCEEDED(SHGetIDListFromObject(item.Get(), &id)))
                apps.push_back({title, {}, {id, CoTaskMemFree}});
            CoTaskMemFree(title);
        }
    }
    std::stable_sort(apps.begin(), apps.end(), [](const App& a, const App& b) {
        return key(a.title) < key(b.title);
    });
    return apps;
}

std::wstring alias(std::wstring q) {
    static const std::map<std::wstring,std::wstring> aliases{
        {L"браузер",L"browser"}, {L"браузер по умолчанию",L"browser"},
        {L"блокнот",L"notepad"}, {L"калькулятор",L"calc"}, {L"проводник",L"explorer"}
    };
    auto it = aliases.find(q);
    return it == aliases.end() ? q : it->second;
}
}

std::string AppCatalog::list(const std::string& query) {
    Apartment com;
    auto q = key(fromUtf8(query));
    auto alt = alias(q);
    auto spoken = AppName::hasRussian(q) ? AppName::sound(q) : L"";
    std::ostringstream out;
    int count = 0;
    for (auto& app : scan()) {
        auto name = key(app.title);
        if (name.find(q) == std::wstring::npos && name.find(alt) == std::wstring::npos &&
            (spoken.empty() || AppName::sound(name).find(spoken) == std::wstring::npos)) continue;
        out << display(app.title) << '\n';
        ++count;
    }
    out << "Найдено: " << count;
    return out.str();
}

ToolResult AppCatalog::launch(const std::string& query, bool explicitRequest, bool dryRun) {
    Apartment com;
    auto q = alias(key(fromUtf8(query)));
    if (q.empty()) return {false, "Укажите название программы."};
    auto apps = scan();
    if (q == L"google chrome" && std::none_of(apps.begin(), apps.end(),
        [](const App& app) { return key(app.title) == L"google chrome"; })) q = L"chrome";
    auto spoken = AppName::hasRussian(q) ? AppName::sound(q) : L"";
    std::vector<App> exact, phonetic, partial, suggestions;
    for (auto& app : apps) {
        auto name = key(app.title);
        if (name == q) exact.push_back(app);
        else if (name.find(q) != std::wstring::npos) partial.push_back(app);
        else if (!spoken.empty() && !AppName::hasRussian(name)) {
            auto candidate = AppName::sound(name);
            if (candidate == spoken && spoken.size() >= 3) phonetic.push_back(app);
            else if (candidate.find(spoken) != std::wstring::npos) partial.push_back(app);
            else if (AppName::oneEditAway(spoken, candidate)) suggestions.push_back(app);
        }
    }
    if (exact.empty()) exact = std::move(phonetic);
    if (partial.empty()) partial = std::move(suggestions);
    // Prefer a unique registered executable over a duplicate shell shortcut.
    if (spoken.empty() && std::count_if(exact.begin(), exact.end(), [](const App& a){return !a.path.empty();}) == 1)
        std::erase_if(exact, [](const App& a){return a.path.empty();});
    auto& matches = exact.empty() ? partial : exact;
    if (matches.empty()) return {false, "Приложение не найдено. Проверьте название через /apps."};
    size_t choice = 1;
    auto actual = key(matches.front().title);
    const bool maintenance = actual.find(L"uninstall") != std::wstring::npos ||
        q.find(L"удален") != std::wstring::npos || q.find(L"деинстал") != std::wstring::npos;
    if (matches.size() > 1 || exact.empty() || !explicitRequest || maintenance) {
        std::ostringstream menu;
        for (size_t i = 0; i < matches.size(); ++i) {
            const auto& app = matches[i];
            menu << i+1 << ". " << display(app.title);
            if (!app.path.empty()) menu << " (" << display(app.path) << ")";
            menu << '\n';
        }
        if (dryRun) return {false, "Требуется выбор:\n" + menu.str()};
        std::cout << menu.str() << "Номер для запуска, Enter — отмена: " << std::flush;
        std::string answer;
        if (!readLineUtf8(answer) || answer.empty()) return {false, "Отменено."};
        auto end = answer.data()+answer.size();
        auto parsed = std::from_chars(answer.data(), end, choice);
        if (parsed.ec != std::errc{} || parsed.ptr != end || !choice || choice > matches.size())
            return {false, "Неверный номер. Запуск отменён."};
    }
    auto& selected = matches[choice-1];
    if (!dryRun) {
        SHELLEXECUTEINFOW info{sizeof(info)};
        info.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
        info.nShow = SW_SHOWNORMAL;
        info.lpVerb = L"open";
        if (selected.id) {
            info.fMask |= SEE_MASK_IDLIST;
            info.lpIDList = selected.id.get();
        } else info.lpFile = selected.path.c_str();
        if (!ShellExecuteExW(&info)) return {false, "Ошибка Windows " + std::to_string(GetLastError())};
    }
    return {true, "Запуск: " + display(selected.title)};
}
