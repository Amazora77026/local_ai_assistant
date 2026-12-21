#include "agent/ToolRegistry.h"
#include <sstream>

void ToolRegistry::register_tool(std::unique_ptr<Tool> tool) {
	if (tool == nullptr) {
		return;
	}
	std::string key = tool->name();
	tools_[key] = std::move(tool);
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