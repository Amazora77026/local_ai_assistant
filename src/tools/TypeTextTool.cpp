#include "llm/LlmEngine.h"
#include "agent/ToolRegistry.h"
#include "window/Calculator.h"
#include "tools/TypeTextTool.h"
#include "ConsoleInput.h"
#include <charconv>
#include <vector>

#include "window/WindowManager.h"
#include <algorithm>

namespace {
using WindowManager::Target;
using WindowManager::inspect;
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

ToolResult appendText(const Target& target, const std::wstring& text) {
    auto current = inspect(target.window);
    if (current.edit != target.edit || current.pid != target.pid || current.title != target.title)
        return {false, "Окно изменилось. Выберите его снова."};

    DWORD_PTR length{}, after{};
    auto send = [&](UINT msg, WPARAM w, LPARAM l, DWORD_PTR* out = nullptr) {
        return SendMessageTimeoutW(target.edit, msg, w, l,
            SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT | SMTO_BLOCK, 1500, out) != 0;
    };
    // Collapse any selection at the end, preserving existing text and enabling undo.
    if (!send(WM_GETTEXTLENGTH, 0, 0, &length) ||
        !send(EM_SETSEL, length, length))
        return {false, "Редактор недоступен."};
    if (!send(EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(text.c_str())) ||
        !send(WM_GETTEXTLENGTH, 0, 0, &after) || after != length + text.size())
        return {false, "Не удалось подтвердить полную вставку. Проверьте документ перед повтором."};
    return {true, "Текст добавлен в конец документа."};
}

ToolResult writeNewNotepad(const std::wstring& text) {
    wchar_t system[MAX_PATH]{};
    auto size=GetSystemDirectoryW(system,MAX_PATH);
    if (!size || size>=MAX_PATH) return {false,"Не найден системный каталог."};
    auto path=std::wstring(system)+L"\\notepad.exe";
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    startup.dwFlags=STARTF_USESHOWWINDOW;
    startup.wShowWindow=SW_SHOWNOACTIVATE;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(path.c_str(),nullptr,nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process))
        return {false,"Не удалось открыть новый Блокнот."};
    CloseHandle(process.hThread);
    // Only the process we launched may receive the text, even on timeout.
    Target editor{};
    for (int i=0;i<100 && !editor.edit;++i) {
        if (WaitForSingleObject(process.hProcess,50)!=WAIT_TIMEOUT) break;
        for (const auto& item : WindowManager::list()) {
            if (item.pid!=process.dwProcessId || !item.edit) continue;
            wchar_t cls[128]{};
            GetClassNameW(item.window,cls,128);
            if (!_wcsicmp(cls,L"Notepad")) { editor=item; break; }
        }
    }
    CloseHandle(process.hProcess);
    DWORD_PTR length{};
    if (!editor.edit || !SendMessageTimeoutW(editor.edit,WM_GETTEXTLENGTH,0,0,
            SMTO_ABORTIFHUNG|SMTO_BLOCK,500,&length) || length)
        return {false,"Не удалось подтвердить новое пустое окно Блокнота. Текст не вставлен."};
    return appendText(editor,text);
}
}

std::string TypeTextTool::name() const { return "type_text"; }
std::string TypeTextTool::description() const { return "Ввести дословный текст в окно или цифры в калькулятор."; }
std::string TypeTextTool::args_schema() const {
    return R"({"type":"object","properties":{"text":{"type":"string"},"target":{"type":"string","enum":["calc","notepad","new_notepad"]},"mode":{"type":"string","enum":["literal","auto","compose"]},"op":{"type":"string","enum":["+","-","*","/"]}},"required":["text"]})";
}

