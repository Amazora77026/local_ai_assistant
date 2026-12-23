#pragma once
#include "window/WindowManager.h"
#include <filesystem>

namespace WindowManager {
ToolResult saveNotepad(const Target& editor, const std::filesystem::path& path);
}
