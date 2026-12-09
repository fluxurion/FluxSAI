#include "MySqlClient.h"

#include <mysql.h>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <sstream>
#include <unordered_set>

namespace flux {

namespace {

std::string SafeStr(const char* p, unsigned long len) {
    if (!p) return "";
    return std::string(p, len);
}

int64_t SafeI64(const char* p) {
    return p ? std::strtoll(p, nullptr, 10) : 0;
}

uint32_t SafeU32(const char* p) {
    return p ? static_cast<uint32_t>(std::strtoull(p, nullptr, 10)) : 0;
}

float SafeF32(const char* p) {
    return p ? std::strtof(p, nullptr) : 0.0f;
}

} // namespace

MySqlClient::MySqlClient() {
    mysql_library_init(0, nullptr, nullptr);
}

MySqlClient::~MySqlClient() {
    Disconnect();
    mysql_library_end();
}

MYSQL* MySqlClient::OpenRawConnection(const DbConfig& cfg, std::string& out_error) const {
    MYSQL* m = mysql_init(nullptr);
    if (!m) {
        out_error = "mysql_init failed";
        return nullptr;
    }

    unsigned int timeout = 5;
    mysql_options(m, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);
    mysql_options(m, MYSQL_SET_CHARSET_NAME, "utf8mb4");

    if (!mysql_real_connect(
            m,
            cfg.host.c_str(),
            cfg.user.c_str(),
            cfg.password.c_str(),
            cfg.database.c_str(),
            cfg.port,
            nullptr,
            0)) {
        out_error = std::string("Connection failed: ") + mysql_error(m);
        mysql_close(m);
        return nullptr;
    }
    return m;
}

std::string MySqlClient::Escape(MYSQL* conn, const std::string& s) const {
    std::string out(s.size() * 2 + 1, '\0');
    unsigned long len = mysql_real_escape_string(conn, out.data(), s.c_str(), static_cast<unsigned long>(s.size()));
    out.resize(len);
    return out;
}

bool MySqlClient::TestConnection(const DbConfig& cfg, std::string& out_message) {
    std::string err;
    MYSQL* m = OpenRawConnection(cfg, err);
    if (!m) {
        out_message = err;
        return false;
    }
    mysql_close(m);
    out_message = "Connection successful";
    return true;
}

bool MySqlClient::Connect(const DbConfig& cfg, std::string& out_message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (conn_) {
        mysql_close(conn_);
        conn_ = nullptr;
    }
    std::string err;
    MYSQL* m = OpenRawConnection(cfg, err);
    if (!m) {
        out_message = err;
        return false;
    }
    conn_ = m;
    out_message = "Connected to " + cfg.host + ":" + std::to_string(cfg.port) + " / " + cfg.database;
    return true;
}

void MySqlClient::Disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (conn_) {
        mysql_close(conn_);
        conn_ = nullptr;
    }
}

bool MySqlClient::IsConnected() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return conn_ != nullptr;
}

