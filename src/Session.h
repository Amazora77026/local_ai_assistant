#pragma once
#include "agent/AgentLoop.h"
#include "voice/VoiceInput.h"

struct Session {
    ToolRegistry tools;
    std::unique_ptr<LlmEngine> engine, small;
    std::unique_ptr<IntentRouter> router;
    std::unique_ptr<AgentLoop> loop;
    VoiceInput voice;
    std::string prompt, routeLabel;

    Session(AgentConfig agent, bool cpu = false, std::string routing = {});
    std::string windows(const std::string& filter) const;
};
