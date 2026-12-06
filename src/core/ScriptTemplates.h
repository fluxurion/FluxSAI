#pragma once

#include "SmartTypes.h"
#include <string>
#include <vector>

namespace flux {

const std::vector<ScriptTemplate>& GetBuiltinTemplates();

std::vector<ScriptTemplate> GetAllTemplatesSorted(const std::vector<ScriptTemplate>& custom_templates);

// Instantiate a template as a fresh script with the given entryorguid
void InstantiateTemplate(
    const ScriptTemplate& tmpl,
    CoreProfile profile,
    int64_t entryorguid,
    std::vector<SmartScriptRow>& out_rows,
    std::vector<ConditionRow>& out_conditions);

// Append a template's events/actions into an existing script buffer, re-indexing IDs and links
void AppendTemplateToScript(
    const ScriptTemplate& tmpl,
    CoreProfile profile,
    int64_t entryorguid,
    uint8_t target_source_type,
    std::vector<SmartScriptRow>& io_rows,
    std::vector<ConditionRow>& io_conditions);

} // namespace flux
