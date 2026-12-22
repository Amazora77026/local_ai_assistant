#pragma once
#include "agent/Tool.h"

namespace AppCatalog {
std::string list(const std::string& query);
ToolResult launch(const std::string& query, bool explicitRequest, bool dryRun);
}