bool MySqlClient::QuerySmartScriptsInternal(
    MYSQL* conn,
    const std::string& where_order_limit,
    CoreProfile profile,
    std::vector<SmartScriptRow>& out_rows,
    std::string& out_error) const {
    out_rows.clear();
    std::string sql;
    if (profile == CoreProfile::HeronCore) {
        sql = "SELECT entryorguid, source_type, id, link, Difficulties, "
              "event_type, event_phase_mask, event_chance, event_flags, "
              "event_param1, event_param2, event_param3, event_param4, event_param5, "
              "action_type, action_param1, action_param2, action_param3, action_param4, action_param5, action_param6, "
              "target_type, target_param1, target_param2, target_param3, target_param4, "
              "target_x, target_y, target_z, target_o, comment "
              "FROM smart_scripts " + where_order_limit;
    } else {
        sql = "SELECT entryorguid, source_type, id, link, "
              "event_type, event_phase_mask, event_chance, event_flags, "
              "event_param1, event_param2, event_param3, event_param4, event_param5, event_param_string, "
              "action_type, action_param1, action_param2, action_param3, action_param4, action_param5, action_param6, "
              "target_type, target_param1, target_param2, target_param3, "
              "target_x, target_y, target_z, target_o, comment "
              "FROM smart_scripts " + where_order_limit;
    }

    if (mysql_real_query(conn, sql.c_str(), static_cast<unsigned long>(sql.size())) != 0) {
        out_error = std::string("Query failed: ") + mysql_error(conn);
        return false;
    }

    MYSQL_RES* res = mysql_store_result(conn);
    if (!res) {
        out_error = std::string("Store result failed: ") + mysql_error(conn);
        return false;
    }

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr) {
        unsigned long* lens = mysql_fetch_lengths(res);
        SmartScriptRow r;
        int c = 0;
        r.entryorguid = SafeI64(row[c++]);
        r.source_type = static_cast<uint8_t>(SafeU32(row[c++]));
        r.id = static_cast<uint16_t>(SafeU32(row[c++]));
        r.link = static_cast<uint16_t>(SafeU32(row[c++]));
        if (profile == CoreProfile::HeronCore) {
            r.difficulties = SafeStr(row[c], lens[c]);
            ++c;
        }
        r.event_type = static_cast<uint8_t>(SafeU32(row[c++]));
        r.event_phase_mask = static_cast<uint16_t>(SafeU32(row[c++]));
        r.event_chance = static_cast<uint8_t>(SafeU32(row[c++]));
        r.event_flags = SafeU32(row[c++]);
        r.event_param1 = SafeU32(row[c++]);
        r.event_param2 = SafeU32(row[c++]);
        r.event_param3 = SafeU32(row[c++]);
        r.event_param4 = SafeU32(row[c++]);
        r.event_param5 = SafeU32(row[c++]);
        if (profile == CoreProfile::TrinityCore) {
            r.event_param_string = SafeStr(row[c], lens[c]);
            ++c;
        }
        r.action_type = static_cast<uint16_t>(SafeU32(row[c++]));
        r.action_param1 = static_cast<int32_t>(SafeI64(row[c++]));
        r.action_param2 = static_cast<int32_t>(SafeI64(row[c++]));
        r.action_param3 = static_cast<int32_t>(SafeI64(row[c++]));
        r.action_param4 = static_cast<int32_t>(SafeI64(row[c++]));
        r.action_param5 = static_cast<int32_t>(SafeI64(row[c++]));
        r.action_param6 = static_cast<int32_t>(SafeI64(row[c++]));
        r.target_type = static_cast<uint8_t>(SafeU32(row[c++]));
        r.target_param1 = SafeU32(row[c++]);
        r.target_param2 = SafeU32(row[c++]);
        r.target_param3 = SafeU32(row[c++]);
        if (profile == CoreProfile::HeronCore) {
            r.target_param4 = SafeU32(row[c++]);
        }
        r.target_x = SafeF32(row[c++]);
        r.target_y = SafeF32(row[c++]);
        r.target_z = SafeF32(row[c++]);
        r.target_o = SafeF32(row[c++]);
        r.comment = SafeStr(row[c], lens[c]);
        out_rows.push_back(std::move(r));
    }

    mysql_free_result(res);
    return true;
}

