#include "Storage.h"
#include "SmartMetadata.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace flux {

namespace {

using json = nlohmann::json;

json RowToJson(const SmartScriptRow& r) {
    return json{
        {"entryorguid", r.entryorguid},
        {"source_type", r.source_type},
        {"id", r.id},
        {"link", r.link},
        {"difficulties", r.difficulties},
        {"event_type", r.event_type},
        {"event_phase_mask", r.event_phase_mask},
        {"event_chance", r.event_chance},
        {"event_flags", r.event_flags},
        {"event_param1", r.event_param1},
        {"event_param2", r.event_param2},
        {"event_param3", r.event_param3},
        {"event_param4", r.event_param4},
        {"event_param5", r.event_param5},
        {"event_param_string", r.event_param_string},
        {"action_type", r.action_type},
        {"action_param1", r.action_param1},
        {"action_param2", r.action_param2},
        {"action_param3", r.action_param3},
        {"action_param4", r.action_param4},
        {"action_param5", r.action_param5},
        {"action_param6", r.action_param6},
        {"target_type", r.target_type},
        {"target_param1", r.target_param1},
        {"target_param2", r.target_param2},
        {"target_param3", r.target_param3},
        {"target_param4", r.target_param4},
        {"target_x", r.target_x},
        {"target_y", r.target_y},
        {"target_z", r.target_z},
        {"target_o", r.target_o},
        {"comment", r.comment},
        {"ui_event_id", r.ui_event_id},
    };
}

SmartScriptRow JsonToRow(const json& j) {
    SmartScriptRow r;
    r.entryorguid = j.value("entryorguid", int64_t{0});
    r.source_type = j.value("source_type", uint8_t{0});
    r.id = j.value("id", uint16_t{0});
    r.link = j.value("link", uint16_t{0});
    r.difficulties = j.value("difficulties", std::string{});
    r.event_type = j.value("event_type", uint8_t{0});
    r.event_phase_mask = j.value("event_phase_mask", uint16_t{0});
    r.event_chance = j.value("event_chance", uint8_t{100});
    r.event_flags = j.value("event_flags", uint32_t{0});
    r.event_param1 = j.value("event_param1", uint32_t{0});
    r.event_param2 = j.value("event_param2", uint32_t{0});
    r.event_param3 = j.value("event_param3", uint32_t{0});
    r.event_param4 = j.value("event_param4", uint32_t{0});
    r.event_param5 = j.value("event_param5", uint32_t{0});
    r.event_param_string = j.value("event_param_string", std::string{});
    r.action_type = j.value("action_type", uint16_t{0});
    r.action_param1 = j.value("action_param1", int32_t{0});
    r.action_param2 = j.value("action_param2", int32_t{0});
    r.action_param3 = j.value("action_param3", int32_t{0});
    r.action_param4 = j.value("action_param4", int32_t{0});
    r.action_param5 = j.value("action_param5", int32_t{0});
    r.action_param6 = j.value("action_param6", int32_t{0});
    r.target_type = j.value("target_type", uint8_t{0});
    r.target_param1 = j.value("target_param1", uint32_t{0});
    r.target_param2 = j.value("target_param2", uint32_t{0});
    r.target_param3 = j.value("target_param3", uint32_t{0});
    r.target_param4 = j.value("target_param4", uint32_t{0});
    r.target_x = j.value("target_x", 0.0f);
    r.target_y = j.value("target_y", 0.0f);
    r.target_z = j.value("target_z", 0.0f);
    r.target_o = j.value("target_o", 0.0f);
    r.comment = j.value("comment", std::string{});
    r.ui_event_id = j.value("ui_event_id", -1);
    return r;
}

json CondToJson(const ConditionRow& c) {
    return json{
        {"source_type_or_reference_id", c.source_type_or_reference_id},
        {"source_group", c.source_group},
        {"source_entry", c.source_entry},
        {"source_id", c.source_id},
        {"else_group", c.else_group},
        {"condition_type_or_reference", c.condition_type_or_reference},
        {"condition_target", c.condition_target},
        {"condition_value1", c.condition_value1},
        {"condition_value2", c.condition_value2},
        {"condition_value3", c.condition_value3},
        {"negative_condition", c.negative_condition},
        {"error_type", c.error_type},
        {"error_text_id", c.error_text_id},
        {"script_name", c.script_name},
        {"comment", c.comment},
    };
}

ConditionRow JsonToCond(const json& j) {
    ConditionRow c;
    c.source_type_or_reference_id = j.value("source_type_or_reference_id", 22);
    c.source_group = j.value("source_group", uint32_t{0});
    c.source_entry = j.value("source_entry", int32_t{0});
    c.source_id = j.value("source_id", uint32_t{0});
    c.else_group = j.value("else_group", uint32_t{0});
    c.condition_type_or_reference = j.value("condition_type_or_reference", 0);
    c.condition_target = j.value("condition_target", uint8_t{0});
    c.condition_value1 = j.value("condition_value1", uint32_t{0});
    c.condition_value2 = j.value("condition_value2", uint32_t{0});
    c.condition_value3 = j.value("condition_value3", uint32_t{0});
    c.negative_condition = j.value("negative_condition", false);
    c.error_type = j.value("error_type", uint32_t{0});
    c.error_text_id = j.value("error_text_id", uint32_t{0});
    c.script_name = j.value("script_name", std::string{});
    c.comment = j.value("comment", std::string{});
    return c;
}

json ReadJsonFile(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return json::object();
    try {
        json j;
        ifs >> j;
        return j;
    } catch (...) {
        return json::object();
    }
}

void WriteJsonFile(const std::string& dir, const std::string& path, const json& j) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (ofs.is_open()) {
        ofs << j.dump(2);
    }
}

