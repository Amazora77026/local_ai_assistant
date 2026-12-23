#include "agent/AgentLoop.h"
#include <iostream>
#include <set>

AgentLoop::AgentLoop(LlmEngine& llm, ToolRegistry& tools, IntentRouter& router, AgentConfig cfg)
    : llm_(llm), tools_(tools), router_(router), cfg_(cfg) {}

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

    std::string request = user_input;
    std::set<std::string> executed;
    std::string summary;
    for (int step = 1; step <= cfg_.max_steps; ++step) {
        if (stop_) return "Остановлено.";
        request.erase(0, request.find_first_not_of(" \t"));
        if (request.empty()) return summary;

        auto intent = router_.route(request, step > 1);
        if (stop_) return "Остановлено.";
        if (intent.kind == IntentKind::Cancel) return remember(summary + "Хорошо, ничего не выполняю.");
        if (intent.kind == IntentKind::Clarify) return summary + "Уточните запрос.";
        request = intent.request;
        const auto& name = intent.name;
        const auto& direct = intent.direct;
        std::vector<Message> messages{{"system", system_prompt}};
        messages.insert(messages.end(), dialogue_.begin(), dialogue_.end());
        if (!summary.empty()) messages.push_back({"tool", summary});
        if (!screen_context.empty()) messages.push_back({"user", "Данные экрана:\n" + screen_context});
        messages.push_back({"user", request});
        if (intent.kind == IntentKind::Chat) {
            return remember(summary + llm_.chat(messages));
        }

        auto* tool = tools_.find(name);
        if (!tool) return "Неизвестный инструмент: " + name;
        const bool explicitCall = !direct.args.is_null();
        auto args = direct.args;
        if (!explicitCall) {
            if (direct.needs_history && dialogue_.empty() && summary.empty())
                return "Уточните, к чему относится команда.";
            if (!intent.use_history) messages = {{"system",""},{"user",request}};
            if (json::parse(tool->args_schema()).at("properties").empty()) {
                args = json::object();
            } else {
                messages.front().content = "Верни только объект аргументов для " + name + ". " +
                    tool->description() + " Копируй значения из запроса дословно. Схема: " + tool->args_schema();
                auto raw = llm_.chat_grammar(messages, tools_.args_grammar(name));
                args = json::parse(raw, nullptr, false);
            }
        }
        if (!tools_.valid(name, args)) return "Некорректные аргументы: " + name;
        auto call = json{{"tool",name},{"args",args}}.dump();
        if (!executed.insert(call).second) return "Остановлено: повтор действия.";
        if (stop_) return "Остановлено.";
        std::cout << "[" << step << "] " << call << std::endl;
        auto result = tool->execute(args, {cfg_.dry_run, explicitCall, request, &llm_});
        if (!result.ok) return result.output;
        if (cfg_.dry_run) summary += "[dry-run] ";
        summary += result.output;
        if (direct.remaining.empty()) return cfg_.dry_run ? summary : remember(summary);
        summary += "\n";
        request = direct.remaining;
    }
    return summary + "Достигнут лимит шагов.";
}
