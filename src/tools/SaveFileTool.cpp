#include "agent/ToolRegistry.h"
#include "window/NotepadSave.h"
#include <shlobj.h>
#include <algorithm>
#include <filesystem>

namespace {
using WindowManager::Target;
namespace fs = std::filesystem;

fs::path fileName(const nlohmann::json& args,const char* key) {
    auto bytes=args.value(key,"");
    return fs::path(std::u8string(bytes.begin(),bytes.end()));
}

bool validName(const std::wstring& name) {
    if (name.empty() || name.size()>255 || name.back()==L'.' || name.back()==L' ' ||
        name.find_first_of(L"\\/:*?\"<>|")!=name.npos ||
        std::any_of(name.begin(),name.end(),[](wchar_t ch){return ch<32;})) return false;
    auto stem=name.substr(0,name.find(L'.'));
    stem.erase(stem.find_last_not_of(L' ')+1);
    CharUpperBuffW(stem.data(),DWORD(stem.size()));
    for (auto reserved : {L"CON",L"PRN",L"AUX",L"NUL",L"CONIN$",L"CONOUT$"})
        if (stem==reserved) return false;
    return !(stem.size()==4 && (stem.starts_with(L"COM") || stem.starts_with(L"LPT")) &&
             wcschr(L"0123456789¹²³",stem.back()));
}

std::string utf8(const fs::path& path) {
    auto bytes=path.u8string();
    return {bytes.begin(),bytes.end()};
}

std::wstring clean(std::wstring text) {
    text.erase(0,text.find_first_not_of(L" \t"));
    text.erase(text.find_last_not_of(L" \t")+1);
    if (text.size()>=2 && ((text.front()==L'"' && text.back()==L'"') ||
                           (text.front()==L'«' && text.back()==L'»')))
        return text.substr(1,text.size()-2);
    return text;
}

std::wstring lower(std::wstring text) {
    CharLowerBuffW(text.data(),DWORD(text.size()));
    return text;
}

fs::path folderPath(const std::wstring& value) {
    auto key=lower(value);
    const KNOWNFOLDERID* id=nullptr;
    if (key==L"рабочий стол" || key==L"рабочем столе") id=&FOLDERID_Desktop;
    if (key==L"документы" || key==L"мои документы") id=&FOLDERID_Documents;
    if (key==L"загрузки") id=&FOLDERID_Downloads;
    if (!id) return fs::path(value).make_preferred();
    PWSTR raw=nullptr;
    auto hr=SHGetKnownFolderPath(*id,0,nullptr,&raw);
    fs::path result=SUCCEEDED(hr) && raw ? raw : L"";
    CoTaskMemFree(raw);
    return result;
}

DirectCall parseSave(std::wstring text) {
    text.erase(text.find_last_not_of(L" \t.!")+1);
    auto key=lower(text);
    for (auto phrase : {L"сохрани",L"сохранить",L"сохрани файл",L"сохрани текущий файл",
                        L"сохрани изменения",L"сохрани документ",L"сохрани текущий документ",
                        L"сохрани блокнот",L"сохрани в блокноте",L"сохрани этот файл",L"сохрани этот документ",
                        L"сохрани текущий файл из блокнота",L"сохрани файл в блокноте",L"сохрани изменения в блокноте",
                        L"сохрани текущий файл в блокноте",L"сохрани файл из блокнота"})
        if (key==phrase) return {{{"current",true}},{}};

    // Locate delimiters outside quoted names. Keep original spelling and case.
    size_t dest=text.npos, name=text.npos, destStart=0, nameStart=0;
    bool quoted=false;
    for (size_t i=0;i<key.size();++i) {
        if (key[i]==L'"' || key[i]==L'«' || key[i]==L'»') quoted=!quoted;
        if (quoted || key[i]!=L' ') continue;
        auto tail=std::wstring_view(key).substr(i);
        if (name==text.npos) for (std::wstring_view m : {L" под названием ",L" под именем ",L" с именем ",L" как "})
            if (tail.starts_with(m)) { name=i; nameStart=i+m.size(); break; }
        if (dest==text.npos && !tail.starts_with(L" в блокнот"))
            for (std::wstring_view m : {L" в папку ",L" в каталог ",L" по пути ",L" на ",L" в "})
                if (tail.starts_with(m)) { dest=i; destStart=i+m.size(); break; }
    }
    auto part=[&](size_t pos,size_t start,size_t other) {
        return pos==text.npos ? std::wstring{} : clean(text.substr(start,other>pos ? other-start : text.npos));
    };
    std::wstring folder=part(dest,destStart,name), filename=part(name,nameStart,dest);
    if (dest==text.npos && name==text.npos && key.find(L"блокнот")==key.npos) return {};
    if (quoted || (name!=text.npos && filename.empty()))
        return {{{"folder",""},{"filename",""}},{}};
    if (dest==text.npos && name!=text.npos) {
        fs::path full(filename);
        if (full.is_absolute()) {
            folder=full.parent_path().wstring();
            filename=full.filename().wstring();
        }
    } else if (name==text.npos && !folder.empty()) {
        fs::path full(folder);
        std::error_code ec;
        if (full.is_absolute() && full.has_extension() && !fs::is_directory(full,ec) &&
            !key.substr(dest).starts_with(L" в папку ")) {
            folder=full.parent_path().wstring();
            filename=full.filename().wstring();
        }
    }
    for (std::wstring_view ending : {L" точка пай",L" точка py",L" точка пи вай",L" точка пи-вай"})
        if (lower(filename).ends_with(ending)) filename.replace(filename.size()-ending.size(),ending.size(),L".py");
    return {{{"folder",utf8(folder)},{"filename",utf8(filename)}},{}};
}

ToolResult runSave(const nlohmann::json& args,bool dry) {
    bool current=args.value("current",false);
    if (current && dry) return {true,"save_file: текущий файл"};
    auto folder=folderPath(fileName(args,"folder").wstring());
    auto filename=fileName(args,"filename");
    if (!current) {
        if (!folder.is_absolute() || folder.native().starts_with(L"\\\\?\\") ||
            folder.native().starts_with(L"\\\\.\\") || (!filename.empty() && !validName(filename.native())))
            return {false,"Укажите полный путь и имя. Например, «сохрани в папку D:\\Проекты как hello.py»."};
        std::error_code ec;
        if (!fs::is_directory(folder,ec)) return {false,"Папка не найдена или недоступна: "+utf8(folder)};
        if (dry) return {true,"save_file "+args.dump()};
    }
    return WindowManager::withEditor(true,"сохранения",[&](const Target& editor){
        if (filename.empty()) {
            auto title=editor.title;
            if (title.starts_with(L"*")) title.erase(0,1);
            for (auto suffix : {L" – Блокнот",L" - Блокнот",L" - Notepad",L" – Notepad"})
                if (title.ends_with(suffix)) title.resize(title.size()-wcslen(suffix));
            if (title==L"Безымянный" || title==L"Untitled" || !validName(title))
                return ToolResult{false,"Укажите имя нового файла, например «сохрани в документы как hello.py»."};
            if (current) return WindowManager::saveNotepad(editor,{});
            filename=title;
        }
        return WindowManager::saveNotepad(editor,folder/filename);
    });
}

class SaveFileTool final : public Tool {
public:
    std::string name() const override { return "save_file"; }
    std::string description() const override { return "Сохранить текущий документ Блокнота или указать новую папку и имя."; }
    bool routable() const override { return false; }
    std::string args_schema() const override {
        return R"({"type":"object","properties":{"current":{"type":"boolean"},"folder":{"type":"string"},"filename":{"type":"string"}}})";
    }
    DirectCall match(const std::string& input,const std::string& normalized,bool) const override {
        if (normalized!="сохрани" && normalized!="сохранить" &&
            !normalized.starts_with("сохрани ") && !normalized.starts_with("сохранить ")) return {};
        return parseSave(fs::path(std::u8string(input.begin(),input.end())).wstring());
    }
    ToolResult execute(const nlohmann::json& args,const ToolContext& ctx) override {
        if (!ctx.direct) return {false,"Укажите команду сохранения явно."};
        return runSave(args,ctx.dry_run);
    }
    ToolResult invoke(const nlohmann::json& args) override { return runSave(args,false); }
};
}
REGISTER_TOOL(SaveFileTool)
