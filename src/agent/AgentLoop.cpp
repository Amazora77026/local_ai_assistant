#include "agent/AgentLoop.h"

AgentLoop::AgentLoop(LlmEngine& llm, ToolRegistry& tools, AgentConfig cfg) : llm_(llm), tools_(tools), cfg_(cfg) {}

void AgentLoop::request_stop() {
	stop_ = true;
}

std::string AgentLoop::run(const std::string& user_input, const std::string& system_prompt, const std::string& screen_context) {
	(void)user_input;
	(void)system_prompt;
	(void)screen_context;
	return "[stub] AgentLoop::run — not implemented yet";
}