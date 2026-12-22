#pragma once
#include <memory>
#include <string>
#include <map>
#include <vector>
#include "agent/Tool.h"

class ToolRegistry {
private:
	std::map<std::string, std::unique_ptr<Tool>> tools_;
public:
	ToolRegistry() = default;
    using Factory = std::unique_ptr<Tool>(*)();
    static bool add_factory(Factory factory);
    void load_registered();
    std::string routing_grammar() const;
    std::string args_grammar(const std::string& name) const;
    bool valid(const std::string& name, const nlohmann::json& args) const;
	~ToolRegistry() = default;
	//удаление копирования
	ToolRegistry(const ToolRegistry&) = delete;
	ToolRegistry& operator=(const ToolRegistry&) = delete;
	//перемещение - по умолчанию
	ToolRegistry(ToolRegistry&&) = default;
	ToolRegistry& operator=(ToolRegistry&&) = default;
	//методы
	//добавть инструмент в реестр
	void register_tool(std::unique_ptr<Tool> tool);
	//найти по имени
	Tool* find(const std::string& name);
	const Tool* find(const std::string& name) const;
	//список имен
	std::vector<std::string> names() const;
	//сводное описание всех инструментов
	std::string describe_all() const;
};

#define REGISTER_TOOL(T) namespace { const bool registered_##T = ToolRegistry::add_factory(\
    []() -> std::unique_ptr<Tool> { return std::make_unique<T>(); }); }