bool MySqlClient::QueryConditionsInternal(
    MYSQL* conn,
    const std::string& where_order,
    CoreProfile profile,
    std::vector<ConditionRow>& out_rows,
    std::string& out_error) const {
    out_rows.clear();
    std::string sql;
    if (profile == CoreProfile::HeronCore) {
        sql = "SELECT SourceTypeOrReferenceId, SourceGroup, SourceEntry, SourceId, ElseGroup, "
              "ConditionTypeOrReference, ConditionTarget, ConditionValue1, ConditionValue2, ConditionValue3, "
              "NegativeCondition, ErrorTextId, ScriptName, Comment "
              "FROM conditions " + where_order;
    } else {
        sql = "SELECT SourceTypeOrReferenceId, SourceGroup, SourceEntry, SourceId, ElseGroup, "
              "ConditionTypeOrReference, ConditionTarget, ConditionValue1, ConditionValue2, ConditionValue3, "
              "NegativeCondition, ErrorType, ErrorTextId, ScriptName "
              "FROM conditions " + where_order;
    }

    if (mysql_real_query(conn, sql.c_str(), static_cast<unsigned long>(sql.size())) != 0) {
        out_error = std::string("Query failed: ") + mysql_error(conn);
        return false;
    }

    MYSQL_RES* res = mysql_store_result(conn);
    if (!res) {
        out_error = std::string("Store result failed: ") + mysql_error(conn);
        return false;
    }

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr) {
        unsigned long* lens = mysql_fetch_lengths(res);
        ConditionRow r;
        int c = 0;
        r.source_type_or_reference_id = static_cast<int32_t>(SafeI64(row[c++]));
        r.source_group = SafeU32(row[c++]);
        r.source_entry = static_cast<int32_t>(SafeI64(row[c++]));
        r.source_id = SafeU32(row[c++]);
        r.else_group = SafeU32(row[c++]);
        r.condition_type_or_reference = static_cast<int32_t>(SafeI64(row[c++]));
        r.condition_target = static_cast<uint8_t>(SafeU32(row[c++]));
        r.condition_value1 = SafeU32(row[c++]);
        r.condition_value2 = SafeU32(row[c++]);
        r.condition_value3 = SafeU32(row[c++]);
        r.negative_condition = SafeU32(row[c++]) != 0;
        if (profile == CoreProfile::TrinityCore) {
            r.error_type = SafeU32(row[c++]);
        }
        r.error_text_id = SafeU32(row[c++]);
        r.script_name = SafeStr(row[c], lens[c]);
        ++c;
        if (profile == CoreProfile::HeronCore) {
            r.comment = SafeStr(row[c], lens[c]);
        }
        out_rows.push_back(std::move(r));
    }

    mysql_free_result(res);
    return true;
}

bool MySqlClient::FetchScripts(
    std::optional<int64_t> entryorguid,
    std::optional<uint8_t> source_type,
    CoreProfile profile,
    std::vector<SmartScriptRow>& out_rows,
    std::string& out_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!conn_) { out_error = "Not connected to database"; return false; }

    std::ostringstream where;
    if (entryorguid.has_value() && source_type.has_value()) {
        where << "WHERE entryorguid = " << *entryorguid
              << " AND source_type = " << static_cast<int>(*source_type)
              << " ORDER BY id";
    } else {
        where << "ORDER BY entryorguid, source_type, id LIMIT 500";
    }
    return QuerySmartScriptsInternal(conn_, where.str(), profile, out_rows, out_error);
}

