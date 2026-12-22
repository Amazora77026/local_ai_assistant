#pragma once
#include <string>
#include "agent/Tool.h"

class OpenAppTool : public Tool{
public:
    DirectCall match(const std::string& input, const std::string& normalized, bool followUp) const override;
    ToolResult execute(const nlohmann::json& args, const ToolContext& ctx) override;
	//ret имя тулза
	std::string name() const override;
	//ret опизание тулза
	std::string description() const override;
	//ret json schema: {"type":"object","properties":{"name":{"type":"string"}},"required":["name"]}
	std::string args_schema() const override;
	//ret результат работы, делает то что описано в args
	ToolResult invoke(const nlohmann::json& args) override;
};
