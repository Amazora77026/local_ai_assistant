#include <windows.h>
#include "agent/AgentLoop.h"
#include <iostream>
#include <set>

namespace {
std::string normalize(const std::string& user_input) {
    auto normalized = user_input;
    int count = MultiByteToWideChar(CP_UTF8, 0, user_input.data(), int(user_input.size()), nullptr, 0);
    std::wstring wide(count, 0);
    MultiByteToWideChar(CP_UTF8, 0, user_input.data(), int(user_input.size()), wide.data(), count);
    CharLowerBuffW(wide.data(), count);
    normalized.resize(WideCharToMultiByte(CP_UTF8, 0, wide.data(), count, nullptr, 0, nullptr, nullptr));
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), count, normalized.data(), int(normalized.size()), nullptr, nullptr);
    normalized.erase(0, normalized.find_first_not_of(" \t"));
    normalized.erase(normalized.find_last_not_of(" \t.!") + 1);
    return normalized;
}
}

AgentLoop::AgentLoop(LlmEngine& llm, ToolRegistry& tools, AgentConfig cfg)
    : llm_(llm), tools_(tools), cfg_(cfg) {}

void AgentLoop::request_stop() { stop_ = true; }

std::string AgentLoop::run(const std::string& user_input, const std::string& system_prompt,
                           const std::string& screen_context) {
    using nlohmann::json;
    stop_ = false;
    auto remember = [&](std::string reply) {
        dialogue_.push_back({"user", user_input});
        dialogue_.push_back({"assistant", reply});
        if (dialogue_.size() > 8) dialogue_.erase(dialogue_.begin(), dialogue_.begin() + 2);
        return reply;
    };

    std::string catalog;
    for (const auto& id : tools_.names())
        catalog += id + " — " + tools_.find(id)->description() + "\n";
    std::string request = user_input;
    std::set<std::string> executed;
    std::string summary;
    for (int step = 1; step <= cfg_.max_steps; ++step) {
        if (stop_) return "Остановлено.";
        request.erase(0, request.find_first_not_of(" \t"));
        if (request.empty()) return summary;

        auto normalized = normalize(request);
        for (std::string polite : {"пожалуйста, ", "пожалуйста "}) {
            if (normalized.starts_with(polite)) {
                request.erase(0, polite.size());
                normalized.erase(0, polite.size());
                break;
            }
        }
        DirectCall direct;
        const bool conversation = normalized.starts_with("как ") || normalized.starts_with("не ") ||
            normalized.starts_with("объясни ") || normalized.starts_with("сколько будет ");
        std::string name;
        if (normalized.starts_with("не ")) return remember("Хорошо, ничего не выполняю.");
        if (conversation) name = "CHAT";
        else for (const auto& candidate : tools_.names()) {
            auto match = tools_.find(candidate)->match(request, normalized, step > 1);
            if (match.args.is_null()) continue;
            if (!name.empty()) return "Несколько инструментов распознали команду. Уточните запрос.";
            name = candidate;
            direct = std::move(match);
        }
        if (name.empty()) {
            std::vector<Message> route{
                {"system", "Верни только имя подходящего инструмента для последней просьбы. "
                    "Для обычного общения, объяснений, запретов, сочинения текста и вопросов об инструкциях выбирай CHAT. "
                    "Приветствия, арифметика, общие вопросы всегда CHAT. Когда сомневаешься, выбирай CHAT. Для запроса текущих данных выбери инструмент, если он доступен.\n" + catalog},
                {"user", request}
            };
            name = llm_.chat_grammar(route, tools_.routing_grammar());
        }
        if (stop_) return "Остановлено.";
        std::vector<Message> messages{{"system", system_prompt}};
        messages.insert(messages.end(), dialogue_.begin(), dialogue_.end());
        if (!summary.empty()) messages.push_back({"tool", summary});
        if (!screen_context.empty()) messages.push_back({"user", "Данные экрана:\n" + screen_context});
        messages.push_back({"user", request});
        if (name == "CHAT") {
            return remember(summary + llm_.chat(messages));
        }

        auto* tool = tools_.find(name);
        if (!tool) return "Неизвестный инструмент: " + name;
        const bool explicitCall = !direct.args.is_null();
        auto args = direct.args;
        if (!explicitCall) {
            if (step == 1 && normalized.find(" сам") == std::string::npos && !normalized.ends_with(" его")) messages = {{"system",""},{"user",request}};
            messages.front().content = "Верни только объект аргументов для " + name + ". " +
                tool->description() + " Копируй значения из запроса дословно. Схема: " + tool->args_schema();
            auto raw = llm_.chat_grammar(messages, tools_.args_grammar(name));
            args = json::parse(raw, nullptr, false);
        }
        if (!tools_.valid(name, args)) return "Некорректные аргументы: " + name;
        auto call = json{{"tool",name},{"args",args}}.dump();
        if (!executed.insert(call).second) return "Остановлено: повтор действия.";
        if (stop_) return "Остановлено.";
        std::cout << "[" << step << "] " << call << std::endl;
        auto result = tool->execute(args, {cfg_.dry_run, explicitCall, request});
        if (!result.ok) return result.output;
        if (cfg_.dry_run) summary += "[dry-run] ";
        summary += result.output;
        if (direct.remaining.empty()) return cfg_.dry_run ? summary : remember(summary);
        summary += "\n";
        request = direct.remaining;
    }
    return summary + "Достигнут лимит шагов.";
}