ToolResult TypeTextTool::invoke(const nlohmann::json& args) {
    if (!args.contains("text") || !args["text"].is_string()) return {false, "Ожидается текст."};
    auto text = args.at("text").get<std::string>();
    if (args.contains("target")) {
        if (args["target"] == "calc") return Calculator::enterDigits(args.contains("op") ? args.at("op").get<std::string>()+text+"=" : text);
        if (args["target"] != "notepad" && args["target"] != "new_notepad") return {false, "Неизвестное окно назначения."};
    }
    if (text.empty() || text.find('\0') != std::string::npos) return {false, "Некорректный текст."};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0);
    if (!n) return {false, "Ошибка UTF-8."};
    std::wstring wide(n, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), wide.data(), n);
    for (size_t i = 0; i < wide.size(); ++i)
        if (wide[i] == L'\n' && (!i || wide[i-1] != L'\r')) wide.insert(i++, 1, L'\r');

    if (args.value("target","")=="new_notepad") return writeNewNotepad(wide);
    for (;;) {
        auto targets = WindowManager::list();
        bool notepad = args.value("target","") == "notepad";
        std::erase_if(targets, [notepad](const Target& item) {
            if (!item.edit) return true;
            wchar_t cls[128]{};
            GetClassNameW(item.window,cls,128);
            return notepad && _wcsicmp(cls,L"Notepad") != 0;
        });
        if (targets.empty()) return {false, "Откройте классический Блокнот и повторите команду."};
        if (targets.size()==1) return appendText(targets.front(),wide);
        std::vector<std::string> descriptions;
        for (size_t i = 0; i < targets.size(); ++i) {
            descriptions.push_back(describeEditor(targets[i]));
            std::cout << "Окно номер " << i+1 << ": " << descriptions.back() << ".\n";
        }
        std::cout << "Номер окна для вставки, r — обновить, Enter — отмена: " << std::flush;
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
        return appendText(target, wide);
    }
}

DirectCall TypeTextTool::match(const std::string& input, const std::string& normalized, bool followUp) const {
    if (input.starts_with("/type ")) return {{{"text",input.substr(6)}}, {}};
    static const std::map<std::string,std::string> operations{
        {"вычти ","-"},{"вычесть ","-"},{"вычьте ","-"},{"вычти из ","-"},{"вычтите ","-"},
        {"отними ","-"},{"прибавь ","+"},{"добавь ","+"},{"умножь ","*"},{"раздели ","/"},{"подели ","/"}
    };
    for (auto& [verb,op] : operations) {
        if (!normalized.starts_with(verb) || normalized.find("калькулятор")==std::string::npos) continue;
        auto value = normalized.substr(verb.size());
        for (std::string marker : {"из калькулятора", "в калькуляторе", "к калькулятору", "в калькулятор"}) {
            auto pos=value.find(marker);
            if (pos!=std::string::npos) { value.erase(pos,marker.size()); break; }
        }
        value.erase(0,value.find_first_not_of(' '));
        value.erase(value.find_last_not_of(' ')+1);
        if (value.starts_with("на ")) value.erase(0,std::string("на ").size());
        return {{{"target","calc"},{"op",op},{"text",value}},{}};
    }
    for (std::string verb : {"напиши ", "введи ", "напечатай ", "набери ", "сочини ", "придумай "}) {
        if (!normalized.starts_with(verb)) continue;
        auto body = normalized.substr(verb.size());
        std::string target = "в калькулятор";
        if (body.starts_with(target + " ")) body.erase(0, target.size()+1);
        else if (body.ends_with(" " + target)) body.resize(body.size()-target.size()-1);
        else {
            auto text = input.substr(verb.size());
            for (std::string marker : {"в блокнот ", "в блокноте ", "в новый блокнот ", "в новой блокнот ",
                    "в новом блокноте ", "в ещё один блокнот ", "в еще один блокнот "}) {
                if (!body.starts_with(marker)) continue;
                bool fresh=marker!="в блокнот " && marker!="в блокноте ";
                text.erase(0,marker.size());
                body.erase(0,marker.size());
                std::string mode = verb=="напиши " ? "auto" : (verb=="сочини " || verb=="придумай " ? "compose" : "literal");
                if (mode=="auto") {
                    for (auto prefix : {"программу ","код ","скрипт ","функцию ","пример кода "})
                        if (body.starts_with(prefix)) mode="compose";
                    for (auto hint : {"стих","рассказ","сказк","письмо","поздравлен","придумай","сочини","составь","любой ","любое ","любую "})
                        if (body.find(hint)!=std::string::npos) mode="compose";
                }
                for (std::string prefix : {"дословно ", "дословно: ", "буквально "})
                    if (body.starts_with(prefix)) { text.erase(0,prefix.size()); mode="literal"; break; }
                if (text.ends_with("\".") || text.ends_with("».")) text.pop_back();
                if (text.size()>=2 && text.front()=='"' && text.back()=='"') {
                    text=text.substr(1,text.size()-2); mode="literal";
                } else if (text.starts_with("«") && text.ends_with("»")) {
                    text=text.substr(2,text.size()-4); mode="literal";
                }
                return {{{"target",fresh ? "new_notepad" : "notepad"},{"text",text},{"mode",mode}},{}};
            }
            if (verb=="сочини " || verb=="придумай ") return {};
            for (std::string marker : {"в выбранное окно ", "в выбранном окне ", "в активном окне ", "в активное окно "}) {
                if (body.starts_with(marker)) return {{{"text",text.substr(marker.size())}}, {}};
            }
            if ((followUp || verb != "напиши ") && !body.starts_with("в ")) {
                if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
                    text = text.substr(1, text.size()-2);
                return {{{"text",text}}, {}};
            }
            return {};
        }
        if (body.size() >= 2 && body.front() == '"' && body.back() == '"') body = body.substr(1,body.size()-2);
        return {{{"target","calc"},{"text",body}}, {}};
    }

    return {};
}

