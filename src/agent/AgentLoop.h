#pragma once
#include <atomic>
#include <string>
#include <vector>
#include "llm/LlmEngine.h"
#include "agent/IntentRouter.h"

struct AgentConfig {
	//макс шагов агента защита от циклов
	int max_steps = 8;
	//вызов без инструментов(false - делает, true - только пишет)
	bool dry_run = false;
};

class AgentLoop {
public:
	//конструктор
	AgentLoop(LlmEngine& llm, ToolRegistry& tools, IntentRouter& router, AgentConfig cfg);
	//деструктор
	~AgentLoop() = default;
	//удаление копирования
	AgentLoop(const AgentLoop&) = delete;
	AgentLoop& operator=(const AgentLoop&) = delete;
	//user_input - задача пользователя, system_promt - системный промпт(личность правила и т д), screen_context - ocr текст окна, дефолтно можно не чекать ocr, ret - ответ llm
	std::string run(const std::string& user_input, const std::string& system_prompt, const std::string& screen_context = "");
	//попросить остановиться может вызываться ctrl+c или из gui в будущем
	void request_stop();
    void reset() { dialogue_.clear(); }
private:
	//ссылка на движок
	LlmEngine& llm_;
	//ссылка на реестр
	ToolRegistry& tools_;
    IntentRouter& router_;
	//копия cfg
	AgentConfig cfg_;
	//флаг отмены
	std::atomic<bool> stop_{ false };
	//история сообщений
	std::vector<Message> dialogue_;
};