std::string MakeKey(int64_t entry, uint8_t source_type) {
    return std::to_string(entry) + ":" + std::to_string(source_type);
}

} // namespace

Storage::Storage(std::string app_data_dir) : dir_(std::move(app_data_dir)) {}

std::string Storage::ConfigPath() const {
    return (std::filesystem::path(dir_) / "config.json").string();
}

std::string Storage::CachePath() const {
    return (std::filesystem::path(dir_) / "cache.json").string();
}

std::string Storage::TemplatesPath() const {
    return (std::filesystem::path(dir_) / "templates.json").string();
}

AppSettings Storage::LoadSettings() const {
    AppSettings s;
    json j = ReadJsonFile(ConfigPath());
    if (!j.is_object()) return s;

    s.core_profile = CoreProfileFromString(j.value("core_profile", std::string("heroncore")));
    s.lang = (j.value("lang", std::string("en")) == "hu") ? Lang::Hu : Lang::En;
    s.theme = (j.value("theme", std::string("dark")) == "light") ? Theme::Light : Theme::Dark;
    s.ui_style = (j.value("ui_style", std::string("compact")) == "classic") ? UiStyle::Classic : UiStyle::Compact;
    s.save_mode = (j.value("save_mode", std::string("auto")) == "manual") ? SaveMode::Manual : SaveMode::Auto;
    s.has_saved_db = j.value("has_saved_db", false);

    if (j.contains("db") && j["db"].is_object()) {
        const auto& db = j["db"];
        s.db.host = db.value("host", std::string("127.0.0.1"));
        s.db.port = db.value("port", uint16_t{3306});
        s.db.user = db.value("user", std::string("trinity"));
        s.db.password = db.value("password", std::string("trinity"));
        s.db.database = db.value("database", std::string("world"));
    }
    return s;
}