bool MySqlClient::SearchScriptsByName(
    const std::string& name,
    uint8_t source_type,
    CoreProfile profile,
    NameSearchResult& out_result,
    std::string& out_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!conn_) { out_error = "Not connected to database"; return false; }
    out_result = NameSearchResult{};

    if (source_type != 0 && source_type != 1) {
        out_error = "Name search is only supported for Creature (0) and GameObject (1)";
        return false;
    }

    std::string pat = "%" + Escape(conn_, name) + "%";
    std::string entries_sql;
    if (source_type == 0) {
        if (profile == CoreProfile::HeronCore) {
            entries_sql = "SELECT CAST(Entry AS SIGNED) AS entry, Name1 AS name "
                          "FROM creature_template_wdb WHERE Name1 LIKE '" + pat + "' ORDER BY Entry LIMIT 100";
        } else {
            entries_sql = "SELECT CAST(entry AS SIGNED) AS entry, name "
                          "FROM creature_template WHERE name LIKE '" + pat + "' ORDER BY entry LIMIT 100";
        }
    } else {
        entries_sql = "SELECT CAST(entry AS SIGNED) AS entry, name "
                      "FROM gameobject_template WHERE name LIKE '" + pat + "' ORDER BY entry LIMIT 100";
    }

    if (mysql_real_query(conn_, entries_sql.c_str(), static_cast<unsigned long>(entries_sql.size())) != 0) {
        out_error = std::string("Query failed: ") + mysql_error(conn_);
        return false;
    }
    MYSQL_RES* res = mysql_store_result(conn_);
    if (!res) {
        out_error = std::string("Store result failed: ") + mysql_error(conn_);
        return false;
    }
    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr) {
        unsigned long* lens = mysql_fetch_lengths(res);
        out_result.entries.push_back({SafeI64(row[0]), SafeStr(row[1], lens[1])});
    }
    mysql_free_result(res);

    if (out_result.entries.empty()) return true;

    std::ostringstream in_list;
    for (size_t i = 0; i < out_result.entries.size(); ++i) {
        if (i > 0) in_list << ",";
        in_list << out_result.entries[i].entry;
    }

    std::string where = "WHERE entryorguid IN (" + in_list.str() + ") AND source_type = " +
                        std::to_string(static_cast<int>(source_type)) + " ORDER BY entryorguid, id";
    if (!QuerySmartScriptsInternal(conn_, where, profile, out_result.scripts, out_error)) {
        return false;
    }

    if (!out_result.scripts.empty()) return true;

    // Fallback to negative GUIDs
    std::string instance_table = (source_type == 0) ? "creature" : "gameobject";
    std::string guid_sql = "SELECT guid FROM " + instance_table + " WHERE id IN (" + in_list.str() + ")";
    if (mysql_real_query(conn_, guid_sql.c_str(), static_cast<unsigned long>(guid_sql.size())) != 0) {
        out_error = std::string("Query failed: ") + mysql_error(conn_);
        return false;
    }
    res = mysql_store_result(conn_);
    if (!res) return true;

    std::ostringstream neg_guids;
    int count = 0;
    while ((row = mysql_fetch_row(res)) != nullptr) {
        int64_t g = SafeI64(row[0]);
        if (count > 0) neg_guids << ",";
        neg_guids << (-g);
        ++count;
    }
    mysql_free_result(res);
    if (count == 0) return true;

    std::string guid_where = "WHERE entryorguid IN (" + neg_guids.str() + ") AND source_type = " +
                             std::to_string(static_cast<int>(source_type)) + " ORDER BY entryorguid, id";
    return QuerySmartScriptsInternal(conn_, guid_where, profile, out_result.scripts, out_error);
}

bool MySqlClient::SearchScriptsByActionOrEvent(
    const std::string& field,
    int value,
    uint8_t source_type,
    CoreProfile profile,
    NameSearchResult& out_result,
    std::string& out_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!conn_) { out_error = "Not connected to database"; return false; }
    out_result = NameSearchResult{};

    std::string col;
    if (field == "action") col = "action_type";
    else if (field == "event") col = "event_type";
    else {
        out_error = "Invalid search field";
        return false;
    }

    std::string where = "WHERE " + col + " = " + std::to_string(value) +
                        " AND source_type = " + std::to_string(static_cast<int>(source_type)) +
                        " ORDER BY entryorguid, id LIMIT 500";
    if (!QuerySmartScriptsInternal(conn_, where, profile, out_result.scripts, out_error)) {
        return false;
    }
    if (out_result.scripts.empty()) return true;

    std::vector<int64_t> entry_set;
    std::unordered_set<int64_t> seen;
    for (const auto& s : out_result.scripts) {
        if (seen.insert(s.entryorguid).second) entry_set.push_back(s.entryorguid);
    }

    std::unordered_set<int64_t> resolved;
    if (source_type == 0 || source_type == 1) {
        std::ostringstream pos;
        int pos_cnt = 0;
        for (int64_t e : entry_set) {
            if (e >= 0) {
                if (pos_cnt > 0) pos << ",";
                pos << e;
                ++pos_cnt;
            }
        }
        if (pos_cnt > 0) {
            std::string sql;
            if (source_type == 0 && profile == CoreProfile::HeronCore) {
                sql = "SELECT CAST(Entry AS SIGNED) AS entry, Name1 AS name FROM creature_template_wdb WHERE Entry IN (" + pos.str() + ")";
            } else if (source_type == 0) {
                sql = "SELECT CAST(entry AS SIGNED) AS entry, name FROM creature_template WHERE entry IN (" + pos.str() + ")";
            } else {
                sql = "SELECT CAST(entry AS SIGNED) AS entry, name FROM gameobject_template WHERE entry IN (" + pos.str() + ")";
            }
            if (mysql_real_query(conn_, sql.c_str(), static_cast<unsigned long>(sql.size())) == 0) {
                if (MYSQL_RES* res = mysql_store_result(conn_)) {
                    MYSQL_ROW row;
                    while ((row = mysql_fetch_row(res)) != nullptr) {
                        unsigned long* lens = mysql_fetch_lengths(res);
                        int64_t e = SafeI64(row[0]);
                        out_result.entries.push_back({e, SafeStr(row[1], lens[1])});
                        resolved.insert(e);
                    }
                    mysql_free_result(res);
                }
            }
        }
    }

    for (int64_t e : entry_set) {
        if (resolved.find(e) == resolved.end()) {
            out_result.entries.push_back({e, std::to_string(e)});
        }
    }
    return true;
}

