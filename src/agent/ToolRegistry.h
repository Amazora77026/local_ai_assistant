#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "agent/Tool.h"

class ToolRegistry {
private:
	std::unordered_map<std::string, std::unique_ptr<Tool>> tools_;
public:
	ToolRegistry() = default;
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