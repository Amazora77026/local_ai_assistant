#include "tools/OpenAppTool.h"
#include "tools/AppCatalog.h"

std::string OpenAppTool::name() const {
    return "open_app";
}

std::string OpenAppTool::description() const {
    return "открывает прогу. Пример: {\"name\": \"notepad\"}";
}

std::string OpenAppTool::args_schema() const {
    return R"({"type":"object","properties":{"name":{"type":"string"}},"required":["name"]})";
}

ToolResult OpenAppTool::invoke(const nlohmann::json& args) {
    if (!args.contains("name") || !args["name"].is_string()) {
        return { false, "нету аргумента 'name' или он неверный" };
    }
    return AppCatalog::launch(args.at("name").get<std::string>(),
                              args.value("_explicit", false), args.value("_dry_run", false));
}