bool MySqlClient::FetchCreatureTemplateInfo(
    uint32_t entry,
    CoreProfile profile,
    std::optional<CreatureTemplateInfo>& out_info,
    std::string& out_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!conn_) { out_error = "Not connected to database"; return false; }
    out_info.reset();

    std::string sql;
    if (profile == CoreProfile::HeronCore) {
        sql = "SELECT ct.entry, COALESCE(wdb.Name1, '') AS name, COALESCE(ct.AIName, '') AS ainame, COALESCE(ct.ScriptName, '') AS scriptname "
              "FROM creature_template ct LEFT JOIN creature_template_wdb wdb ON wdb.Entry = ct.entry "
              "WHERE ct.entry = " + std::to_string(entry);
    } else {
        sql = "SELECT entry, COALESCE(name, ''), COALESCE(AIName, ''), COALESCE(ScriptName, '') "
              "FROM creature_template WHERE entry = " + std::to_string(entry);
    }

    if (mysql_real_query(conn_, sql.c_str(), static_cast<unsigned long>(sql.size())) != 0) {
        out_error = std::string("Query failed: ") + mysql_error(conn_);
        return false;
    }
    MYSQL_RES* res = mysql_store_result(conn_);
    if (!res) {
        out_error = std::string("Store result failed: ") + mysql_error(conn_);
        return false;
    }
    if (MYSQL_ROW row = mysql_fetch_row(res)) {
        unsigned long* lens = mysql_fetch_lengths(res);
        CreatureTemplateInfo info;
        info.entry = SafeU32(row[0]);
        info.name = SafeStr(row[1], lens[1]);
        info.ainame = SafeStr(row[2], lens[2]);
        info.scriptname = SafeStr(row[3], lens[3]);
        out_info = std::move(info);
    }
    mysql_free_result(res);
    return true;
}

bool MySqlClient::InsertScript(const SmartScriptRow& row, CoreProfile profile, std::string& out_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    return InsertScriptUnlocked(row, profile, out_error);
}

