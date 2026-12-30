#pragma once
#include "hero_queries.hpp"
#include <string>

namespace game { enum class SysStatus : unsigned; }

namespace adventure {
// A null output runs the same parser without formatting or allocation.
game::SysStatus parseScriptLog(std::span<const vm::Word> data, std::string* output = nullptr);
// Formats only the message. The caller owns presentation of tick and team.
std::string formatScriptLog(const ScriptLog& entry);
}