void Storage::SaveSettings(const AppSettings& s) const {
    json j = {
        {"core_profile", CoreProfileToString(s.core_profile)},
        {"lang", s.lang == Lang::Hu ? "hu" : "en"},
        {"theme", s.theme == Theme::Light ? "light" : "dark"},
        {"ui_style", s.ui_style == UiStyle::Classic ? "classic" : "compact"},
        {"save_mode", s.save_mode == SaveMode::Manual ? "manual" : "auto"},
        {"has_saved_db", s.has_saved_db},
        {"db", {
            {"host", s.db.host},
            {"port", s.db.port},
            {"user", s.db.user},
            {"password", s.db.password},
            {"database", s.db.database},
        }},
    };
    WriteJsonFile(dir_, ConfigPath(), j);
}

std::vector<CachedScript> Storage::LoadRecentScripts() const {
    std::vector<CachedScript> out;
    json j = ReadJsonFile(CachePath());
    if (!j.is_object() || !j.contains("recent") || !j["recent"].is_array()) return out;

    for (const auto& item : j["recent"]) {
        CachedScript cs;
        cs.entryorguid = item.value("entryorguid", int64_t{0});
        cs.source_type = item.value("source_type", uint8_t{0});
        cs.row_count = item.value("row_count", size_t{0});
        cs.event_count = item.value("event_count", size_t{0});
        cs.action_count = item.value("action_count", size_t{0});
        cs.condition_count = item.value("condition_count", size_t{0});
        cs.first_event_label = item.value("first_event_label", std::string{});
        cs.first_action_label = item.value("first_action_label", std::string{});
        cs.timestamp = item.value("timestamp", int64_t{0});
        cs.is_online = item.value("is_online", false);
        out.push_back(std::move(cs));
    }
    return out;
}

bool Storage::LoadCachedRows(
    int64_t entryorguid,
    uint8_t source_type,
    std::vector<SmartScriptRow>& out_rows,
    std::vector<ConditionRow>& out_conditions) const {
    out_rows.clear();
    out_conditions.clear();
    json j = ReadJsonFile(CachePath());
    std::string key = MakeKey(entryorguid, source_type);

    if (j.contains("rows") && j["rows"].is_object() && j["rows"].contains(key)) {
        for (const auto& rj : j["rows"][key]) {
            out_rows.push_back(JsonToRow(rj));
        }
    }
    if (j.contains("conditions") && j["conditions"].is_object() && j["conditions"].contains(key)) {
        for (const auto& cj : j["conditions"][key]) {
            out_conditions.push_back(JsonToCond(cj));
        }
    }
    return !out_rows.empty();
}

void Storage::SaveCachedScript(
    CoreProfile profile,
    int64_t entryorguid,
    uint8_t source_type,
    const std::vector<SmartScriptRow>& rows,
    const std::vector<ConditionRow>& conditions,
    bool is_online) {
    if (entryorguid == 0) return;
    json j = ReadJsonFile(CachePath());
    if (!j.is_object()) j = json::object();
    if (!j.contains("recent") || !j["recent"].is_array()) j["recent"] = json::array();
    if (!j.contains("rows") || !j["rows"].is_object()) j["rows"] = json::object();
    if (!j.contains("conditions") || !j["conditions"].is_object()) j["conditions"] = json::object();

    json new_recent = json::array();
    auto groups = GroupByEvent(rows);
    std::string first_ev = groups.empty() ? "" : GetEventLabel(profile, groups[0].event_type);
    std::string first_act = (!groups.empty() && !groups[0].rows.empty())
        ? GetActionLabel(profile, rows[groups[0].rows[0]].action_type)
        : "";
    int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    new_recent.push_back(json{
        {"entryorguid", entryorguid},
        {"source_type", source_type},
        {"row_count", rows.size()},
        {"event_count", groups.size()},
        {"action_count", rows.size()},
        {"condition_count", conditions.size()},
        {"first_event_label", first_ev},
        {"first_action_label", first_act},
        {"timestamp", now},
        {"is_online", is_online},
    });

    for (const auto& item : j["recent"]) {
        if (new_recent.size() >= 10) break;
        if (item.value("entryorguid", int64_t{0}) == entryorguid &&
            item.value("source_type", uint8_t{0}) == source_type) {
            continue;
        }
        new_recent.push_back(item);
    }
    j["recent"] = std::move(new_recent);

    std::string key = MakeKey(entryorguid, source_type);
    json rows_arr = json::array();
    for (const auto& r : rows) rows_arr.push_back(RowToJson(r));
    j["rows"][key] = std::move(rows_arr);

    json cond_arr = json::array();
    for (const auto& c : conditions) cond_arr.push_back(CondToJson(c));
    j["conditions"][key] = std::move(cond_arr);

    WriteJsonFile(dir_, CachePath(), j);
}

