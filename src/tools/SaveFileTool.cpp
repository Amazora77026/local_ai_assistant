#include "agent/ToolRegistry.h"
#include "window/WindowManager.h"
#include <shlobj.h>
#include <algorithm>
#include <filesystem>

namespace {
using WindowManager::Target;
namespace fs = std::filesystem;

fs::path fileName(const nlohmann::json& args) {
    const auto& bytes=args.at("filename").get_ref<const std::string&>();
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

ToolResult saveCopy(const Target& source, const fs::path& path) {
    auto unchanged=[&] {
        auto now=WindowManager::inspect(source.window);
        return now.edit==source.edit && now.pid==source.pid && now.title==source.title;
    };
    auto read=[&](UINT msg, WPARAM size, LPARAM data, DWORD_PTR& result) {
        return SendMessageTimeoutW(source.edit,msg,size,data,
            SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT|SMTO_BLOCK,2000,&result);
    };
    DWORD_PTR length{},copied{},after{};
    if (!unchanged() || !read(WM_GETTEXTLENGTH,0,0,length))
        return {false,"Окно Блокнота изменилось или недоступно."};
    if (!length) return {false,"Блокнот пуст. Файл не создан."};
    if (length>16*1024*1024) return {false,"Документ слишком большой для чтения из Блокнота."};
    std::wstring text(length+1,0);
    if (!read(WM_GETTEXT,text.size(),reinterpret_cast<LPARAM>(text.data()),copied) ||
        copied!=length || !read(WM_GETTEXTLENGTH,0,0,after) || after!=length || !unchanged())
        return {false,"Не удалось прочитать весь документ. Повторите сохранение."};
    int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(length),nullptr,0,nullptr,nullptr);
    std::string bytes(size,0);
    if (!size || !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(length),
                                      bytes.data(),size,nullptr,nullptr))
        return {false,"Не удалось преобразовать текст в UTF-8."};

    HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file==INVALID_HANDLE_VALUE) {
        auto error=GetLastError();
        if (error==ERROR_FILE_EXISTS || error==ERROR_ALREADY_EXISTS)
            return {false,"Такой файл уже существует. Укажите другое имя."};
        return {false,"Не удалось создать файл. Код Windows "+std::to_string(error)+"."};
    }
    DWORD written{};
    bool ok=WriteFile(file,bytes.data(),DWORD(size),&written,nullptr) && written==size && FlushFileBuffers(file);
    if (!ok) {
        FILE_DISPOSITION_INFO discard{TRUE};
        SetFileInformationByHandle(file,FileDispositionInfo,&discard,sizeof(discard));
    }
    if (!CloseHandle(file) || !ok) return {false,"Ошибка записи. Проверьте файл на рабочем столе."};
    auto filename=path.filename().u8string();
    return {true,"Копия сохранена на рабочем столе под именем "+std::string(filename.begin(),filename.end())+"."};
}

class SaveFileTool final : public Tool {
public:
    std::string name() const override { return "save_file"; }
    std::string description() const override { return "Сохранить копию текста из Блокнота на рабочий стол в UTF-8."; }
    bool routable() const override { return false; } // Only explicit requests supply the filename.
    std::string args_schema() const override {
        return R"({"type":"object","properties":{"filename":{"type":"string"}},"required":["filename"]})";
    }
    DirectCall match(const std::string& input,const std::string& normalized,bool) const override {
        if (!normalized.starts_with("сохрани ") && !normalized.starts_with("сохранить ")) return {};
        auto pos=normalized.find("блокнот");
        if (pos==std::string::npos) return {};
        std::string filename;
        for (std::string marker : {"на рабочий стол под названием ","на рабочий стол под именем ",
                                   "на рабочий стол с именем ","на рабочий стол как "}) {
            auto start=normalized.find(marker,pos);
            if (start==std::string::npos) continue;
            if (start+marker.size()>=input.size()) break;
            filename=input.substr(start+marker.size());
            filename.erase(filename.find_last_not_of(" \t.!")+1);
            filename.erase(0,filename.find_first_not_of(" \t"));
            if (filename.size()>=2 && filename.front()=='"' && filename.back()=='"')
                filename=filename.substr(1,filename.size()-2);
            else if (filename.starts_with("«") && filename.ends_with("»"))
                filename=filename.substr(2,filename.size()-4);
            else {
                for (std::string ending : {" точка пай", " точка py", " точка пи вай", " точка пи-вай"})
                    if (normalized.ends_with(ending) && filename.size()>ending.size())
                        filename.replace(filename.size()-ending.size(),ending.size(),".py");
            }
            break;
        }
        return {{{"filename",filename}},{}};
    }
    ToolResult execute(const nlohmann::json& args,const ToolContext& ctx) override {
        auto name=fileName(args);
        if (!ctx.direct || !validName(name.native()))
            return {false,"Укажите имя без пути. Например, «сохрани из Блокнота на рабочий стол как hello.py»."};
        if (ctx.dry_run) return Tool::execute(args,ctx);
        return invoke(args);
    }
    ToolResult invoke(const nlohmann::json& args) override {
        auto filename=fileName(args);
        if (!validName(filename.native())) return {false,"Недопустимое имя файла."};
        PWSTR desktop=nullptr;
        auto hr=SHGetKnownFolderPath(FOLDERID_Desktop,0,nullptr,&desktop);
        fs::path folder=desktop ? desktop : L"";
        CoTaskMemFree(desktop);
        if (FAILED(hr) || folder.empty()) return {false,"Не удалось найти рабочий стол."};
        return WindowManager::withEditor(true,"сохранения",[&](const Target& editor){
            return saveCopy(editor,folder/filename);
        });
    }
};
}
REGISTER_TOOL(SaveFileTool)
