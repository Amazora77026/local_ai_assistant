#include "agent/ToolRegistry.h"
#include "tools/FinishTool.h"

std::string FinishTool::name() const{
	return "finish";
}

std::string FinishTool::description() const {
	return "Finish the task and return the final answer to the user. args: {\"text\": \"done\"}";
}

std::string FinishTool::args_schema() const {
    return R"({"type":"object","properties":{"text":{"type":"string"}},"required":["text"]})";
}

ToolResult FinishTool::invoke(const nlohmann::json& args) {
    if (!args.contains("text") || !args["text"].is_string()) {
        return { false, "нету аргумента 'text' или он неверный" };
    }
    std::string text = args["text"].get<std::string>();
    return { true, text };
}

REGISTER_TOOL(FinishTool)
