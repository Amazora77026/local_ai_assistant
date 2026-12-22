#include "agent/IntentRouter.h"
#include <windows.h>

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


std::string Intent::describe() const {
    std::string source = from_model ? "[model] " : "[rule] ";
    switch (kind) {
    case IntentKind::Cancel: return source + "CANCEL";
    case IntentKind::Chat: return source + "CHAT";
    case IntentKind::Clarify: return source + "CLARIFY";
    case IntentKind::Tool: return source + name;
    }
    return source + "UNKNOWN";
}

Intent IntentRouter::route(std::string request, bool follow_up) const {
    request.erase(0, request.find_first_not_of(" \t"));
    auto normalized = normalize(request);
    for (std::string polite : {"пожалуйста, ", "пожалуйста "}) {
        if (!normalized.starts_with(polite)) continue;
        request.erase(0, polite.size());
        normalized.erase(0, polite.size());
        break;
    }

    Intent intent{IntentKind::Chat, request};
    if (normalized.empty()) {
        intent.kind = IntentKind::Clarify;
        return intent;
    }
    for (auto prefix : {"не открывай", "не запускай", "не пиши", "не вводи", "не нажимай", "не печатай"}) {
        if (normalized.starts_with(prefix)) {
            intent.kind = IntentKind::Cancel;
            return intent;
        }
    }
    const bool politeQuestion = normalized.starts_with("не мог бы ") || normalized.starts_with("не могла бы ");
    if (!politeQuestion) for (auto prefix : {"как ", "объясни ", "расскажи ", "сколько будет ", "что такое ",
                        "не ", "напиши стих", "напиши рассказ", "переведи "}) {
        if (normalized.starts_with(prefix)) return intent;
    }
    if (normalized == "привет" || normalized == "здравствуй" || normalized == "здравствуйте")
        return intent;

    std::string catalog;
    for (const auto& id : tools_.names()) {
        const auto* tool = tools_.find(id);
        if (!tool->routable()) continue;
        auto match = tool->match(request, normalized, follow_up);
        if (!match.args.is_null() || match.needs_history) {
            if (!intent.name.empty()) return {IntentKind::Clarify, request};
            intent.kind = IntentKind::Tool;
            intent.name = id;
            intent.use_history = match.needs_history;
            intent.direct = std::move(match);
        }
        catalog += id + " — " + tool->description() + "\n";
    }
    if (intent.kind == IntentKind::Tool) return intent;

    std::vector<Message> messages{
        {"system", "Определи намерение пользователя. Выбери имя инструмента для прямой просьбы "
            "выполнить действие или узнать текущие данные. Для беседы и вопросов об инструкциях выбирай CHAT. "
            "Вежливая просьба в форме вопроса является действием. Для "
            "арифметики, сочинения текста, запретов и при сомнении выбирай CHAT.\n" + catalog},
        {"user", request}
    };
    auto name = model_.chat_grammar(messages, tools_.routing_grammar());
    intent.from_model = true;
    if (name == "CHAT") return intent;
    if (!tools_.find(name) || !tools_.find(name)->routable()) {
        intent.kind = IntentKind::Clarify;
        return intent;
    }
    intent.name = name;
    intent.kind = IntentKind::Tool;
    intent.use_history = follow_up || normalized.find(" сам") != std::string::npos ||
        normalized.ends_with(" его") || normalized.ends_with(" её");
    return intent;
}
