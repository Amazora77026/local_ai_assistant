#include "tools/OpenAppTool.h"
#include <windows.h>
#include <shellapi.h>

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
    std::string name = args["name"].get<std::string>();
    HINSTANCE result = ShellExecuteA(nullptr, "open", name.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)result <= 32) {
        return { false, "ShellExecuteA failed (code " + std::to_string((INT_PTR)result) + ")" };
    }
    return { true, "opened: " + name };
}