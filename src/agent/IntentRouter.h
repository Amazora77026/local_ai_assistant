#pragma once
#include "agent/ToolRegistry.h"
#include "llm/LlmEngine.h"

enum class IntentKind { Chat, Tool, Cancel, Clarify };

struct Intent {
    IntentKind kind;
    std::string request;
    std::string name;
    DirectCall direct;
    bool from_model = false;
    bool use_history = false;

    std::string describe() const;
};

// Only selects a route. Execution and conversation history belong to AgentLoop.
class IntentRouter {
public:
    IntentRouter(LlmEngine& model, const ToolRegistry& tools) : model_(model), tools_(tools) {}
    Intent route(std::string request, bool follow_up = false) const;
private:
    LlmEngine& model_;
    const ToolRegistry& tools_;
};
