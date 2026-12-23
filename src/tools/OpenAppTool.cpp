#include "agent/ToolRegistry.h"
#include "tools/OpenAppTool.h"
#include "tools/AppCatalog.h"

std::string OpenAppTool::name() const {
    return "open_app";
}

std::string OpenAppTool::description() const {
    return "Запустить установленную программу по названию.";
}

std::string OpenAppTool::args_schema() const {
    return R"({"type":"object","properties":{"name":{"type":"string"}},"required":["name"]})";
}

ToolResult OpenAppTool::invoke(const nlohmann::json& args) {
    if (!args.contains("name") || !args["name"].is_string()) {
        return { false, "нету аргумента 'name' или он неверный" };
    }
    return AppCatalog::launch(args.at("name").get<std::string>(), false, false);
}

ToolResult OpenAppTool::execute(const nlohmann::json& args, const ToolContext& ctx) {
    return AppCatalog::launch(args.at("name").get<std::string>(), ctx.direct, ctx.dry_run);
}

DirectCall OpenAppTool::match(const std::string& input, const std::string& normalized, bool followUp) const {
    for (std::string verb : {"запусти приложение ", "открой приложение ", "открой ", "запусти ", "open "}) {
        if (!normalized.starts_with(verb)) continue;
        auto subject = normalized.substr(verb.size());
        auto next = subject.find(" и ");
        std::string rest;
        if (next != std::string::npos) {
            rest = input.substr(verb.size() + next + std::string(" и ").size());
            subject.resize(next);
        }
        for (int i=0; i<3; ++i) {
            bool stripped=false;
            for (std::string prefix : {"ещё один ", "еще один ", "ещё одну ", "еще одну ",
                    "ещё одно ", "еще одно ", "новое окно ", "новый ", "новой ", "новую ", "новое ",
                    "второй ", "вторую ", "ещё ", "еще ", "один ", "одну "}) {
                if (subject.starts_with(prefix) && subject.size()>prefix.size()) {
                    subject.erase(0,prefix.size());
                    stripped=true;
                    break;
                }
            }
            if (!stripped) break;
        }
        if (subject == "сам" || subject == "его" || subject == "её" || subject == "ее") return {nullptr, rest, true};
        return {{{"name", subject}}, rest};
    }
    return {};
}

REGISTER_TOOL(OpenAppTool)
