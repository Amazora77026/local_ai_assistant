#include "window/NotepadSave.h"


namespace {
using WindowManager::Target;
namespace fs = std::filesystem;

bool sameEditor(const Target& editor) {
    auto now=WindowManager::inspect(editor.window);
    return now.pid==editor.pid && now.edit==editor.edit && now.title==editor.title;
}

HWND ownedDialog(const Target& editor) {
    auto popup=GetLastActivePopup(editor.window);
    DWORD pid{};
    wchar_t cls[32]{};
    GetWindowThreadProcessId(popup,&pid);
    GetClassNameW(popup,cls,32);
    if (pid!=editor.pid || GetWindow(popup,GW_OWNER)!=editor.window ||
        wcscmp(cls,L"#32770") || !IsWindowVisible(popup)) return nullptr;
    return popup;
}

BOOL CALLBACK findFileName(HWND child, LPARAM data) {
    wchar_t cls[32]{};
    GetClassNameW(child,cls,32);
    if (GetDlgCtrlID(child)==1001 && !_wcsicmp(cls,L"Edit") && IsWindowVisible(child)
            && IsWindowEnabled(child)) {
        *reinterpret_cast<HWND*>(data)=child;
        return FALSE;
    }
    return TRUE;
}

bool saved(const Target& editor) {
    auto now=WindowManager::inspect(editor.window);
    DWORD_PTR modified{};
    return now.pid==editor.pid && now.edit==editor.edit && !now.title.starts_with(L"*") &&
        SendMessageTimeoutW(editor.edit,EM_GETMODIFY,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,500,&modified)
        && !modified;
}

bool missing(const fs::path& path) {
    return GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND;
}
}

ToolResult WindowManager::saveNotepad(const Target& editor,const fs::path& path) {
    if (!sameEditor(editor)) return {false,"Окно изменилось. Выберите его снова."};
    // Classic Notepad command IDs. Check shortcuts before invoking a menu item.
    const UINT id=path.empty() ? 3 : 4;
    auto menu=GetSubMenu(GetMenu(editor.window),0);
    wchar_t label[128]{};
    GetMenuStringW(menu,id,label,128,MF_BYCOMMAND);
    CharUpperBuffW(label,DWORD(wcslen(label)));
    if (!wcsstr(label,path.empty() ? L"CTRL+S" : L"CTRL+SHIFT+S"))
        return {false,"Для этой версии Блокнота сохранение недоступно."};
    if (path.empty()) {
        DWORD_PTR result{};
        if (SendMessageTimeoutW(editor.window,WM_COMMAND,id,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,3000,&result)
            && saved(editor)) return {true,"Изменения сохранены в текущем файле."};
        return {false,"Проверьте окно Блокнота. Для нового документа укажите папку и имя файла."};
    }
    if (!missing(path)) return {false,"Файл уже существует или недоступен. Для записи в текущий файл скажите «сохрани изменения»."};
    if (!PostMessageW(editor.window,WM_COMMAND,id,0)) return {false,"Не удалось открыть «Сохранить как»."};
    HWND dialog{},field{},button{};
    for (int i=0;i<100;++i) {
        Sleep(50);
        dialog=ownedDialog(editor);
        if (!dialog || !IsWindowEnabled(dialog)) continue;
        button=GetDlgItem(dialog,IDOK);
        field=nullptr;
        EnumChildWindows(dialog,findFileName,reinterpret_cast<LPARAM>(&field));
        if (field && button) break;
    }
    // Quoting keeps Notepad from adding .txt to a user-specified extension.
    const auto quoted=L"\""+path.wstring()+L"\"";
    std::wstring check(quoted.size()+2,0);
    DWORD_PTR result{};
    constexpr UINT flags=SMTO_ABORTIFHUNG|SMTO_BLOCK|SMTO_ERRORONEXIT;
    if (!field || !button || ownedDialog(editor)!=dialog || !IsChild(dialog,field) ||
        !SendMessageTimeoutW(field,WM_SETTEXT,0,reinterpret_cast<LPARAM>(quoted.c_str()),flags,1000,&result) ||
        !result || !SendMessageTimeoutW(field,WM_GETTEXT,check.size(),reinterpret_cast<LPARAM>(check.data()),flags,1000,&result) ||
        check.c_str()!=quoted || !missing(path) || !IsWindowEnabled(dialog) ||
        ownedDialog(editor)!=dialog || GetDlgItem(dialog,IDOK)!=button || !PostMessageW(button,BM_CLICK,0,0))
        return {false,"Не удалось заполнить «Сохранить как». Проверьте диалог Блокнота."};
    for (int i=0;i<120;++i) {
        Sleep(50);
        if (IsWindow(dialog)) {
            if (!IsWindowEnabled(dialog)) break; // Never accept overwrite or encoding warnings.
            continue;
        }
        auto attr=GetFileAttributesW(path.c_str());
        if (attr!=INVALID_FILE_ATTRIBUTES && !(attr&FILE_ATTRIBUTE_DIRECTORY) && saved(editor)) {
            auto bytes=path.u8string();
            return {true,"Документ сохранён: "+std::string(bytes.begin(),bytes.end())};
        }
    }
    return {false,"Сохранение не подтверждено. Проверьте окно Блокнота."};
}
