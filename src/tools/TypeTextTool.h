#pragma once
#include <string>
#include "agent/Tool.h"

class TypeTextTool : public Tool {
public:
    DirectCall match(const std::string& input, const std::string& normalized, bool followUp) const override;
    ToolResult execute(const nlohmann::json& args, const ToolContext& ctx) override;
    std::string name() const override;         // → "type_text"
    std::string description() const override;
    std::string args_schema() const override;  // → JSON Schema с полем "text"
    ToolResult invoke(const nlohmann::json& args) override;
};
