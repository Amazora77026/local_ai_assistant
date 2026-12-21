#pragma once
#include <string>
#include "agent/Tool.h"

class FinishTool : public Tool {
public:
    std::string name() const override;         // → "finish"
    std::string description() const override;  // → "Finish the task, return final answer..."
    std::string args_schema() const override;  // → JSON Schema с полем "text"
    ToolResult invoke(const nlohmann::json& args) override;
};