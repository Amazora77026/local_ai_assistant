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
}

std::string TypeTextTool::name() const { return "type_text"; }
std::string TypeTextTool::description() const { return "Ввести дословный текст в окно или цифры в калькулятор."; }
std::string TypeTextTool::args_schema() const {
    return R"({"type":"object","properties":{"text":{"type":"string"},"target":{"type":"string","enum":["calc"]}},"required":["text"]})";
}

ToolResult TypeTextTool::invoke(const nlohmann::json& args) {
    if (!args.contains("text") || !args["text"].is_string()) return {false, "Ожидается текст."};
    auto text = args.at("text").get<std::string>();
    if (args.contains("target")) {
        if (args["target"] == "calc") return Calculator::enterDigits(text);
        return {false, "Неизвестное окно назначения."};
    }
    if (text.empty() || text.find('\0') != std::string::npos) return {false, "Некорректный текст."};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0);
    if (!n) return {false, "Ошибка UTF-8."};
    std::wstring wide(n, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), wide.data(), n);
    for (size_t i = 0; i < wide.size(); ++i)
        if (wide[i] == L'\n' && (!i || wide[i-1] != L'\r')) wide.insert(i++, 1, L'\r');

    for (;;) {
        auto targets = WindowManager::list();
        std::erase_if(targets, [](const Target& item) { return !item.edit; });
        std::cout << "Добавить в конец: " << args.at("text").dump() << '\n';
        if (targets.empty()) std::cout << "Нет подходящих редакторов. Откройте классический Блокнот.\n";
        for (size_t i = 0; i < targets.size(); ++i)
            std::cout << i+1 << ". " << label(targets[i]) << '\n';
        std::cout << "Номер окна для вставки, r — обновить, Enter — отмена: " << std::flush;
        std::string answer;
        if (!readLineUtf8(answer) || answer.empty()) return {false, "Отменено."};
        if (answer == "r") continue;
        size_t index{};
        auto end = answer.data() + answer.size();
        auto parsed = std::from_chars(answer.data(), end, index);
        if (parsed.ec != std::errc{} || parsed.ptr != end || !index || index > targets.size())
            return {false, "Неверный номер. Ввод отменён."};
        const auto& target = targets[index-1];
        return appendText(target, wide);
    }
}

DirectCall TypeTextTool::match(const std::string& input, const std::string& normalized, bool followUp) const {
    if (input.starts_with("/type ")) return {{{"text",input.substr(6)}}, {}};
    for (std::string verb : {"напиши ", "введи ", "напечатай ", "набери "}) {
        if (!normalized.starts_with(verb)) continue;
        auto body = normalized.substr(verb.size());
        std::string target = "в калькулятор";
        if (body.starts_with(target + " ")) body.erase(0, target.size()+1);
        else if (body.ends_with(" " + target)) body.resize(body.size()-target.size()-1);
        else {
            auto text = input.substr(verb.size());
            for (std::string marker : {"в блокнот ", "в блокноте "}) {
                if (!body.starts_with(marker)) continue;
                auto literal = text.substr(marker.size());
                if (literal.size() >= 2 && literal.front() == '"' && literal.back() == '"')
                    literal = literal.substr(1,literal.size()-2);
                return {{{"text",literal}}, {}};
            }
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
    if (args.contains("target") && (text.size() > 16 || text.find_first_not_of("0123456789") != std::string::npos))
        return {false, "Для калькулятора укажите от 1 до 16 цифр."};
    return Tool::execute(args, ctx);
}

REGISTER_TOOL(TypeTextTool)
