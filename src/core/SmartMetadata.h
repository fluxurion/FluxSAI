#pragma once

#include "SmartTypes.h"
#include <string>
#include <vector>

namespace flux {

const std::vector<EnumOption>& GetSourceTypes(CoreProfile profile);
const std::vector<EnumOption>& GetEvents(CoreProfile profile);
const std::vector<EnumOption>& GetActions(CoreProfile profile);
const std::vector<EnumOption>& GetTargets(CoreProfile profile);
const std::vector<EnumOption>& GetEventFlags(CoreProfile profile);
const std::vector<EnumOption>& GetConditionTypes(CoreProfile profile);
const std::vector<EnumOption>& GetConditionSourceTypes(CoreProfile profile);

std::string GetEventTooltip(CoreProfile profile, int value);
std::string GetActionTooltip(CoreProfile profile, int value);
std::string GetTargetTooltip(CoreProfile profile, int value);
std::string GetEventFlagTooltip(CoreProfile profile, int value);
std::string GetConditionTooltip(CoreProfile profile, int value);

std::string GetSourceTypeLabel(CoreProfile profile, int source_type);
std::string GetEventLabel(CoreProfile profile, int event_type);
std::string GetActionLabel(CoreProfile profile, int action_type);
std::string GetTargetLabel(CoreProfile profile, int target_type);
std::string GetConditionLabel(CoreProfile profile, int cond_type);

std::vector<ParamDef> GetEventParams(CoreProfile profile, int event_type);
std::vector<ParamDef> GetActionParams(CoreProfile profile, int action_type);
std::vector<ParamDef> GetTargetParams(CoreProfile profile, int target_type);

bool EventHasParamString(CoreProfile profile, int event_type);
bool TargetHasCoords(CoreProfile profile, int target_type);
ConditionTypeMeta GetConditionMeta(CoreProfile profile, int cond_type);

std::vector<EventGroup> GroupByEvent(const std::vector<SmartScriptRow>& rows);
std::string GenerateScriptComment(CoreProfile profile, const SmartScriptRow& row);
std::string GenerateConditionDescription(CoreProfile profile, const ConditionRow& cond);

} // namespace flux