void Storage::RemoveCachedScript(int64_t entryorguid, uint8_t source_type) {
    json j = ReadJsonFile(CachePath());
    if (!j.is_object()) return;

    if (j.contains("recent") && j["recent"].is_array()) {
        json filtered = json::array();
        for (const auto& item : j["recent"]) {
            if (item.value("entryorguid", int64_t{0}) == entryorguid &&
                item.value("source_type", uint8_t{0}) == source_type) {
                continue;
            }
            filtered.push_back(item);
        }
        j["recent"] = std::move(filtered);
    }
    std::string key = MakeKey(entryorguid, source_type);
    if (j.contains("rows") && j["rows"].is_object()) j["rows"].erase(key);
    if (j.contains("conditions") && j["conditions"].is_object()) j["conditions"].erase(key);

    WriteJsonFile(dir_, CachePath(), j);
}

std::vector<ScriptTemplate> Storage::LoadCustomTemplates() const {
    std::vector<ScriptTemplate> out;
    json j = ReadJsonFile(TemplatesPath());
    if (!j.is_object() || !j.contains("templates") || !j["templates"].is_array()) return out;

    for (const auto& tj : j["templates"]) {
        ScriptTemplate t;
        t.id = tj.value("id", std::string{});
        t.name_en = tj.value("name_en", std::string{});
        t.name_hu = tj.value("name_hu", t.name_en);
        t.description_en = tj.value("description_en", std::string{});
        t.description_hu = tj.value("description_hu", t.description_en);
        t.category = tj.value("category", std::string("Custom"));
        t.source_type = tj.value("source_type", uint8_t{0});
        t.usage_count = tj.value("usage_count", 0);
        t.is_custom = true;
        if (tj.contains("rows") && tj["rows"].is_array()) {
            for (const auto& rj : tj["rows"]) t.rows.push_back(JsonToRow(rj));
        }
        if (tj.contains("conditions") && tj["conditions"].is_array()) {
            for (const auto& cj : tj["conditions"]) t.conditions.push_back(JsonToCond(cj));
        }
        if (!t.id.empty() && !t.rows.empty()) out.push_back(std::move(t));
    }
    return out;
}

void Storage::SaveCustomTemplates(const std::vector<ScriptTemplate>& templates) const {
    json arr = json::array();
    for (const auto& t : templates) {
        if (!t.is_custom) continue;
        json rows_arr = json::array();
        for (const auto& r : t.rows) rows_arr.push_back(RowToJson(r));
        json cond_arr = json::array();
        for (const auto& c : t.conditions) cond_arr.push_back(CondToJson(c));
        arr.push_back(json{
            {"id", t.id},
            {"name_en", t.name_en},
            {"name_hu", t.name_hu},
            {"description_en", t.description_en},
            {"description_hu", t.description_hu},
            {"category", t.category},
            {"source_type", t.source_type},
            {"usage_count", t.usage_count},
            {"rows", rows_arr},
            {"conditions", cond_arr},
        });
    }
    WriteJsonFile(dir_, TemplatesPath(), json{{"templates", arr}});
}

} // namespace flux