bool MySqlClient::InsertScriptUnlocked(const SmartScriptRow& row, CoreProfile profile, std::string& out_error) {
    if (!conn_) { out_error = "Not connected to database"; return false; }

    std::ostringstream sql;
    sql << std::setprecision(std::numeric_limits<float>::max_digits10);
    if (profile == CoreProfile::HeronCore) {
        sql << "INSERT INTO smart_scripts (entryorguid, source_type, id, link, Difficulties, "
               "event_type, event_phase_mask, event_chance, event_flags, "
               "event_param1, event_param2, event_param3, event_param4, event_param5, "
               "action_type, action_param1, action_param2, action_param3, action_param4, action_param5, action_param6, "
               "target_type, target_param1, target_param2, target_param3, target_param4, "
               "target_x, target_y, target_z, target_o, comment) VALUES ("
            << row.entryorguid << ", " << static_cast<int>(row.source_type) << ", " << row.id << ", " << row.link << ", '"
            << Escape(conn_, row.difficulties) << "', "
            << static_cast<int>(row.event_type) << ", " << static_cast<int>(row.event_phase_mask) << ", "
            << static_cast<int>(row.event_chance) << ", " << row.event_flags << ", "
            << row.event_param1 << ", " << row.event_param2 << ", " << row.event_param3 << ", " << row.event_param4 << ", " << row.event_param5 << ", "
            << row.action_type << ", " << row.action_param1 << ", " << row.action_param2 << ", " << row.action_param3 << ", "
            << row.action_param4 << ", " << row.action_param5 << ", " << row.action_param6 << ", "
            << static_cast<int>(row.target_type) << ", " << row.target_param1 << ", " << row.target_param2 << ", "
            << row.target_param3 << ", " << row.target_param4 << ", "
            << row.target_x << ", " << row.target_y << ", " << row.target_z << ", " << row.target_o << ", '"
            << Escape(conn_, row.comment) << "') "
               "ON DUPLICATE KEY UPDATE link=VALUES(link), Difficulties=VALUES(Difficulties), "
               "event_type=VALUES(event_type), event_phase_mask=VALUES(event_phase_mask), event_chance=VALUES(event_chance), "
               "event_flags=VALUES(event_flags), event_param1=VALUES(event_param1), event_param2=VALUES(event_param2), "
               "event_param3=VALUES(event_param3), event_param4=VALUES(event_param4), event_param5=VALUES(event_param5), "
               "action_type=VALUES(action_type), action_param1=VALUES(action_param1), action_param2=VALUES(action_param2), "
               "action_param3=VALUES(action_param3), action_param4=VALUES(action_param4), action_param5=VALUES(action_param5), "
               "action_param6=VALUES(action_param6), target_type=VALUES(target_type), target_param1=VALUES(target_param1), "
               "target_param2=VALUES(target_param2), target_param3=VALUES(target_param3), target_param4=VALUES(target_param4), "
               "target_x=VALUES(target_x), target_y=VALUES(target_y), target_z=VALUES(target_z), target_o=VALUES(target_o), "
               "comment=VALUES(comment)";
    } else {
        sql << "INSERT INTO smart_scripts (entryorguid, source_type, id, link, "
               "event_type, event_phase_mask, event_chance, event_flags, "
               "event_param1, event_param2, event_param3, event_param4, event_param5, event_param_string, "
               "action_type, action_param1, action_param2, action_param3, action_param4, action_param5, action_param6, "
               "target_type, target_param1, target_param2, target_param3, "
               "target_x, target_y, target_z, target_o, comment) VALUES ("
            << row.entryorguid << ", " << static_cast<int>(row.source_type) << ", " << row.id << ", " << row.link << ", "
            << static_cast<int>(row.event_type) << ", " << static_cast<int>(row.event_phase_mask) << ", "
            << static_cast<int>(row.event_chance) << ", " << row.event_flags << ", "
            << row.event_param1 << ", " << row.event_param2 << ", " << row.event_param3 << ", " << row.event_param4 << ", " << row.event_param5 << ", '"
            << Escape(conn_, row.event_param_string) << "', "
            << row.action_type << ", " << row.action_param1 << ", " << row.action_param2 << ", " << row.action_param3 << ", "
            << row.action_param4 << ", " << row.action_param5 << ", " << row.action_param6 << ", "
            << static_cast<int>(row.target_type) << ", " << row.target_param1 << ", " << row.target_param2 << ", " << row.target_param3 << ", "
            << row.target_x << ", " << row.target_y << ", " << row.target_z << ", " << row.target_o << ", '"
            << Escape(conn_, row.comment) << "') "
               "ON DUPLICATE KEY UPDATE link=VALUES(link), "
               "event_type=VALUES(event_type), event_phase_mask=VALUES(event_phase_mask), event_chance=VALUES(event_chance), "
               "event_flags=VALUES(event_flags), event_param1=VALUES(event_param1), event_param2=VALUES(event_param2), "
               "event_param3=VALUES(event_param3), event_param4=VALUES(event_param4), event_param5=VALUES(event_param5), "
               "event_param_string=VALUES(event_param_string), "
               "action_type=VALUES(action_type), action_param1=VALUES(action_param1), action_param2=VALUES(action_param2), "
               "action_param3=VALUES(action_param3), action_param4=VALUES(action_param4), action_param5=VALUES(action_param5), "
               "action_param6=VALUES(action_param6), target_type=VALUES(target_type), target_param1=VALUES(target_param1), "
               "target_param2=VALUES(target_param2), target_param3=VALUES(target_param3), "
               "target_x=VALUES(target_x), target_y=VALUES(target_y), target_z=VALUES(target_z), target_o=VALUES(target_o), "
               "comment=VALUES(comment)";
    }

    std::string q = sql.str();
    if (mysql_real_query(conn_, q.c_str(), static_cast<unsigned long>(q.size())) != 0) {
        out_error = std::string("Insert failed: ") + mysql_error(conn_);
        return false;
    }
    return true;
}

