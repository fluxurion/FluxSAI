#pragma once

#include "SmartTypes.h"
#include <string>
#include <vector>

namespace flux {

struct ParseResult {
    std::vector<SmartScriptRow> scripts;
    std::vector<ConditionRow> conditions;
};

ParseResult ParseSqlScript(const std::string& sql, CoreProfile fallback_profile = CoreProfile::HeronCore);

} // namespace flux
