#include "tools/AppCatalog.h"
#include "ConsoleInput.h"
#include <windows.h>
#include "agent/AgentLoop.h"
#include "agent/grammar.h"
#include <iostream>
#include <set>

AgentLoop::AgentLoop(LlmEngine& llm, ToolRegistry& tools, AgentConfig cfg)
    : llm_(llm), tools_(tools), cfg_(cfg) {}

void AgentLoop::request_stop() { stop_ = true; }

std::string AgentLoop::run(const std::string& user_input, const std::string& system_prompt,
                           const std::string& screen_context) {
    using nlohmann::json;
    stop_ = false;
    if (user_input == "/apps" || user_input.starts_with("/apps "))
        return AppCatalog::list(user_input.size() > 5 ? user_input.substr(6) : "");
    if (user_input == "/type") return "Использование: /type текст";
    if (user_input.starts_with("/type ")) {
        auto* tool = tools_.find("type_text");
        if (!tool) return "Нет инструмента type_text.";
        if (cfg_.dry_run) return "[dry-run] type_text " + json(user_input.substr(6)).dump();
        return tool->invoke({{"text", user_input.substr(6)}}).output;
    }
    // Route unambiguous commands before sampling. Never substitute an unrelated app.
    auto normalized = user_input;
    int count = MultiByteToWideChar(CP_UTF8, 0, user_input.data(), int(user_input.size()), nullptr, 0);
    std::wstring wide(count, 0);
    MultiByteToWideChar(CP_UTF8, 0, user_input.data(), int(user_input.size()), wide.data(), count);
    CharLowerBuffW(wide.data(), count);
    normalized.resize(WideCharToMultiByte(CP_UTF8, 0, wide.data(), count, nullptr, 0, nullptr, nullptr));
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), count, normalized.data(), int(normalized.size()), nullptr, nullptr);
    normalized.erase(0, normalized.find_first_not_of(" \t"));
    normalized.erase(normalized.find_last_not_of(" \t.!") + 1);
    json direct;
    bool combined = false;
    for (std::string verb : {"запусти приложение ", "открой приложение ", "открой ", "запусти ", "open "}) {
        if (!normalized.starts_with(verb)) continue;
        auto subject = normalized.substr(verb.size());
        auto next = subject.find(" и ");
        combined = next != std::string::npos;
        if (combined) subject.resize(next);
        if (subject != "сам" && subject != "его" && subject != "её")
            direct = {{"tool","open_app"},{"args",{{"name",subject}}}};
        break;
    }
    for (std::string verb : {"напиши ", "введи ", "напечатай ", "набери "}) {
        if (!normalized.starts_with(verb)) continue;
        auto body = normalized.substr(verb.size());
        std::string target = "в калькулятор";
        if (body.starts_with(target + " ")) body.erase(0, target.size()+1);
        else if (body.ends_with(" " + target)) body.resize(body.size()-target.size()-1);
        else continue;
        if (body.size() >= 2 && body.front() == '"' && body.back() == '"') body = body.substr(1,body.size()-2);
        if (body.empty() || body.size()>16 || body.find_first_not_of("0123456789") != std::string::npos)
            return "Для калькулятора укажите от 1 до 16 цифр.";
        direct = {{"tool","type_text"},{"args",{{"target","calc"},{"text",body}}}};
    }
    // Классификация не выполняет действий. Для ответа в чате GBNF не нужна.
    std::vector<Message> messages{{"system",
        "Определи намерение последнего сообщения. CHAT = беседа, вопрос об инструкции, запрет, "
        "создание текста в чате. OPEN = просьба запустить программу. TYPE = ввод текста в окно. "
        "BOTH = запустить программу и напечатать в ней. Примеры:\n"
        "привет CHAT\nКак дела CHAT\nЧто ты умеешь? CHAT\nКак открыть блокнот? CHAT\nКак запустить калькулятор? CHAT\n"
        "Запусти сам OPEN\nОткрой Paint OPEN\nНе открывай Paint CHAT\n"
        "Напиши рассказ CHAT\nВведи привет в выбранное окно TYPE\nОткрой блокнот и напиши тест BOTH"}};
    messages.push_back({"user", "Классифицируй фразу: " + json(user_input).dump() + "\nКатегория:"});
    std::string mode = !direct.is_null() ? (direct["tool"] == "open_app" ? (combined ? "BOTH" : "OPEN") : "TYPE") : llm_.chat_grammar(messages, "root ::= \"CHAT\" | \"OPEN\" | \"TYPE\" | \"BOTH\"\n");
    // Explicit instructions and prohibitions take precedence over model predictions.
    auto first = user_input.find_first_not_of(" \t");
    if (first == std::string::npos) return {};
    auto request = user_input.substr(first);
    for (const char* prefix : {"как ", "Как ", "не ", "Не ", "объясни ", "Объясни "})
        if (request.starts_with(prefix)) mode = "CHAT";
    messages.pop_back();
    messages.insert(messages.end(), dialogue_.begin(), dialogue_.end());
    messages.push_back({"user", user_input});
    if (stop_) return "Остановлено.";
    auto remember = [&](std::string reply) {
        dialogue_.push_back({"user", user_input});
        dialogue_.push_back({"assistant", reply});
        if (dialogue_.size() > 8) dialogue_.erase(dialogue_.begin(), dialogue_.begin() + 2);
        return reply;
    };
    if (mode == "CHAT") {
        messages.front().content = system_prompt;
        return remember(llm_.chat(messages));
    }
    if (mode != "OPEN" && mode != "TYPE" && mode != "BOTH") return "Не удалось определить тип запроса.";
    if (mode != "OPEN")
        messages = {{"system", ""}, {"user", user_input}};
    messages.front().content =
        "При запрете или вопросе о способе запуска сразу используй finish. Не выдумывай действия. Выбери следующий шаг для последней просьбы. open_app(name): передай название приложения из просьбы дословно. "
        "type_text(text): скопируй текст из команды дословно, сохраняя регистр. finish(text): ответ пользователю. "
        "После успеха выполни оставшуюся часть задания или заверши через finish. "
        "Если запрос непонятен или недоступен, уточни через finish. Не повторяй действия.";
    if (!screen_context.empty())
        messages.push_back({"user", "Данные экрана:\n" + screen_context});

    std::set<std::string> executed;
    for (int step = 1; step <= cfg_.max_steps; ++step) {
        if (stop_) return "Остановлено.";
        std::string grammar = TOOL_CALL_GRAMMAR;
        std::string choices = "open | type | finish";
        const char* allowed = mode == "TYPE" || step > 1 ? "type | finish" : "open | finish";
        grammar.replace(grammar.find(choices), choices.size(), allowed);
        auto raw = step == 1 && !direct.is_null() ? direct.dump() : llm_.chat_grammar(messages, grammar);
        if (stop_) return "Остановлено.";
        auto call = json::parse(raw, nullptr, false);
        if (!call.is_object() || !call["tool"].is_string() || !call["args"].is_object())
            return "Ошибка формата ответа. Возможно, исчерпан лимит токенов.";

        auto name = call["tool"].get<std::string>();
        auto& args = call["args"];
        auto* tool = tools_.find(name);
        if (!tool) return "Неизвестный инструмент: " + name;
        if (name == "finish") return remember("Действие не выполнено. Уточните команду.");

        if (name == "type_text" && !args.contains("target")) {
            // Prefer literal user text over model spelling for simple dictation.
            for (std::string marker : {"в выбранное окно ", "в выбранном окне ", "в активном окне ", "в активное окно ", "напиши ", "Напиши ",
                                       "напечатай ", "Напечатай ", "введи ", "Введи "}) {
                auto pos = request.find(marker);
                if (pos == std::string::npos) continue;
                auto literal = request.substr(pos + marker.size());
                if (literal.size() >= 2 && literal.front() == '"' && literal.back() == '"')
                    literal = literal.substr(1, literal.size()-2);
                else if (literal.starts_with("«") && literal.ends_with("»"))
                    literal = literal.substr(2, literal.size()-4);
                else if (literal.find(' ') != std::string::npos) break;
                if (!literal.empty()) args["text"] = literal;
                break;
            }
        }
        if (name == "type_text" && user_input.find(args.at("text").get<std::string>()) == std::string::npos)
            return "Ввод отменён: модель изменила текст. Укажите точную фразу в кавычках.";
        if (!executed.insert(call.dump()).second)
            return "Остановлено: модель повторила действие.";
        std::cout << "[" << step << "] " << call.dump() << std::endl;
        ToolResult result{true, "OK"};
        if (name == "open_app") {
            args["_explicit"] = step == 1 && !direct.is_null();
            args["_dry_run"] = cfg_.dry_run;
            result = tool->invoke(args);
        } else if (!cfg_.dry_run) {
            result = tool->invoke(args);
        }
        if (!result.ok) return result.output;
        if (mode != "BOTH" || step == 2)
            return remember((cfg_.dry_run ? "[dry-run] " : "") +
                (name == "open_app" ? result.output : std::string("Текст введён.")));
        messages.push_back({"assistant", raw});
        messages.push_back({"tool", result.output});
    }
    return "Достигнут лимит шагов.";
}
