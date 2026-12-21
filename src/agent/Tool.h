#pragma once
#include <string>
#include <nlohmann/json.hpp>

struct ToolResult {
	bool ok = false;
	std::string output;
};

class Tool {
public:
	virtual ~Tool() = default;
    //Имя тулза
	virtual std::string name() const = 0;
	//Описание тулза
	virtual std::string description() const = 0;
	//json schema аргументов
	virtual std::string args_schema() const = 0;
	//выполнить действие
	virtual ToolResult invoke(const nlohmann::json& args) = 0;
};