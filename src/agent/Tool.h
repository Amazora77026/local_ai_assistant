#pragma once
#include <string>
#include <nlohmann/json.hpp>

struct ToolResult {
	bool ok = false;
	std::string output;
};

class LlmEngine;
struct ToolContext {
    bool dry_run;
    bool direct;
    std::string request;
    LlmEngine* model = nullptr;
};

struct DirectCall {
    nlohmann::json args;
    std::string remaining;
    bool needs_history = false;
};

class Tool {
public:
    virtual bool routable() const { return true; }
    // A match can provide literal arguments or request context-based extraction.
    virtual DirectCall match(const std::string&, const std::string&, bool) const { return {}; }
    virtual ToolResult execute(const nlohmann::json& args, const ToolContext& ctx) {
        if (ctx.dry_run) return {true, name() + " " + args.dump()};
        return invoke(args);
    }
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
