#pragma once

#include "CoreProfile.h"
#include <cstdint>
#include <string>
#include <vector>

namespace flux {

enum class Lang {
    En = 0,
    Hu = 1,
};

enum class Theme {
    Dark = 0,
    Light = 1,
};

enum class UiStyle {
    Compact = 0,
    Classic = 1,
};

enum class SaveMode {
    Auto = 0,
    Manual = 1,
};

struct EnumOption {
    int value = 0;
    std::string label;
    std::string comment;
};

struct ParamDef {
    std::string label;
    int index = 0; // 1-based
};

struct ConditionFieldMeta {
    std::string label_en;
    std::string label_hu;
};

struct ConditionTypeMeta {
    bool has_value1 = false;
    bool has_value2 = false;
    bool has_value3 = false;
    bool has_target = true;
    ConditionFieldMeta value1;
    ConditionFieldMeta value2;
    ConditionFieldMeta value3;
};

struct SmartScriptRow {
    int64_t entryorguid = 0;
    uint8_t source_type = 0;
    uint16_t id = 0;
    uint16_t link = 0;
    std::string difficulties; // HeronCore `Difficulties` column
    uint8_t event_type = 0;
    uint16_t event_phase_mask = 0;
    uint8_t event_chance = 100;
    uint32_t event_flags = 0;
    uint32_t event_param1 = 0;
    uint32_t event_param2 = 0;
    uint32_t event_param3 = 0;
    uint32_t event_param4 = 0;
    uint32_t event_param5 = 0;
    std::string event_param_string; // TrinityCore `event_param_string` column
    uint16_t action_type = 0;
    int32_t action_param1 = 0;
    int32_t action_param2 = 0;
    int32_t action_param3 = 0;
    int32_t action_param4 = 0;
    int32_t action_param5 = 0;
    int32_t action_param6 = 0;
    uint8_t target_type = 0;
    uint32_t target_param1 = 0;
    uint32_t target_param2 = 0;
    uint32_t target_param3 = 0;
    uint32_t target_param4 = 0; // HeronCore `target_param4` column
    float target_x = 0.0f;
    float target_y = 0.0f;
    float target_z = 0.0f;
    float target_o = 0.0f;
    std::string comment;
    int ui_event_id = -1; // internal UI grouping id
    bool operator==(const SmartScriptRow&) const = default;
};

struct ConditionRow {
    int32_t source_type_or_reference_id = 22;
    uint32_t source_group = 0;
    int32_t source_entry = 0;
    uint32_t source_id = 0;
    uint32_t else_group = 0;
    int32_t condition_type_or_reference = 0;
    uint8_t condition_target = 0;
    uint32_t condition_value1 = 0;
    uint32_t condition_value2 = 0;
    uint32_t condition_value3 = 0;
    bool negative_condition = false;
    uint32_t error_type = 0; // TrinityCore `ErrorType` column
    uint32_t error_text_id = 0;
    std::string script_name;
    std::string comment; // HeronCore optional `Comment` column
    bool operator==(const ConditionRow&) const = default;
};

struct EventGroup {
    std::string key;
    std::string event_id; // e.g. "ev-0"
    uint8_t event_type = 0;
    uint16_t event_phase_mask = 0;
    uint8_t event_chance = 100;
    uint32_t event_flags = 0;
    uint32_t event_param1 = 0;
    uint32_t event_param2 = 0;
    uint32_t event_param3 = 0;
    uint32_t event_param4 = 0;
    uint32_t event_param5 = 0;
    std::string event_param_string;
    std::string difficulties;
    std::vector<size_t> rows; // indices into scripts vector
};

struct DbConfig {
    std::string host = "127.0.0.1";
    uint16_t port = 3306;
    std::string user = "trinity";
    std::string password = "trinity";
    std::string database = "world";
    bool operator==(const DbConfig&) const = default;
};

struct TemplateEntry {
    int64_t entry = 0;
    std::string name;
};

struct CreatureTemplateInfo {
    uint32_t entry = 0;
    std::string name;
    std::string ainame;
    std::string scriptname;
};

struct NameSearchResult {
    std::vector<TemplateEntry> entries;
    std::vector<SmartScriptRow> scripts;
};

struct CachedScript {
    int64_t entryorguid = 0;
    uint8_t source_type = 0;
    size_t row_count = 0;
    size_t event_count = 0;
    size_t action_count = 0;
    size_t condition_count = 0;
    std::string first_event_label;
    std::string first_action_label;
    int64_t timestamp = 0;
    bool is_online = false;
};

struct AppSettings {
    CoreProfile core_profile = CoreProfile::HeronCore;
    Lang lang = Lang::En;
    Theme theme = Theme::Dark;
    UiStyle ui_style = UiStyle::Compact;
    SaveMode save_mode = SaveMode::Auto;
    DbConfig db;
    bool has_saved_db = false;
};

struct ScriptTemplate {
    std::string id;
    std::string name_en;
    std::string name_hu;
    std::string description_en;
    std::string description_hu;
    std::string category; // Combat, Quest, GameObject, Actionlist, RP & Emote, Waypoint, Phasing, Custom
    uint8_t source_type = 0;
    int usage_count = 0;
    std::vector<SmartScriptRow> rows;
    std::vector<ConditionRow> conditions;
    bool is_custom = false;
};

inline SmartScriptRow CreateEmptyScriptRow(int64_t entryorguid = 0, uint8_t source_type = 0) {
    SmartScriptRow r;
    r.entryorguid = entryorguid;
    r.source_type = source_type;
    r.event_chance = 100;
    return r;
}

inline ConditionRow CreateEmptyConditionRow() {
    ConditionRow c;
    c.source_type_or_reference_id = 22;
    return c;
}

} // namespace flux