bool MySqlClient::DeleteScript(int64_t entryorguid, uint8_t source_type, uint16_t id, std::string& out_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!conn_) { out_error = "Not connected to database"; return false; }

    std::ostringstream sql;
    sql << "DELETE FROM smart_scripts WHERE entryorguid = " << entryorguid
        << " AND source_type = " << static_cast<int>(source_type)
        << " AND id = " << id;
    std::string q = sql.str();
    if (mysql_real_query(conn_, q.c_str(), static_cast<unsigned long>(q.size())) != 0) {
        out_error = std::string("Delete failed: ") + mysql_error(conn_);
        return false;
    }
    return true;
}

bool MySqlClient::FetchConditions(
    int32_t source_entry,
    uint32_t source_id,
    CoreProfile profile,
    std::vector<ConditionRow>& out_rows,
    std::string& out_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!conn_) { out_error = "Not connected to database"; return false; }

    std::ostringstream where;
    where << "WHERE SourceTypeOrReferenceId = 22 AND SourceEntry = " << source_entry
          << " AND SourceId = " << source_id << " ORDER BY ElseGroup";
    return QueryConditionsInternal(conn_, where.str(), profile, out_rows, out_error);
}

bool MySqlClient::FetchAllConditionsForEntry(
    int32_t source_entry,
    CoreProfile profile,
    std::vector<ConditionRow>& out_rows,
    std::string& out_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!conn_) { out_error = "Not connected to database"; return false; }

    std::ostringstream where;
    where << "WHERE SourceTypeOrReferenceId = 22 AND SourceEntry = " << source_entry
          << " ORDER BY SourceId, ElseGroup";
    return QueryConditionsInternal(conn_, where.str(), profile, out_rows, out_error);
}

bool MySqlClient::InsertCondition(const ConditionRow& row, CoreProfile profile, std::string& out_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    return InsertConditionUnlocked(row, profile, out_error);
}

bool MySqlClient::InsertConditionUnlocked(const ConditionRow& row, CoreProfile profile, std::string& out_error) {
    if (!conn_) { out_error = "Not connected to database"; return false; }

    std::ostringstream sql;
    if (profile == CoreProfile::HeronCore) {
        sql << "INSERT INTO conditions (SourceTypeOrReferenceId, SourceGroup, SourceEntry, SourceId, ElseGroup, "
               "ConditionTypeOrReference, ConditionTarget, ConditionValue1, ConditionValue2, ConditionValue3, "
               "NegativeCondition, ErrorTextId, ScriptName, Comment) VALUES ("
            << row.source_type_or_reference_id << ", " << row.source_group << ", " << row.source_entry << ", " << row.source_id << ", "
            << row.else_group << ", " << row.condition_type_or_reference << ", " << static_cast<int>(row.condition_target) << ", "
            << row.condition_value1 << ", " << row.condition_value2 << ", " << row.condition_value3 << ", "
            << (row.negative_condition ? 1 : 0) << ", " << row.error_text_id << ", '" << Escape(conn_, row.script_name)
            << "', '" << Escape(conn_, row.comment) << "')";
    } else {
        sql << "INSERT INTO conditions (SourceTypeOrReferenceId, SourceGroup, SourceEntry, SourceId, ElseGroup, "
               "ConditionTypeOrReference, ConditionTarget, ConditionValue1, ConditionValue2, ConditionValue3, "
               "NegativeCondition, ErrorType, ErrorTextId, ScriptName) VALUES ("
            << row.source_type_or_reference_id << ", " << row.source_group << ", " << row.source_entry << ", " << row.source_id << ", "
            << row.else_group << ", " << row.condition_type_or_reference << ", " << static_cast<int>(row.condition_target) << ", "
            << row.condition_value1 << ", " << row.condition_value2 << ", " << row.condition_value3 << ", "
            << (row.negative_condition ? 1 : 0) << ", " << row.error_type << ", " << row.error_text_id << ", '"
            << Escape(conn_, row.script_name) << "')";
    }

    std::string q = sql.str();
    if (mysql_real_query(conn_, q.c_str(), static_cast<unsigned long>(q.size())) != 0) {
        out_error = std::string("Insert failed: ") + mysql_error(conn_);
        return false;
    }
    return true;
}