ToolResult TypeTextTool::execute(const nlohmann::json& args, const ToolContext& ctx) {
    auto text = args.at("text").get<std::string>();
    if (text.empty() || ctx.request.find(text) == std::string::npos)
        return {false, "Ввод отменён: укажите точный текст в кавычках."};
    if (!ctx.direct) {
        auto pos=ctx.request.find("в блокнот");
        if (pos==std::string::npos || args.contains("op") || args.value("target","")=="calc")
            return {false,"Уточните команду: используйте «введи в блокнот» или «введи в калькулятор»."};
        auto safe=args;
        safe["target"]="notepad";
        return Tool::execute(safe,ctx);
    }
    if (args.value("op","")=="/" && text.find_first_not_of('0')==std::string::npos) return {false,"На ноль делить нельзя."};
    if (args.value("target","")=="calc" && (text.size() > 16 || text.find_first_not_of("0123456789") != std::string::npos))
        return {false, "Для калькулятора укажите от 1 до 16 цифр."};
    auto mode=args.value("mode","literal");
    if (mode=="auto" && ctx.model) {
        mode=ctx.model->chat_grammar({
            {"system","После команды написать в Блокнот дан текст. literal — готовая фраза, имя, приветствие, данные. compose — просьба создать или привести стих, письмо, рассказ, список или другой материал. При сомнении literal."},
            {"user",text}}, "root ::= \"literal\" | \"compose\"\n");
    }
    if (mode!="compose") return Tool::execute(args,ctx);
    if (!ctx.model) return {false,"Модель недоступна."};
    std::string content;
    int count=MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),nullptr,0);
    std::wstring title(count,0);
    MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),title.data(),count);
    CharLowerBuffW(title.data(),count);
    if (title.find(L"пушкин")!=std::wstring::npos && title.find(L"стих")!=std::wstring::npos &&
        (title.starts_with(L"любо") || title.find(L"я вас любил")!=std::wstring::npos)) {
        content=R"(А. С. Пушкин — «Я вас любил…»

Я вас любил: любовь еще, быть может,
В душе моей угасла не совсем;
Но пусть она вас больше не тревожит;
Я не хочу печалить вас ничем.
Я вас любил безмолвно, безнадежно,
То робостью, то ревностью томим;
Я вас любил так искренно, так нежно,
Как дай вам бог любимой быть другим.)";
    } else content=ctx.model->chat({
        {"system","Напиши только содержимое документа на русском языке без пояснений и Markdown. Для программ верни только исходный код без тройных кавычек Markdown, точно сохрани заданные строки вывода. Для стихов сохраняй переносы строк. Если просят известное стихотворение, выбери короткое произведение. Не выдавай собственные стихи за оригинал."},
        {"user",text}});
    if (content.empty() || content==text) return {false,"Не удалось подготовить текст."};
    if (ctx.dry_run) return {true,"Предпросмотр для Блокнота:\n"+content};
    std::string lines;
    for (char ch:content) {
        if (ch=='\n' && (lines.empty() || lines.back()!='\r')) lines+='\r';
        lines+=ch;
    }
    return invoke({{"text",lines},{"target",args.at("target")}});
}

REGISTER_TOOL(TypeTextTool)
