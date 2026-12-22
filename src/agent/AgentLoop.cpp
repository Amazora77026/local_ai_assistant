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
    // Классификация не выполняет действий. Для ответа в чате GBNF не нужна.
    std::vector<Message> messages{{"system",
        "Определи намерение последнего сообщения. CHAT = беседа, вопрос об инструкции, запрет, "
        "создание текста в чате. OPEN = просьба запустить программу. TYPE = ввод текста в окно. "
        "BOTH = запустить программу и напечатать в ней. Примеры:\n"
        "привет CHAT\nКак дела CHAT\nЧто ты умеешь? CHAT\nКак открыть блокнот? CHAT\nКак запустить калькулятор? CHAT\n"
        "Запусти сам OPEN\nОткрой Paint OPEN\nНе открывай Paint CHAT\n"
        "Напиши рассказ CHAT\nВведи привет в активное окно TYPE\nОткрой блокнот и напиши тест BOTH"}};
    messages.push_back({"user", "Классифицируй фразу: " + json(user_input).dump() + "\nКатегория:"});
    auto mode = llm_.chat_grammar(messages, "root ::= \"CHAT\" | \"OPEN\" | \"TYPE\" | \"BOTH\"\n");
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
        "При запрете или вопросе о способе запуска сразу используй finish. Не выдумывай действия. Выбери следующий шаг для последней просьбы. open_app(name): notepad, calc, mspaint, explorer. "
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
        auto raw = llm_.chat_grammar(messages, grammar);
        if (stop_) return "Остановлено.";
        auto call = json::parse(raw, nullptr, false);
        if (!call.is_object() || !call["tool"].is_string() || !call["args"].is_object())
            return "Ошибка формата ответа. Возможно, исчерпан лимит токенов.";

        auto name = call["tool"].get<std::string>();
        auto& args = call["args"];
        auto* tool = tools_.find(name);
        if (!tool) return "Неизвестный инструмент: " + name;
        if (name == "finish") return remember((cfg_.dry_run ? "[dry-run] " : "") + tool->invoke(args).output);

        if (name == "type_text") {
            // Prefer literal user text over model spelling for simple dictation.
            for (std::string marker : {"в активном окне ", "в активное окно ", "напиши ", "Напиши ",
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
        if (!cfg_.dry_run) {
            HWND console = GetForegroundWindow();
            std::cout << "Выполнить? [y/N] " << std::flush;
            std::string answer;
            if (!readLineUtf8(answer) || answer != "y" || stop_)
                return "Отменено.";
            if (name == "type_text") {
                std::cout << "Переключитесь в нужное окно за 5 секунд." << std::endl;
                Sleep(5000);
                HWND target = GetForegroundWindow();
                if (!target || target == console || stop_) return "Ввод отменён.";
            }
            result = tool->invoke(args);
        }
        if (!result.ok) return "Ошибка " + name + ": " + result.output;
        if (mode != "BOTH" || step == 2)
            return remember((cfg_.dry_run ? "[dry-run] " : "") +
                (name == "open_app" ? "Запуск: " + args.at("name").get<std::string>() : std::string("Текст введён.")));
        messages.push_back({"assistant", raw});
        messages.push_back({"tool", result.output});
    }
    return "Достигнут лимит шагов.";
}