bool MySqlClient::DeleteConditionsForSmartEvent(int32_t source_entry, uint32_t source_id, std::string& out_error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!conn_) { out_error = "Not connected to database"; return false; }

    std::ostringstream sql;
    sql << "DELETE FROM conditions WHERE SourceTypeOrReferenceId = 22 AND SourceEntry = " << source_entry;
    if (source_id > 0) {
        sql << " AND SourceId = " << source_id;
    }
    std::string q = sql.str();
    if (mysql_real_query(conn_, q.c_str(), static_cast<unsigned long>(q.size())) != 0) {
        out_error = std::string("Delete failed: ") + mysql_error(conn_);
        return false;
    }
    return true;
}

bool MySqlClient::ReadSnapshot(int64_t entry, uint8_t source, CoreProfile profile, bool for_update,
                               ScriptSnapshot& out, std::string& error) {
    const auto e = std::to_string(entry), s = std::to_string(source);
    const std::string lock = for_update ? " FOR UPDATE" : "";
    out = {};
    return QuerySmartScriptsInternal(conn_, "WHERE entryorguid = " + e + " AND source_type = " + s + lock,
               profile, out.rows, error) &&
           QueryConditionsInternal(conn_, "WHERE SourceTypeOrReferenceId = 22 AND SourceEntry = " + e +
               " AND SourceId = " + s + lock, profile, out.conditions, error);
}

bool MySqlClient::FetchSnapshot(int64_t entry, uint8_t source, CoreProfile profile,
                                ScriptSnapshot& out, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!conn_) { error = "Not connected to database"; return false; }
    return ReadSnapshot(entry, source, profile, false, out, error);
}

bool MySqlClient::SaveSnapshot(int64_t entry, uint8_t source, CoreProfile profile,
                               const ScriptSnapshot& expected, const ScriptSnapshot& desired, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!conn_) { error = "Not connected to database"; return false; }
    const auto exec = [&](const std::string& sql) {
        if (mysql_query(conn_, sql.c_str()) == 0) return true;
        error = mysql_error(conn_);
        return false;
    };
    if (!exec("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ") || !exec("START TRANSACTION")) return false;
    const auto rollback = [&]() { mysql_rollback(conn_); return false; };
    // Reject non-transactional tables rather than promising a rollback they cannot provide.
    if (!exec("SELECT COUNT(*) FROM information_schema.TABLES WHERE TABLE_SCHEMA = DATABASE() "
              "AND TABLE_NAME IN ('smart_scripts', 'conditions') AND ENGINE = 'InnoDB'")) return rollback();
    MYSQL_RES* engines = mysql_store_result(conn_);
    const auto result = engines ? mysql_fetch_row(engines) : nullptr;
    const bool transactional = result && SafeU32(result[0]) == 2;
    if (engines) mysql_free_result(engines);
    if (!transactional) { error = "Safe save requires both tables to use InnoDB."; return rollback(); }
    ScriptSnapshot latest;
    if (!ReadSnapshot(entry, source, profile, true, latest, error)) return rollback();
    if (!SameSnapshot(latest, expected, profile)) {
        error = "Database changed after review. Reopen the review before saving.";
        return rollback();
    }
    const auto e = std::to_string(entry), s = std::to_string(source);
    if (!exec("DELETE FROM smart_scripts WHERE entryorguid = " + e + " AND source_type = " + s) ||
        !exec("DELETE FROM conditions WHERE SourceTypeOrReferenceId = 22 AND SourceEntry = " + e + " AND SourceId = " + s))
        return rollback();
    for (const auto& row : desired.rows)
        if (!InsertScriptUnlocked(row, profile, error)) return rollback();
    for (const auto& cond : desired.conditions)
        if (!InsertConditionUnlocked(cond, profile, error)) return rollback();
    if (!exec("COMMIT")) return rollback();
    return true;
}

} // namespace flux
