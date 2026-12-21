#pragma once
#include <string>
#include "agent/Tool.h"

class TypeTextTool : public Tool {
public:
    std::string name() const override;         // → "type_text"
    std::string description() const override;  // → "Type text into the active window..."
    std::string args_schema() const override;  // → JSON Schema с полем "text"
    ToolResult invoke(const nlohmann::json& args) override;
};