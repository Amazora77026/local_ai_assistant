#pragma once
#include <functional>
#include <windows.h>
#include <string>

struct VoiceInput {
    std::string executable;
    std::string model;
    int seconds;
    bool cpu;

    // Empty filename selects the default microphone.
    std::string transcribe(const std::string& filename = {}, HANDLE stop = nullptr,
                           std::function<void(bool)> recording = {}) const;
};
