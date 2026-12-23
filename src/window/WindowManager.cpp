#include "ConsoleInput.h"
#include <charconv>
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
std::string describeEditor(const Target& target) {
    auto title = target.title;
    if (title.starts_with(L"*")) title.erase(0,1);
    wchar_t cls[128]{};
    GetClassNameW(target.window,cls,128);
    if (_wcsicmp(cls,L"Notepad") == 0) {
        for (auto suffix : {L" – Блокнот",L" - Блокнот",L" - Notepad",L" – Notepad"})
            if (title.ends_with(suffix)) title.resize(title.size()-wcslen(suffix));
        if (title==L"Безымянный" || title==L"Untitled") {
            wchar_t line[61]{};
            DWORD_PTR n=0;
            if (SendMessageTimeoutW(target.edit,WM_GETTEXT,std::size(line),
                    reinterpret_cast<LPARAM>(line),SMTO_ABORTIFHUNG|SMTO_BLOCK,400,&n)) {
                if (!n) return "пустой Блокнот";
                title=std::wstring(line).substr(0,wcscspn(line,L"\r\n"));
                if (title.empty()) return "без названия, первая строка пустая";
                title=L"начинается со слов «"+title+L"»";
            }
        } else title=L"файл "+title;
    }
    char utf8[2304];
    int len=WideCharToMultiByte(CP_UTF8,0,title.data(),int(title.size()),utf8,sizeof(utf8),nullptr,nullptr);
    return std::string(utf8,len);
}

ToolResult withEditor(bool notepad, const std::string& purpose,
                      const std::function<ToolResult(const Target&)>& action) {
    for (;;) {
        auto targets = WindowManager::list();
        std::erase_if(targets, [notepad](const Target& item) {
            if (!item.edit) return true;
            wchar_t cls[128]{};
            GetClassNameW(item.window,cls,128);
            return notepad && _wcsicmp(cls,L"Notepad") != 0;
        });
        if (targets.empty()) return {false, "Откройте классический Блокнот и повторите команду."};
        if (targets.size()==1) return action(targets.front());
        std::vector<std::string> descriptions;
        for (size_t i = 0; i < targets.size(); ++i) {
            descriptions.push_back(describeEditor(targets[i]));
            std::cout << "Окно номер " << i+1 << ": " << descriptions.back() << ".\n";
        }
        std::cout << "Номер окна для " << purpose << ", r — обновить, Enter — отмена: " << std::flush;
        std::string answer;
        if (!readLineUtf8(answer) || answer.empty()) return {false, "Отменено."};
        if (answer == "r") continue;
        if (answer=="пустой" || answer=="пустое" || answer=="в пустой" || answer=="в пустое") {
            if (std::count(descriptions.begin(),descriptions.end(),"пустой Блокнот")!=1) continue;
            answer=std::to_string(std::find(descriptions.begin(),descriptions.end(),"пустой Блокнот")-descriptions.begin()+1);
        }
        size_t index{};
        auto end = answer.data() + answer.size();
        auto parsed = std::from_chars(answer.data(), end, index);
        if (parsed.ec != std::errc{} || parsed.ptr != end || !index || index > targets.size())
            return {false, "Неверный номер. Ввод отменён."};
        const auto& target = targets[index-1];
        if (describeEditor(target)!=descriptions[index-1]) continue;
        return action(target);
    }
}
}
