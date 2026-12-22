#include "agent/ToolRegistry.h"
#include <sstream>
#include "agent/grammar.h"

namespace {
auto& factories() {
    static std::vector<ToolRegistry::Factory> entries;
    return entries;
}
}

bool ToolRegistry::add_factory(Factory factory) {
    factories().push_back(factory);
    return true;
}

void ToolRegistry::load_registered() {
    for (auto factory : factories()) register_tool(factory());
}

std::string ToolRegistry::routing_grammar() const {
    std::string rule = "root ::= \"CHAT\"";
    for (const auto& [name, tool] : tools_)
        if (tool->routable()) rule += " | " + Grammar::literal(name);
    return rule + "\n";
}

std::string ToolRegistry::args_grammar(const std::string& name) const {
    return Grammar::arguments(nlohmann::json::parse(tools_.at(name)->args_schema()));
}

bool ToolRegistry::valid(const std::string& name, const nlohmann::json& args) const {
    return find(name) && Grammar::valid(nlohmann::json::parse(find(name)->args_schema()), args);
}

void ToolRegistry::register_tool(std::unique_ptr<Tool> tool) {
	if (tool == nullptr) {
		return;
	}
	std::string key = tool->name();
	if (key.empty() || key.find_first_not_of("abcdefghijklmnopqrstuvwxyz_0123456789") != std::string::npos || find(key))
        throw std::invalid_argument("Invalid or duplicate tool: " + key);
    Grammar::arguments(nlohmann::json::parse(tool->args_schema()));
    tools_.emplace(key, std::move(tool));
}

Tool* ToolRegistry::find(const std::string& name) {
	auto it = tools_.find(name);
	if (it == tools_.end()) {
		return nullptr;
	}
	return it->second.get();
}

const Tool* ToolRegistry::find(const std::string& name) const{
	auto it = tools_.find(name);
	if (it == tools_.end()) {
		return nullptr;
	}
	return it->second.get();
}

std::vector<std::string> ToolRegistry::names() const {
	std::vector<std::string> out;
	out.reserve(tools_.size());
	for (const auto& [key, tool] : tools_) {
		out.push_back(key);
	}
	return out;
}

std::string ToolRegistry::describe_all() const {
	std::ostringstream os;
	for (const auto& [key, tool] : tools_) {
		os << "key " << key << ": " << tool->description() << " args_schema=" << tool->args_schema() << "\n";
	}
	return os.str();
}
