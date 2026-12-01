#pragma once

#include "SmartTypes.h"
#include <string>
#include <vector>

namespace flux {

std::string EscapeSqlString(const std::string& s);
std::string EscapeXml(const std::string& s);

std::string GenerateDeleteSQL(int64_t entryorguid, uint8_t source_type);
std::string GenerateUpdateTemplateSQL(int64_t entryorguid, uint8_t source_type);
std::string GenerateInsertSQL(CoreProfile profile, const SmartScriptRow& row);
std::string GenerateConditionInsertSQL(CoreProfile profile, const ConditionRow& cond);

std::string GenerateFullExportSQL(
    CoreProfile profile,
    const std::vector<SmartScriptRow>& rows,
    const std::vector<ConditionRow>& conditions,
    bool include_header = true);

std::string HighlightSqlToRml(const std::string& sql);

bool SaveEntryToFile(
    CoreProfile profile,
    const std::string& exe_dir,
    const std::vector<SmartScriptRow>& rows,
    const std::vector<ConditionRow>& conditions,
    std::string& out_message);

} // namespace flux
